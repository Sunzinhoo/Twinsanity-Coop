#pragma once
#include <cstdint>

struct BehaviourRunner;

namespace Coop
{
unsigned CortexBar(unsigned health);
bool SpectatingCortex();
void BossBar(BehaviourRunner* runner,unsigned icon,int maximum);
void BossHit(BehaviourRunner* runner,int change);

// Only the first PAL Cortex fight. Both session IDs are authenticated by
// Link. Visit numbers distinguish later fights within the same connection.
struct CortexLife
{
    using Id = uint32_t;
    static constexpr Id Kind=0x32504843; // CHP2
    static constexpr Id Maximum=3;
    struct State { Id visit, target, host, hits, attempt; };
    static_assert(sizeof(State)==20);

    Id peer=0, visit=0, target=0, serial=0, received=0;
    Id own=0, remote=0, attempt=0;
    bool host=false;
    uint64_t next=0;

    void Begin(bool owner,Id session,Id localVisit,Id peerVisit,Id losses)
    {
        *this={};
        if (!session || !localVisit || !peerVisit) return;
        peer=session;
        host=owner;
        visit=localVisit;
        target=peerVisit;
        attempt=losses;
    }

    void LocalHit()
    {
        if (peer && own<Maximum)
        {
            ++own;
            next=0;
        }
    }

    // The guest reports its cumulative local hits. Only the host adds the
    // two counters. This counts concurrent hits, but never a retransmission.
    Id Damage() const
    {
        if (!host) return remote;
        return own+remote<Maximum ? own+remote : Maximum;
    }

    State Outgoing() const { return {visit,target,host ? 1u : 0u,host ? Damage() : own,attempt}; }

    bool Due(uint64_t now)
    {
        if (!peer || now<next) return false;
        if (!++serial) ++serial;
        next=now+180;
        return true;
    }

    void Receive(Id sender,Id id,State msg)
    {
        if (!peer || sender!=peer || msg.attempt!=attempt || msg.visit!=target || msg.target!=visit || msg.host!=(host ? 0u : 1u) ||
            !id || (received && int32_t(id-received)<=0) || msg.hits>Maximum || msg.hits<remote) return;
        received=id;
        if (host && remote!=msg.hits) next=0;
        remote=msg.hits;
    }
};
// The robot's damage graph has three different exits. Counting only
// total HP can start its death animation with four points still left.
struct MechaLife
{
    using Id=uint32_t;
    static constexpr Id Kind=0x3150484d; // MHP1
    static constexpr Id Maximum=7, Parts=3;
    static constexpr Id Messages[Parts]={105,106,59}; // saw, missiles, body
    static constexpr Id Limits[Parts]={2,2,3};
    struct State { Id visit,target,attempt,hits[Parts]; };
    static_assert(sizeof(State)==24);
    State local{},remote{};
    Id peer=0,serial=0,received=0,applied[Parts]{};
    uint64_t next=0;
    void Bind(Id session,Id here,Id there,Id losses)
    {
        if (peer==session && local.visit==here && local.target==there && local.attempt==losses) return;
        *this={};
        if (session && here && there)
        {
            peer=session;
            local={here,there,losses,{}};
        }
    }
    bool Due(uint64_t now)
    {
        if (!peer || now<next) return false;
        if (!++serial) ++serial;
        next=now+150;
        return true;
    }
    void Receive(Id sender,Id seq,State msg)
    {
        if (!peer || peer!=sender || !seq || (received && int32_t(seq-received)<=0) ||
            msg.visit!=local.target || msg.target!=local.visit || msg.attempt!=local.attempt) return;
        for (Id i=0;i<Parts;++i)
            if (msg.hits[i]>Limits[i] || msg.hits[i]<remote.hits[i]) return;
        remote=msg;
        received=seq;
    }
    Id Total(Id i) const
    {
        Id n=local.hits[i]+remote.hits[i];
        return n<Limits[i] ? n : Limits[i];
    }
    Id Damage() const { return Total(0)+Total(1)+Total(2); }
    Id Pending() const
    {
        for (Id i=0;i<Parts;++i)
        {
            // A later body hit may arrive before the arm reactions finish.
            if (i==2 && (applied[0]<2 || applied[1]<2)) break;
            if (applied[i]<Total(i)) return Messages[i];
        }
        return 0;
    }
    void Hit(Id message,bool replay)
    {
        for (Id i=0;i<Parts;++i)
            if (Messages[i]==message && applied[i]<Limits[i])
            {
                ++applied[i];
                if (!replay) ++local.hits[i];
                next=0;
                return;
            }
    }
};
}
