#pragma once
#include "../../src/platform/native/coop_link.h"

namespace Coop
{
// PAL EARTH_WORM plays the compression and the pitched release separately.
inline bool WormEffect(U id) { return id == 0x308 || id == 0x27; }

// PAL movement one-shots only. A peer cannot select arbitrary samples,
// change the mixer group or request tracked voices.
inline bool MovementEffect(U id)
{
    constexpr U KneeSlide = 0x8b;
    return WormEffect(id) || id == 0x68 || id == 0x85 || id == 0x86 || id == 0x89 || id == 0x8a ||
           id == KneeSlide || id == 0x8e;
}

constexpr uint64_t EffectLifetime = 180;
// Step codes select only a surface and one of its two step slots. For these
// events the spare bytes carry horizontal offsets in 1/64 world units.
constexpr U StepCode = 0x4000, StepSecond = 0x80, StepSilent = 0x100, StepSurfaceMask = 0x7f;
inline bool IsStep(U id) { return (id & ~0x1ffu) == StepCode; }

class EffectHistory
{
    struct Entry { SoundEvent sound; uint64_t time; float x,z; };
    Entry history[5]{};
    U serial = 0;
    unsigned next = 0;
    U Store(uint64_t now, U id, float volume, float pitch, float x, float z)
    {
        if (!std::isfinite(volume) || !std::isfinite(pitch)) return 0;
        if (volume == -1) volume = 1;
        if (pitch == -1) pitch = 1;
        if (volume <= 0 || pitch <= 0) return 0;
        if (++serial == 0) ++serial;
        history[next] = {{serial, uint16_t(id), 0,
                          uint8_t(std::clamp(volume, .01f, 1.5f)*100+.5f),
                          uint8_t(std::clamp(pitch, .5f, 2.f)*100+.5f), 0, 0}, now,x,z};
        next = (next+1)%5;
        return serial;
    }

public:
    void Clear() { for (auto& e : history) e = {}; }

    U Add(uint64_t now, U id, float volume, float pitch)
    {
        return MovementEffect(id) ? Store(now,id,volume,pitch,0,0) : 0;
    }

    U Step(uint64_t now, U index, bool second, bool audible, float volume, float pitch, float x, float z)
    {
        if (index > StepSurfaceMask || !std::isfinite(x) || !std::isfinite(z)) return 0;
        U code = StepCode | index | (second ? StepSecond : 0) | (audible ? 0 : StepSilent);
        return Store(now,code,audible ? volume : 1.f,audible ? pitch : 1.f,x,z);
    }

    SoundBatch Pack(uint64_t now, const Transform* root = nullptr) const
    {
        SoundBatch batch{SoundBatch::Tag, {}};
        unsigned count = 0;
        for (unsigned i = 0; i < 5; ++i)
        {
            const auto& entry = history[(next+i)%5];
            if (!entry.sound.serial || now-entry.time > EffectLifetime) continue;
            auto e = entry.sound;
            if (IsStep(e.id))
            {
                if (!root) continue;
                // Recompute on resend so the print stays planted even if the
                // first packet was lost. Drop stale contacts after teleports.
                float dx = entry.x-root->m[3][0], dz = entry.z-root->m[3][2];
                if (!(std::abs(dx) < 1.99f && std::abs(dz) < 1.99f)) continue;
                e.group = uint8_t(128+std::lround(dx*64));
                e.reserved = uint8_t(128+std::lround(dz*64));
            }
            e.ageMs = uint16_t(now-entry.time);
            batch.events[count++] = e;
        }
        return batch;
    }
};

class EffectQueue
{
    struct Pending { SoundEvent sound; double due; float x,y,z; };
    Pending pending[5]{};
    U latest = 0;
    bool ready = false;
    double window = 0;
    unsigned budget = 5;
public:
    void Reset() { *this = {}; }

    void Receive(const Pose& pose, double now, double delay)
    {
        const auto& batch = pose.sounds;
        if (batch.tag != SoundBatch::Tag) return;
        if (now-window >= EffectLifetime) { window = now; budget = 5; }
        for (auto e : batch.events)
        {
            bool step = IsStep(e.id);
            if (!e.serial || (latest && !Newer(e.serial, latest)) ||
                (!step && (e.group || e.reserved || !MovementEffect(e.id))) ||
                e.ageMs > EffectLifetime || !e.volume || e.volume > 150 ||
                e.pitch < 50 || e.pitch > 200) continue;
            latest = e.serial;
            // First snapshot establishes a baseline on join, resume or map change.
            if (!ready || !budget) continue;
            for (auto& item : pending)
            {
                if (item.sound.serial) continue;
                const float* p = pose.h.root.m[3];
                item = {e, now + std::max(0.,delay-e.ageMs), p[0],p[1],p[2]};
                if (step)
                {
                    item.x += (int(e.group)-128)/64.f;
                    item.z += (int(e.reserved)-128)/64.f;
                }
                --budget;
                break;
            }
        }
        ready = true;
    }

    template<class Play> void Tick(double now, Play play)
    {
        for (auto& item : pending)
        {
            if (!item.sound.serial || now < item.due) continue;
            if (now-item.due <= EffectLifetime)
                play(item.sound, item.x, item.y, item.z);
            item = {};
        }
    }
};
}
