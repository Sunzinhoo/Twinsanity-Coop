#pragma once
#include <cstdint>

struct BehaviourLevel;

namespace Coop
{
void BossDefeated(const BehaviourLevel* level);

// A second barrier for the same two signed sessions and arena visits.
// Keep advertising completion after release, including through the movie,
// so losing a final UDP reply does not leave one player behind.
struct BossFinish
{
    using Id=uint32_t;
    static constexpr Id Kind=0x31464243; // CBF1
    struct State { Id visit,target,attempt,won,echo; };
    static_assert(sizeof(State)==20);
    Id peer=0, visit=0, target=0, attempt=0, serial=0, received=0, won=0;
    State remote{};
    uint64_t next=0, seen=0, began=0;
    bool waiting=false;

    void Bind(Id session,Id here,Id there,Id losses)
    {
        if (peer==session && visit==here && target==there && attempt==losses) return;
        *this={};
        if (!session || !here || !there) return;
        peer=session;
        visit=here;
        target=there;
        attempt=losses;
    }

    void Receive(Id sender,Id id,State msg,uint64_t now)
    {
        if (!peer || peer!=sender || msg.visit!=target || msg.target!=visit || msg.attempt!=attempt ||
            !id || (received && int32_t(id-received)<=0) || msg.won>65535 || msg.echo>65535) return;
        if (!received || remote.won!=msg.won) next=0;
        remote=msg;
        received=id;
        seen=now;
    }

    State Outgoing() const { return {visit,target,attempt,won,remote.won}; }
    bool Due(uint64_t now)
    {
        if (!peer || now<next) return false;
        if (!++serial) ++serial;
        next=now+(waiting ? 80 : 450);
        return true;
    }

    bool Complete(Id graph,uint64_t now)
    {
        if (!peer || !graph || won==graph || waiting) return false;
        won=graph;
        next=0;
        began=now;
        // Earlier versions have the entry gate but no finish heartbeat.
        waiting=received && now-seen<8000;
        return waiting;
    }

    enum Result { None, Together, Offline };
    Result Tick(bool connected,uint64_t now)
    {
        if (!waiting) return None;
        if (now-seen>=8000)
        {
            waiting=false;
            return Offline;
        }
        if (!connected || now-seen>1200 || remote.won!=won || remote.echo!=won) return None;
        waiting=false;
        next=0;
        return Together;
    }
};
}
