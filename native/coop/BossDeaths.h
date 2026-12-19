#pragma once
#include <cstdint>

namespace Coop
{
// One loss per attempt. Both peers repeat the same counter for a shared
// death, even when they died simultaneously. It survives checkpoint loads
// inside this visit. No character, damage amount or position on the wire.
struct BossDeaths
{
    using Id=uint32_t;
    static constexpr Id Kind=0x31444243; // CBD1
    struct State { Id visit,target,losses; };
    static_assert(sizeof(State)==12);
    Id peer=0, visit=0, target=0, losses=0, remote=0, serial=0, received=0;
    uint64_t next=0;
    bool latched=false;

    void Begin(Id session,Id here,Id there)
    {
        *this={};
        if (!session || !here || !there) return;
        peer=session;
        visit=here;
        target=there;
    }
    State Outgoing() const { return {visit,target,losses}; }
    bool Due(uint64_t now)
    {
        if (!peer || now<next) return false;
        if (!++serial) ++serial;
        next=now+(losses>remote ? 100 : 600);
        return true;
    }
    void Receive(Id sender,Id seq,State msg)
    {
        if (!peer || peer!=sender || msg.target!=visit || msg.visit!=target || !seq ||
            (received && int32_t(seq-received)<=0) || msg.losses<remote || msg.losses>losses+1) return;
        received=seq;
        remote=msg.losses;
    }
    bool Pending() const { return peer && !latched && remote>losses; }
    bool Died()
    {
        if (!peer || latched) return false;
        latched=true;
        ++losses;
        next=0;
        return true;
    }
    void Respawn() { latched=false; }
};
}
