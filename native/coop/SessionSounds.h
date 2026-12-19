#pragma once
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstddef>

namespace Coop
{
// The game posts a cue. Only the audio consumer touches the sample cursor.
struct SessionSounds
{
    struct Cue
    {
        std::atomic<bool> pending{false};
        size_t cursor=0;
        void Play() { pending.store(true); }
    } join,death;
    std::atomic<bool> muted{false};
    std::atomic<float> gain{1.f};

    template<size_t N>
    static void MixCue(Cue& cue,const unsigned char (&pcm)[N],float volume,int16_t* stereo,size_t samples)
    {
        static_assert(N%2==0);
        auto& cursor=cue.cursor;
        if (cue.pending.exchange(false)) cursor=N;
        if (!cursor) return;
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
    // Independent cursors let a knockdown play during the entrance cue.
    void Mix(int16_t* stereo,size_t samples)
    {
        static constexpr unsigned char welcome[]={
#ifdef TWIN_SYMBOL_SCAN
0,0
#else
#embed "SessionArt/Join.s16le"
#endif
        };
        static constexpr unsigned char impact[]={
#ifdef TWIN_SYMBOL_SCAN
0,0
#else
#embed "SessionArt/Death.s16le"
#endif
        };
        const float volume=muted.load() ? 0.f : std::clamp(gain.load(),0.f,1.f);
        MixCue(join,welcome,volume,stereo,samples);
        MixCue(death,impact,.55f*volume,stereo,samples);
    }
};
inline SessionSounds sessionSounds;
}
