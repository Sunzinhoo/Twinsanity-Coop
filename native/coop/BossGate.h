#pragma once
#include <cstdint>

namespace Coop
{
// Game thread. The signed envelope already checks both session IDs. A visit
// number echoed by the other PC also rules out a previous trip to this arena.
struct BossGate
{
    using Id = uint32_t;
    static constexpr Id Kind = 0x31535342; // BSS1
    static constexpr Id IntroKind = 0x31495342; // BSI1, separate from combat readiness
    struct State { Id arena, visit, echo; };
    static_assert(sizeof(State)==12);
    Id serial=0, peer=0, received=0, visit=0, arena=0;
    uint64_t seen=0, next=0, began=0;
    State remote{};
    bool waiting=false;

    void Receive(Id sender,Id id,State state,uint64_t now)
    {
        if (!sender || !id || (!state.arena && (state.visit || state.echo)) ||
            (state.arena && !state.visit)) return;
        if (sender==peer && int32_t(id-received)<=0) return;
        if (sender!=peer || remote.arena!=state.arena || remote.visit!=state.visit) next=0;
        peer=sender;
        received=id;
        remote=state;
        seen=now;
    }

    void Leave()
    {
        if (arena) next=0;
        arena=0;
        waiting=false;
    }

    // Latch once per arena. A checkpoint or a second phase in the same
    // fight must not make one player wait for the other to die too.
    void Arrive(Id here,Id session,uint64_t now,bool intro=false)
    {
        if (!here || here==arena) return;
        arena=here;
        if (!++visit) ++visit;
        began=now;
        next=0;
        // A paused peer may already have gone quiet on the approach.
        // For a known intro-capable peer give it a fresh reconnection window.
        waiting=session && session==peer && (intro || now-seen<8000);
    }

    State Outgoing() const
    {
        if (!arena) return {};
        return {arena,visit,remote.arena==arena ? remote.visit : 0};
    }

    bool Due(uint64_t now)
    {
        if (now<next) return false;
        if (!++serial) ++serial;
        next=now+(waiting ? 80 : 500);
        return true;
    }

    enum Result { None, Together, Offline, DifferentScenes, PartnerFinished };
    Result Tick(Id session,bool connected,uint64_t now,bool intro=false)
    {
        if (!waiting) return None;
        if (session!=peer || (now-seen>=8000 && (!intro || now-began>=8000)))
        {
            waiting=false;
            return Offline;
        }
        if (!connected || now-seen>1200 || remote.arena!=arena || remote.echo!=visit) return None;
        waiting=false;
        next=0; // send our echo now and repeat during play for a lost reply
        return Together;
    }
};
}
