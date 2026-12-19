#pragma once
// Windows x64 peers, little endian. One connected UDP socket per game. Only the configured
// endpoint can send to it. The room code authenticates each datagram, it does not encrypt it.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <bcrypt.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include "../../../native/coop/Chat.h"
#include "../../../native/coop/SessionHud.h"
#include "../../../native/coop/BossGate.h"
#include "../../../native/coop/CortexLife.h"
#include "../../../native/coop/CortexBattle.h"
#include "../../../native/coop/BossCircle.h"
#include "../../../native/coop/BossDeaths.h"
#include "../../../native/coop/BossRescue.h"
#include "../../../native/coop/BossFinish.h"

namespace Coop
{
using U = uint32_t;
constexpr U Batch = 16, Capacity = 256, Magic = 0x01535754;
struct Transform
{
    float m[4][4];
    bool Valid(bool root) const
    {
        for (int r = 0; r < 4; ++r)
            for (int c = 0; c < 4; ++c)
                if (!std::isfinite(m[r][c]) || std::abs(m[r][c]) > (r == 3 && root ? 100000.f : 128.f))
                    return false;
        return m[0][3] == 0 && m[1][3] == 0 && m[2][3] == 0 && m[3][3] == 1;
    }
};

struct Header
{
    U magic, session, sequence, area, fruit, model, count, part;
    Transform root;
};
struct Packet
{
    unsigned char mac[32];
    Header h;
    Transform joints[Batch];
};
static_assert(sizeof(Packet) == 1152);

// Separate from poses so typing works with any model and across map seams.
struct ChatPacket
{
    unsigned char mac[32];
    struct { U kind, sender, target, id, length; } h;
    char text[Chat::Limit];
};
static_assert(sizeof(ChatPacket) == 212);

// For the 51-joint player and the 1-joint spin, the last datagram has
// spare space. Carry a short history of one-shots in its unused final slot.
// The layout, MAC and size of the pose datagrams stay compatible with v06.
struct SoundEvent
{
    U serial;
    uint16_t id, ageMs;
    uint8_t volume, pitch, group, reserved;
};
struct SoundBatch
{
    static constexpr U Tag = 0x31584653;
    U tag;
    SoundEvent events[5];
};
static_assert(sizeof(SoundBatch)==sizeof(Transform));

// Match level objects by their original placement, even after a stack falls.
// All positions are in eighths of a map unit. No process-local pointers or IDs.
struct CrateKey
{
    int16_t x, y, z;
    uint16_t object;
    bool operator==(const CrateKey&) const = default;
};
struct CrateEvent { U serial; CrateKey key; };
struct CrateBatch
{
    static constexpr U Tag = 0x31585243;
    U tag, reserved;
    CrateEvent events[10];
};
static_assert(sizeof(CrateBatch)==2*sizeof(Transform));

struct Pose
{
    Header h{};
    Transform joints[Capacity]{};
    SoundBatch sounds{};
    CrateBatch crates{};
};

inline bool Newer(U a, U b) { return int32_t(a - b) > 0; }

// Commit only a complete frame. Loss of a fragment keeps the last complete pose on screen.
struct Receiver
{
    Pose current{}, pending{};
    U mask = 0;
    uint64_t seen = 0;
    bool Accept(const Packet& p, uint64_t now)
    {
        const Header& h = p.h;
        if (h.magic != Magic || !h.session || h.count >= Capacity || h.part >= (h.count ? (h.count+Batch-1)/Batch : 1) ||
            (h.count && (!h.area || !h.root.Valid(true))))
            return false;
        if (current.h.session && h.session != current.h.session && now - seen < 2000)
            return false;
        if (current.h.session == h.session && !Newer(h.sequence, current.h.sequence))
            return false;
        U start = Batch * h.part, n = std::min(Batch, h.count - start);
        for (U i=0; i<n; ++i)
            if (!p.joints[i].Valid(false))
                return false;
        if (!mask || h.session != pending.h.session || Newer(h.sequence, pending.h.sequence))
        {
            pending.h = h;
            pending.sounds = {};
            pending.crates = {};
            mask = 0;
        }
        if (h.sequence != pending.h.sequence || h.count != pending.h.count || h.area != pending.h.area ||
            h.model != pending.h.model || h.fruit != pending.h.fruit)
            return false;
        std::copy_n(p.joints, n, pending.joints + start);
        if (n && n<Batch)
        {
            SoundBatch batch;
            std::memcpy(&batch,&p.joints[Batch-1],sizeof batch);
            if (batch.tag==SoundBatch::Tag) pending.sounds=batch;
            if (n <= Batch-3)
            {
                CrateBatch crates;
                std::memcpy(&crates,&p.joints[Batch-3],sizeof crates);
                if (crates.tag == CrateBatch::Tag && !crates.reserved) pending.crates = crates;
            }
        }
        mask |= 1u << h.part;
        if (mask != (1u << std::max(1u, (h.count + Batch - 1) / Batch)) - 1)
            return false;
        current = pending;
        mask = 0;
        seen = now;
        return true;
    }
};

inline bool PrivateAddress(U ip)
{
    return (ip >> 24) == 10 || (ip >> 20) == 0xac1 || (ip >> 16) == 0xc0a8 ||
           (ip >> 22) == 0x191 || (ip >> 24) == 127; // includes 100.64.0.0/10
}

// Radmin uses 26/8 on its virtual adapter. Never route a 26/8 peer via a
// wildcard socket. Bind explicitly to the local VPN address from the launcher.
inline bool RadminAddress(U ip)
{
    return ip > 0x1a000000u && ip < 0x1affffffu;
}

inline bool ConfigureAddresses(sockaddr_in& here, sockaddr_in& there, const char* peer, const char* vpn)
{
    if (!peer || inet_pton(AF_INET, peer, &there.sin_addr) != 1) return false;
    const U target = ntohl(there.sin_addr.s_addr);
    if (!vpn) return PrivateAddress(target);
    return RadminAddress(target) && inet_pton(AF_INET, vpn, &here.sin_addr) == 1 &&
           RadminAddress(ntohl(here.sin_addr.s_addr));
}

class Link
{
    SOCKET fd = INVALID_SOCKET;
    BCRYPT_ALG_HANDLE sha = nullptr;
    bool started = false;
    unsigned char key[32]{};
    U session = 0, sequence = 0;
    // Separate authenticated stream. Older peers ignore this magic and keep
    // receiving the normal player packets (including sounds and crate events).
    static constexpr U CompanionMagic=0x31584354;
    U endRepeats=0;
    static constexpr U SkinMessage=0x314e4b53;
    U skinSession=0, skinSequence=0, peerSkin=0, lastSkin=~0u, lastPeer=0;
    uint64_t nextSkin=0;
    template<class Datagram> bool Sign(Datagram& p, unsigned char* out)
    {
        BCRYPT_HASH_HANDLE hash = nullptr;
        if (BCryptCreateHash(sha, &hash, nullptr, 0, key, sizeof key, 0)) return false;
        bool ok = !BCryptHashData(hash, reinterpret_cast<PUCHAR>(&p.h), sizeof(p)-sizeof(p.mac), 0) &&
                  !BCryptFinishHash(hash, out, sizeof(p.mac), 0);
        BCryptDestroyHash(hash);
        return ok;
    }
public:
    SessionInfo hud;
    BossFinish finish;
    BossDeaths deaths;
    BossRescue rescue;
    CortexLife life;
    MechaLife mecha;
    CortexBattle battle;
    BossGate boss, intro;
    BossCircle circle;
    Receiver rx, companion;
    Link() = default;
    Link(const Link&) = delete;
    Link& operator=(const Link&) = delete;
    ~Link()
    {
        if (fd != INVALID_SOCKET) closesocket(fd);
        if (sha) BCryptCloseAlgorithmProvider(sha, 0);
        if (started) WSACleanup();
    }
    bool Open(const char* ip, const char* code, unsigned short local=52568, unsigned short remote=52568)
    {
        if (!ip || !code || std::strlen(code) != sizeof key || std::strspn(code,"0123456789abcdef") != sizeof key)
            return false;
        std::memcpy(key, code, sizeof key);
        WSADATA data{};
        if (WSAStartup(MAKEWORD(2,2), &data)) return false;
        started = true;
        sockaddr_in here{}, there{};
        here.sin_family = there.sin_family = AF_INET;
        here.sin_port = htons(local);
        there.sin_port = htons(remote);
        if (!ConfigureAddresses(here, there, ip, std::getenv("CTCOOP_RADMIN_IP")))
            return false;
        if (BCryptOpenAlgorithmProvider(&sha, BCRYPT_SHA256_ALGORITHM, nullptr, BCRYPT_ALG_HANDLE_HMAC_FLAG) ||
            BCryptGenRandom(nullptr, reinterpret_cast<PUCHAR>(&session), sizeof session, BCRYPT_USE_SYSTEM_PREFERRED_RNG))
            return false;
        session |= 1;
        fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        u_long nonblock = 1;
        return fd != INVALID_SOCKET && !ioctlsocket(fd,FIONBIO,&nonblock) &&
               !bind(fd, reinterpret_cast<sockaddr*>(&here), sizeof here) &&
               !connect(fd, reinterpret_cast<sockaddr*>(&there), sizeof there);
    }
private:
    bool SendParts(const Pose& pose,U magic)
    {
        if (pose.h.count >= Capacity) return false;
        Packet p{};
        p.h = pose.h;
        p.h.magic = magic;
        p.h.session = session;
        p.h.sequence = sequence;
        for (U start=0; start<std::max(1u,pose.h.count); start+=Batch)
        {
            p.h.part = start/Batch;
            U n=std::min(Batch,pose.h.count-start);
            std::copy_n(pose.joints+start,n,p.joints);
            if (n && n<Batch)
                std::memcpy(&p.joints[Batch-1],&pose.sounds,sizeof pose.sounds);
            if (n && n<=Batch-3)
                std::memcpy(&p.joints[Batch-3],&pose.crates,sizeof pose.crates);
            if (!Sign(p,p.mac) || send(fd,reinterpret_cast<const char*>(&p),sizeof p,0) != sizeof p)
                return false;
        }
        return true;
    }
public:
    bool Send(const Pose& pose,const Pose* extra=nullptr)
    {
        ++sequence;
        if (!SendParts(pose,Magic)) return false;
        if (extra && pose.h.count && extra->h.area==pose.h.area && extra->h.count)
        {
            endRepeats=3;
            return SendParts(*extra,CompanionMagic);
        }
        if (endRepeats)
        {
            --endRepeats;
            static const Pose ended{};
            return SendParts(ended,CompanionMagic);
        }
        return true;
    }
    void SendChat(U kind, U id, std::string_view text)
    {
        if (!rx.current.h.session || !id || text.size() > Chat::Limit) return;
        ChatPacket p{};
        p.h = {kind,session,rx.current.h.session,id,U(text.size())};
        if (!text.empty()) std::memcpy(p.text,text.data(),text.size());
        if (Sign(p,p.mac)) send(fd,reinterpret_cast<const char*>(&p),sizeof p,0);
    }
    void SendFinish(uint64_t now)
    {
        if (rx.current.h.session!=finish.peer || !finish.Due(now)) return;
        auto state=finish.Outgoing();
        SendChat(BossFinish::Kind,finish.serial,{reinterpret_cast<const char*>(&state),sizeof state});
    }
    void SendRescue(uint64_t now)
    {
        if (rx.current.h.session!=rescue.peer || !rescue.Due(now)) return;
        SendChat(BossRescue::Kind,rescue.serial,{reinterpret_cast<const char*>(&rescue.local),sizeof rescue.local});
    }
    void SendDeaths(uint64_t now)
    {
        if (rx.current.h.session!=deaths.peer || !deaths.Due(now)) return;
        auto state=deaths.Outgoing();
        SendChat(BossDeaths::Kind,deaths.serial,{reinterpret_cast<const char*>(&state),sizeof state});
    }
    void SendBattle(uint64_t now)
    {
        if (rx.current.h.session!=battle.peer || !battle.Due(now)) return;
        CortexBattle::Datagram p{};
        p.h={battle.Protocol(),session,battle.peer,battle.serial};
        p.state=battle.local;
        if (Sign(p,p.mac)) send(fd,reinterpret_cast<const char*>(&p),sizeof p,0);
    }
    void SendLife(uint64_t now)
    {
        if (rx.current.h.session==mecha.peer && mecha.Due(now))
        {
            auto state=mecha.local;
            SendChat(MechaLife::Kind,mecha.serial,{reinterpret_cast<const char*>(&state),sizeof state});
        }
        if (rx.current.h.session!=life.peer || !life.Due(now)) return;
        auto state=life.Outgoing();
        SendChat(CortexLife::Kind,life.serial,{reinterpret_cast<const char*>(&state),sizeof state});
    }
    void SendBoss(uint64_t now)
    {
        if (!rx.current.h.session) return;
        auto send=[&](BossGate& gate,U kind) {
            if (!gate.Due(now)) return;
            auto state=gate.Outgoing();
            SendChat(kind,gate.serial,{reinterpret_cast<const char*>(&state),sizeof state});
        };
        if (circle.Due(now))
            SendChat(BossCircle::Kind,circle.serial,{reinterpret_cast<const char*>(&circle.local),sizeof circle.local});
        send(intro,BossGate::IntroKind);
        send(boss,BossGate::Kind);
    }
    void SendHud(const SessionInfo::State& value,uint64_t now)
    {
        if (hud.Due(rx.current.h.session,value,now))
            SendChat(SessionInfo::Kind,hud.serial,{reinterpret_cast<const char*>(&value),sizeof value});
    }
    void SendSkin(U value,uint64_t now)
    {
        if (!rx.current.h.session || !sequence || value>3) return;
        if (lastSkin==value && lastPeer==rx.current.h.session && now<nextSkin) return;
        char id=static_cast<char>(value);
        SendChat(SkinMessage,sequence,{&id,1});
        lastSkin=value;
        lastPeer=rx.current.h.session;
        nextSkin=now+800;
    }
    U PeerSkin() const { return rx.current.h.session==skinSession ? peerSkin : 0; }

    bool Poll(uint64_t now, Chat* messages = nullptr)
    {
        bool updated = false;
        for (int i=0; i<64; ++i)
        {
            Packet p;
            int got = recv(fd,reinterpret_cast<char*>(&p),sizeof p,0);
            if (got == SOCKET_ERROR)
            {
                // A UDP send before the peer opens its port can leave a
                // reset in the receive queue. Drain it within the same
                // bounded poll so it cannot hide the first real poses.
                if (WSAGetLastError()==WSAECONNRESET) continue;
                break;
            }
            unsigned char expected[32];
            if (got==sizeof(CortexBattle::Datagram))
            {
                CortexBattle::Datagram frame;
                std::memcpy(&frame,&p,sizeof frame);
                const auto& h=frame.h;
                if (h.kind!=battle.Protocol() || h.sender!=rx.current.h.session || h.recipient!=session ||
                    !Sign(frame,expected)) continue;
                unsigned diff=0;
                for (unsigned j=0;j<sizeof expected;++j) diff|=expected[j]^frame.mac[j];
                if (!diff) battle.Receive(h.sender,h.seq,frame.state,now);
                continue;
            }
            if (messages && got == sizeof(ChatPacket))
            {
                ChatPacket msg;
                std::memcpy(&msg,&p,sizeof msg);
                const auto& h = msg.h;
                if (!h.sender || h.sender != rx.current.h.session || h.sender != messages->peer ||
                    h.target != session || h.length > Chat::Limit || !Sign(msg,expected)) continue;
                unsigned diff = 0;
                for (unsigned j=0; j<sizeof expected; ++j) diff |= expected[j]^msg.mac[j];
                if (diff) continue;
                if (h.kind==SessionInfo::Kind && h.length==sizeof(SessionInfo::State))
                {
                    SessionInfo::State state;
                    std::memcpy(&state,msg.text,sizeof state);
                    hud.Receive(h.sender,h.id,state,now);
                    continue;
                }
                if (h.kind==MechaLife::Kind && h.length==sizeof(MechaLife::State))
                {
                    MechaLife::State state;
                    std::memcpy(&state,msg.text,sizeof state);
                    mecha.Receive(h.sender,h.id,state);
                    continue;
                }
                if (h.kind==CortexLife::Kind && h.length==sizeof(CortexLife::State))
                {
                    CortexLife::State state;
                    std::memcpy(&state,msg.text,sizeof state);
                    life.Receive(h.sender,h.id,state);
                }
                if (h.kind==BossRescue::Kind && h.length==sizeof(BossRescue::State))
                {
                    BossRescue::State state;
                    std::memcpy(&state,msg.text,sizeof state);
                    rescue.Receive(h.sender,h.id,state,now);
                }
                if (h.kind==BossCircle::Kind && h.length==sizeof(BossCircle::State))
                {
                    BossCircle::State state;
                    std::memcpy(&state,msg.text,sizeof state);
                    circle.Receive(h.sender,h.id,state,now);
                }
                if (h.kind==BossFinish::Kind && h.length==sizeof(BossFinish::State))
                {
                    BossFinish::State state;
                    std::memcpy(&state,msg.text,sizeof state);
                    finish.Receive(h.sender,h.id,state,now);
                }
                if (h.kind==BossDeaths::Kind && h.length==sizeof(BossDeaths::State))
                {
                    BossDeaths::State state;
                    std::memcpy(&state,msg.text,sizeof state);
                    deaths.Receive(h.sender,h.id,state);
                }
                if ((h.kind==BossGate::Kind || h.kind==BossGate::IntroKind) && h.length==sizeof(BossGate::State))
                {
                    BossGate::State state;
                    std::memcpy(&state,msg.text,sizeof state);
                    (h.kind==BossGate::IntroKind ? intro : boss).Receive(h.sender,h.id,state,now);
                }
                if (h.kind==SkinMessage && h.length==1 && static_cast<unsigned char>(msg.text[0])<=3 &&
                    (skinSession!=h.sender || int32_t(h.id-skinSequence)>0))
                {
                    skinSession=h.sender;
                    skinSequence=h.id;
                    peerSkin=msg.text[0];
                }
                if (h.kind == Chat::Ack && !h.length) messages->Confirm(h.id);
                if (h.kind == Chat::Message && messages->Receive(h.id,{msg.text,h.length},now))
                    SendChat(Chat::Ack,h.id,{});
                continue;
            }
            if (got != sizeof p || !Sign(p,expected)) continue;
            unsigned diff = 0;
            for (unsigned j=0; j<sizeof expected; ++j) diff |= expected[j]^p.mac[j];
            if (diff) continue;
            if (p.h.magic==CompanionMagic)
            {
                if (!rx.current.h.session || p.h.session!=rx.current.h.session ||
                    (p.h.count && (p.h.model!=84 || p.h.count!=50 || !p.h.area))) continue;
                // Never let a companion update the player's state, clock or events.
                p.h.magic=Magic;
                companion.Accept(p,now);
            }
            else if (rx.Accept(p,now))
            {
                if (companion.current.h.session && companion.current.h.session!=p.h.session)
                    companion={};
                updated=true;
            }
        }
        return updated;
    }
};
}
