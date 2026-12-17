#pragma once
#include "../../src/platform/native/coop_link.h"
#include "CrateSignals.h"

namespace Coop
{
constexpr uint64_t CrateRespawnMs = 6000;
constexpr uint64_t CrateResendMs = 500;

class CrateStream
{
    struct Entry { CrateEvent event; uint64_t time; };
    Entry history[10]{};
    unsigned next = 0;
    U serial = 0, latest = 0;
    bool ready = false;
public:
    void Reset()
    {
        for (auto& item : history) item = {};
        latest = 0;
        ready = false;
    }

    bool Local(CrateKey key, uint64_t now) const
    {
        for (const auto& item : history)
            if (item.event.serial && item.event.key == key && now-item.time <= CrateResendMs)
                return true;
        return false;
    }

    // The plunger triggers a distant target. Each following explosion can
    // carry the chain beyond the player's own interaction range.
    bool LinkedBlast(CrateKey key, uint64_t now) const
    {
        for (const auto& entry : history)
        {
            if (!entry.event.serial || now-entry.time > CrateResendMs) continue;
            auto source = entry.event.key;
            if (source.object == DetonatorCrate) return true;
            if (source.object != NitroCrate && source.object != TntCrate) continue;
            // Original crate centres in eighths, allowing for stacked boxes.
            float x=source.x-key.x, y=source.y-key.y, z=source.z-key.z;
            if (x*x+y*y+z*z <= 24*24) return true;
        }
        return false;
    }

    U Add(CrateKey key, uint64_t now)
    {
        // The drop and the sound may both report the same break.
        if (Local(key,now)) return 0;
        if (!++serial) ++serial;
        history[next] = {{serial,key},now};
        next = (next+1)%10;
        return serial;
    }

    CrateBatch Pack(uint64_t now) const
    {
        CrateBatch batch{CrateBatch::Tag,0,{}};
        unsigned count = 0;
        for (unsigned i=0; i<10; ++i)
        {
            const auto& item = history[(next+i)%10];
            if (item.event.serial && now-item.time <= CrateResendMs)
                batch.events[count++] = item.event;
        }
        return batch;
    }

    template<class Hide> void Receive(const CrateBatch& batch, uint64_t now, Hide hide)
    {
        if (batch.tag != CrateBatch::Tag || batch.reserved) return;
        for (auto event : batch.events)
        {
            if (!event.serial || (latest && !Newer(event.serial,latest))) continue;
            latest = event.serial;
            // Ignore pre-join history and simultaneous local breaks.
            if (ready && !Local(event.key,now)) hide(event.key,now);
        }
        ready = true;
    }
};
}
