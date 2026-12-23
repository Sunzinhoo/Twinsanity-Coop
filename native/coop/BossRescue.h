#pragma once
#include <cmath>
#include <cstdint>

struct InstanceContext;
namespace Coop
{
bool InterceptBossHit(InstanceContext* player, bool fatal);
bool InterceptFieldHit(InstanceContext* player, bool fatal);
bool PreserveLastLife();

// The fallen player's clock owns the countdown. The survivor echoes the
// current knockdown on each heartbeat, regardless of their position.
struct BossRescue
{
    using Id=uint32_t;
    static constexpr Id Kind=0x32565352; // RSV2
    static constexpr Id Duration=10000;
    struct Point { float x,y,z; };
    struct State { Id visit,target,attempt,down,remaining,aliveFor; Point spot; };
    static_assert(sizeof(State)==36);
    Id peer=0,serial=0,received=0,counter=0;
    State local{},remote{};
    uint64_t next=0,seen=0,deadline=0,shield=0;
    bool failed=false;

    void Bind(Id session,Id here,Id there,Id losses)
    {
        if (session==peer && local.visit==here && local.target==there && local.attempt==losses) return;
        *this={};
        if (!session || !here || !there) return;
        peer=session;
        local.visit=here;
        local.target=there;
        local.attempt=losses;
    }
    static bool Valid(Point p)
    {
        return std::abs(p.x)<10000 && std::abs(p.y)<10000 && std::abs(p.z)<10000;
    }
    bool Compatible(uint64_t now) const { return peer && received && now-seen<1500; }
    bool Ghost() const { return local.down!=0; }
    bool PartnerDown(uint64_t now) const { return Compatible(now) && remote.down && now-seen<remote.remaining; }
    Id TimeLeft(uint64_t now) const
    {
        if (Ghost()) return deadline>now ? Id(deadline-now) : 0;
        return PartnerDown(now) ? Id(remote.remaining-(now-seen)) : 0;
    }
    void Receive(Id sender,Id seq,State msg,uint64_t now)
    {
        if (!peer || sender!=peer || msg.visit!=local.target || msg.target!=local.visit ||
            msg.attempt!=local.attempt || !seq || (received && int32_t(seq-received)<=0) ||
            msg.remaining>Duration || bool(msg.down)!=bool(msg.remaining) ||
            (msg.down && msg.aliveFor) || !Valid(msg.spot)) return;
        if (remote.down!=msg.down)
        {
            next=0;
            local.aliveFor=0;
        }
        received=seq;
        remote=msg;
        seen=now;
    }
    bool Due(uint64_t now)
    {
        if (!peer || now<next) return false;
        if (!++serial) ++serial;
        next=now+((Ghost() || remote.down || now<shield) ? 65 : 320);
        return true;
    }
    bool Fall(Point p,uint64_t now,Id duration=Duration)
    {
        return Compatible(now) && StartCountdown(p,now,duration);
    }
    // Starting a field countdown can precede the first return echo. Tick
    // still requires an explicit live acknowledgement for this knockdown.
    bool StartCountdown(Point p,uint64_t now,Id duration)
    {
        if (!peer || !Valid(p) || failed || Ghost() || now<shield) return false;
        if (!++counter) ++counter;
        local.down=counter;
        local.spot=p;
        local.remaining=duration;
        local.aliveFor=0;
        deadline=now+duration;
        next=0;
        return true;
    }
    enum Result { None,Revived,Expired,BothDown };
    Result Tick(bool available,uint64_t now,bool partnerFailed=false)
    {
        if (failed) return None;
        if (!Ghost())
        {
            // Keep echoing until the owner announces the return, even when
            // the displayed timer reaches zero between two packets.
            Id echo=available && Compatible(now) ? remote.down : 0;
            if (local.aliveFor!=echo)
            {
                local.aliveFor=echo;
                next=0;
            }
            return None;
        }

        local.remaining=TimeLeft(now);
        Result result=None;
        // The other side may have resolved a simultaneous fall before its
        // first down heartbeat went out. A latched failure covers that race.
        if (partnerFailed || PartnerDown(now)) result=BothDown;
        else if (!local.remaining)
            result=available && Compatible(now) && remote.aliveFor==local.down ? Revived : Expired;
        if (result==None) return None;
        local.down=local.remaining=0;
        next=0;
        if (result==Revived) shield=now+2000;
        else failed=true;
        return result;
    }
};
}
