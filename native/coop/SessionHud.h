#pragma once
#include <cstdint>
#include <string>

namespace Coop
{
// Only the sender's own display data travels over the network. Names
// already arrive from the launcher during the room handshake.
struct SessionInfo
{
    using Id=uint32_t;
    static constexpr Id Kind=0x31445548; // HUD1
    enum : Id { Playing, Dead, Ghost, Unknown=100 };
    struct State
    {
        Id joined=0, died=0, lives=Unknown, icon=1, status=Playing;
        bool operator==(const State&) const = default;
    };
    static_assert(sizeof(State)==20);
    State remote{},sent{};
    Id peer=0,received=0,target=0,serial=0;
    uint64_t seen=0,next=0;
    bool Due(Id session,const State& value,uint64_t now)
    {
        if (!session || !value.joined || (session==target && value==sent && now<next)) return false;
        sent=value;
        target=session;
        next=now+600;
        if (!++serial) ++serial;
        return true;
    }
    bool Receive(Id session,Id seq,State data,uint64_t now)
    {
        if (!session || !seq || (session==peer && int32_t(seq-received)<=0) ||
            !data.joined || data.lives>Unknown || data.icon<1 || data.icon>3 || data.status>Ghost) return false;
        remote=data;
        peer=session;
        received=seq;
        seen=now;
        return true;
    }
    bool Fresh(Id session,uint64_t now) const
    {
        return session && peer==session && received && now-seen<2400;
    }
};

struct SessionHud
{
    struct Row
    {
        std::string name;
        SessionInfo::State data;
    } mine,other;
    bool visible=false,paired=false,guest=false;
    // From the existing RSV2 countdown. Only the standing partner sees it.
    uint32_t reviveMs=0;
    uint32_t announced=0;
    uint64_t entrance=0;

    // Only a new authenticated pose session can trigger another chime.
    // Keep the ID through loading screens, lost packets and respawns.
    bool Welcome(uint32_t session,uint64_t now)
    {
        if (!visible || !paired || !session || session==announced) return false;
        announced=session;
        entrance=now;
        return true;
    }
    float Slide(uint64_t now) const
    {
        if (!announced || now<entrance || now-entrance>=540) return 0.f;
        float tail=1.f-float(now-entrance)/540.f;
        return 292.f*tail*tail*(1.3f-2.3f*tail);
    }
};
inline SessionHud sessionHud;
}
