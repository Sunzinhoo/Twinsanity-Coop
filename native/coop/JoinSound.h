#pragma once
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstddef>

namespace Coop
{
// The game posts a cue. Only the audio consumer touches the sample cursor.
struct JoinSound
{
    std::atomic<bool> pending{false}, muted{false};
    std::atomic<float> gain{1.f};
    size_t cursor=0;

    void Play() { pending.store(true); }

    void Mix(int16_t* stereo,size_t samples)
    {
        // Mono PCM from the supplied clip, at the native mixer's 48 kHz.
        static constexpr unsigned char pcm[]={
#ifdef TWIN_SYMBOL_SCAN
0,0
#else
#embed "SessionArt/Join.s16le"
#endif
        };
        static_assert(sizeof(pcm)%2==0);
        if (pending.exchange(false)) cursor=sizeof(pcm);
        if (!cursor) return;
        const float volume=muted.load() ? 0.f : std::clamp(gain.load(),0.f,1.f);
        const size_t bytes=std::min(cursor,samples & ~size_t(1));
        const auto* in=pcm+sizeof(pcm)-cursor;
        cursor-=bytes;
        if (volume==0.f) return;
        for (size_t i=0;i<bytes;i+=2)
        {
            int value=int16_t(in[i] | (in[i+1]<<8));
            int add=int(value*volume);
            for (size_t c=i;c<i+2;++c)
                stereo[c]=int16_t(std::clamp(int(stereo[c])+add,-32768,32767));
        }
    }
};
inline JoinSound joinSound;
}
