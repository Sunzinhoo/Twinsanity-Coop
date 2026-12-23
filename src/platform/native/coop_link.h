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
#include <unordered_set>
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

// Signed session extension. Only the host offers this mode. Each peer
// echoes the other's visit so a delayed packet cannot revive a new life.
struct SyncMode
{
    // SNC2: never negotiate the old address-dependent barrier with a v26 peer.
    static constexpr U Kind=0x32434e53, Seconds=5;
    struct State
    {
        U enabled,area,visit,grounded,failed;
        BossGate::State scene;
        U waiting,separate;
        BossRescue::State rescue;
        Transform eye;
    };
    static_assert(sizeof(State)<=Chat::Limit);
    U peer=0,serial=0,received=0,visit=0,area=0;
    uint64_t seen=0,next=0;
    State remote{};
    BossGate scene;
    U lockedEcho=0,separate=0,conflictVisit=0;
    uint64_t conflictSince=0, restartTogetherUntil=0;
    BossRescue field;
    bool host=false,offer=false;

    // A separate reply keeps SNC2 compatible with older peers. Only answer
    // a specific waiting visit, never infer completion from an arrival echo.
    static constexpr U FinishedKind=0x314e4353; // SCN1
    struct Finished { U key,target; };
    std::unordered_set<U> completed;
    U watching=0;
    bool campaign=false,confirmed=false;

    void Started()
    {
        watching=campaign && !scene.waiting ? scene.arena : 0;
    }
    U FinishedWatching()
    {
        U key=watching;
        watching=0;
        if (key) { completed.insert(key); next=0; }
        return key;
    }
    Finished Reply(uint64_t now) const
    {
        const auto& other=remote.scene;
        if (!Active(now) || !remote.waiting || !other.visit || !completed.count(other.arena) ||
            (other.arena==scene.arena && (scene.waiting || lockedEcho==other.visit))) return {};
        return {other.arena,other.visit};
    }
    void Confirm(U from,Finished reply,uint64_t now)
    {
        if (from==peer && Active(now) && campaign && scene.waiting && reply.key==scene.arena &&
            reply.target==scene.visit) confirmed=true;
    }

    bool Active(uint64_t now) const
    {
        return peer && remote.enabled && (!host || offer) && now-seen<8000;
    }
    void Receive(U from,U seq,const State& value,uint64_t now)
    {
        if (!from || !seq || value.enabled>1 || value.grounded>1 || value.failed>1 ||
            value.waiting>1 || (value.waiting && value.separate) ||
            (value.scene.arena && !value.scene.visit) ||
            (!value.scene.arena && (value.scene.visit || value.scene.echo || value.waiting || value.separate)) ||
            (value.area && !value.visit) || (from==peer && int32_t(seq-received)<=0)) return;
        if (from!=peer)
        {
            peer=from;
            completed.clear();
            restartTogetherUntil=0;
            scene={};
            LeaveScene();
            field={};
            next=0;
        }
        if (value.enabled!=remote.enabled || value.visit!=remote.visit) next=0;
        received=seq;
        seen=now;
        remote=value;
        if (!Active(now)) return;
        scene.Receive(from,seq,value.scene,now);
        if (area && value.area==area && value.rescue.remaining<=Seconds*1000)
            field.Receive(from,seq,value.rescue,now);
    }
    bool StartFieldRescue(U session,BossRescue::Point p,uint64_t now)
    {
        // The peer may have entered the same chunk just now. Only a fresh,
        // authenticated visit can open the countdown; an old visit cannot
        // approve a return or supply a position in this one.
        if (!Active(now) || peer!=session || !area || remote.area!=area || !remote.visit ||
            now-seen>=3000 || field.failed || field.Ghost() || now<field.shield) return false;
        field.Bind(peer,visit,remote.visit,0);
        return field.StartCountdown(p,now,Seconds*1000);
    }
    bool PartnerFailed(uint64_t now) const
    {
        return Active(now) && remote.failed && remote.area==area && remote.visit==field.local.target &&
               remote.rescue.visit==field.local.target && remote.rescue.target==field.local.visit;
    }
    void Enter(U here)
    {
        if (here==area) return;
        area=here;
        if (!++visit) ++visit;
        next=0;
    }
    bool Due(uint64_t now,bool bossDown=false)
    {
        if ((host && !offer) || (!host && !Active(now))) return false;
        if (now<next && field.next && scene.next) return false;
        if (!++serial) ++serial;
        next=now+(bossDown || field.PartnerDown(now) ? 33 : field.Ghost() || scene.waiting ? 65 : 220);
        field.next=scene.next=next;
        return true;
    }
    State Outgoing(uint64_t now,bool grounded,const Transform& camera) const
    {
        State s{};
        s.enabled=host ? offer : Active(now);
        if (s.enabled)
        {
            s.area=area;
            s.visit=visit;
            s.grounded=grounded;
            s.failed=field.failed;
            s.rescue=field.local;
            s.scene=scene.Outgoing();
            s.waiting=scene.waiting;
            s.separate=separate;
            if (!scene.waiting) s.scene.echo=lockedEcho;
            s.eye=camera;
        }
        return s;
    }
    // GraphState::Read allocates linked nodes individually. Address
    // differences vary across PCs, even for the very same script.
    template<class Node> static U SceneStep(U key,U graph,const Node* first,const Node* current)
    {
        U index=1;
        for (auto* node=first; node; node=node->next,++index)
            if (node==current) return ((key^graph)*16777619u^index)*16777619u;
        return (key^graph)*16777619u*16777619u; // no active state
    }

    // Keep the last acknowledgement after release, even if the other PC
    // misses it. Never acknowledge the next visit until we reach it too.
    void LeaveScene()
    {
        scene.Leave();
        watching=0;
        campaign=confirmed=false;
        lockedEcho=separate=conflictVisit=0;
        conflictSince=0;
        next=0;
    }
    bool Arrive(U key,uint64_t now,bool allowCatchup=false)
    {
        if (!Active(now) || scene.peer!=peer) return false;
        LeaveScene();
        scene.Arrive(key,peer,now,true);
        campaign=allowCatchup;
        return scene.waiting;
    }
    // In a two-player room only the local arrival can start a notice.
    // The other player may already be here while our echo is in flight.
    U MissingAtScene() const
    {
        if (!scene.waiting) return 0;
        const auto& other=scene.remote;
        bool arrived=other.arena==scene.arena && other.visit &&
                     (!other.echo || other.echo==scene.visit);
        return arrived ? 0 : 1;
    }
    BossGate::Result Tick(U session,bool connected,uint64_t now)
    {
        // A fresh mutual arrival takes precedence over proof sent just
        // before the other player arrived. Keep the shared ballot in sync.
        auto result=scene.Tick(session,connected,now,true);
        if (result!=BossGate::None)
        {
            if (result==BossGate::Together) lockedEcho=scene.remote.visit;
            next=0;
            return result;
        }
        // A checkpoint can put us inside a director both players finished.
        // Give a simultaneous restart time to announce its own arrival first.
        if (scene.waiting && confirmed && connected && session==peer && Active(now) &&
            now-scene.seen<=1200 && !(remote.waiting && remote.scene.arena==scene.arena) &&
            (!completed.count(scene.arena) ||
             (now-scene.began>=500 && now>=restartTogetherUntil)))
        {
            scene.waiting=false;
            next=0;
            return BossGate::PartnerFinished;
        }
        // Only two blocked directors can deadlock. A partner still walking,
        // or a retained acknowledgement of a past scene, must never time out.
        if (scene.waiting && session==peer && connected && Active(now) &&
            now-scene.seen<=1200 && scene.remote.arena && scene.remote.arena!=scene.arena &&
            (remote.waiting || remote.separate==scene.visit))
        {
            if (conflictVisit!=scene.remote.visit)
            {
                conflictVisit=scene.remote.visit;
                conflictSince=now;
            }
            if (remote.separate==scene.visit || now-conflictSince>=1500)
            {
                // Repeat the release for the other visit on later heartbeats.
                separate=conflictVisit;
                scene.waiting=false;
                next=0;
                return BossGate::DifferentScenes;
            }
        }
        else conflictVisit=0;
        return BossGate::None;
    }
};

// A ballot belongs to one acknowledged pair of scene visits. Votes are
// monotonic within that pair, so duplicate and reordered packets are harmless.
struct SceneVote
{
    static constexpr U Kind=0x31544f56;
    struct State { U scene,visit,target,icon,yes,ack; };
    State local{};
    U peer=0,serial=0,otherIcon=1;
    bool acknowledged=false;
    uint64_t next=0,ready=0,repeatUntil=0;

    void Begin(U session,U scene,U visit,U target,U icon)
    {
        *this={};
        peer=session;
        local={scene,visit,target,icon,0,0};
    }
    void Receive(U from,const State& state)
    {
        if (!peer || peer!=from || state.scene!=local.scene || state.visit!=local.target ||
            state.target!=local.visit || state.icon<1 || state.icon>3 || state.yes>1 || state.ack>1) return;
        otherIcon=state.icon;
        if (state.yes && !local.ack) { local.ack=1; next=0; }
        if (local.yes && state.yes && state.ack) acknowledged=true;
    }
    void Accept()
    {
        local.yes=1;
        next=0;
    }
    bool Approved(uint64_t now)
    {
        if (!local.yes || (peer && (!local.ack || !acknowledged))) return false;
        if (!ready) ready=now+(peer ? 400 : 160);
        return now>=ready;
    }
    bool Due(uint64_t now)
    {
        if (!peer || now<next || (repeatUntil && now>=repeatUntil)) return false;
        next=now+65;
        if (!++serial) ++serial;
        return true;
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
    // Adjacent frames can overlap on a VPN. A fast first fragment of N+1
    // must not discard the remaining fragments of N.
    struct Assembly { Pose pose{}; U mask=0; };
    Assembly frames[2]{};
    Pose current{};
    uint64_t seen=0;

    // A current position can move the last valid skeleton, but it cannot
    // advance the event stream, change models or certify a safe landing.
    struct Position { U area,model,count; Transform root; };
    static constexpr U PositionKind=0x31534f50; // POS1
    Position position{};
    U positionSeq=0;
    uint64_t positionAt=0;
    void Track(U from,U seq,const Position& pos,uint64_t now)
    {
        if (!from || from!=current.h.session || !Newer(seq,current.h.sequence) ||
            (positionAt && !Newer(seq,positionSeq)) || !pos.count || pos.count>=Capacity ||
            !pos.area || !pos.root.Valid(true)) return;
        position=pos;
        positionSeq=seq;
        positionAt=now;
    }
    const Transform* RecentRoot(uint64_t now) const
    {
        if (positionAt && now-positionAt<400 && Newer(positionSeq,current.h.sequence) &&
            position.area==current.h.area && position.model==current.h.model &&
            position.count==current.h.count) return &position.root;
        return now-seen<400 && current.h.count ? &current.h.root : nullptr;
    }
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
        auto& slot=frames[h.sequence%2];
        auto& pending=slot.pose;
        auto& mask=slot.mask;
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
        if (mask & (1u<<h.part)) return false;
        if (n) Track(h.session,h.sequence,{h.area,h.model,h.count,h.root},now);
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
        if (current.h.session!=h.session)
        {
            positionAt=0;
            auto& other=frames[(h.sequence+1)%2];
            if (other.pose.h.session!=h.session) other.mask=0;
        }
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
    uint64_t nextSkin=0,nextPosition=0;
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
    SyncMode sync;
    SceneVote vote;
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
    bool Online(uint64_t now) const
    {
        U id=rx.current.h.session;
        return id && (now-rx.seen<3000 || (rx.positionAt && now-rx.positionAt<3000) ||
                      (sync.peer==id && sync.received && now-sync.seen<3000) ||
                      hud.Fresh(id,now));
    }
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
        // Two 51/50-joint actors generate up to eight datagrams per tick.
        // Give the game thread room for a short loading stall.
        int buffer=512*1024;
        if (fd!=INVALID_SOCKET)
            setsockopt(fd,SOL_SOCKET,SO_RCVBUF,reinterpret_cast<const char*>(&buffer),sizeof buffer);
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
    // A small authenticated position also fits links dropping large datagrams.
    // The first complete pose still establishes the peer and the skeleton.
    void SendPosition(const Header& h,uint64_t now)
    {
        if (now<nextPosition || !rx.current.h.session || !h.area || !h.count) return;
        nextPosition=now+100;
        Receiver::Position pos{h.area,h.model,h.count,h.root};
        SendChat(Receiver::PositionKind,sequence,{reinterpret_cast<const char*>(&pos),sizeof pos});
    }
    void SendVote(uint64_t now)
    {
        if (vote.peer==rx.current.h.session && vote.Due(now))
            SendChat(SceneVote::Kind,vote.serial,{reinterpret_cast<const char*>(&vote.local),sizeof vote.local});
    }
    void SendSync(uint64_t now,bool grounded,const Transform& camera)
    {
        if (!rx.current.h.session || !sync.Due(now,rescue.PartnerDown(now))) return;
        auto state=sync.Outgoing(now,grounded,camera);
        SendChat(SyncMode::Kind,sync.serial,{reinterpret_cast<const char*>(&state),sizeof state});
        // Repeat until the request disappears, including after a dropped reply.
        if (sync.peer==rx.current.h.session)
        {
            auto reply=sync.Reply(now);
            if (reply.key)
                SendChat(SyncMode::FinishedKind,sync.serial,{reinterpret_cast<const char*>(&reply),sizeof reply});
        }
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
                if (h.kind==Receiver::PositionKind && h.length==sizeof(Receiver::Position))
                {
                    Receiver::Position pos;
                    std::memcpy(&pos,msg.text,sizeof pos);
                    rx.Track(h.sender,h.id,pos,now);
                    continue;
                }
                if (h.kind==SceneVote::Kind && h.length==sizeof(SceneVote::State))
                {
                    SceneVote::State state;
                    std::memcpy(&state,msg.text,sizeof state);
                    vote.Receive(h.sender,state);
                    continue;
                }
                if (h.kind==SyncMode::FinishedKind && h.length==sizeof(SyncMode::Finished))
                {
                    SyncMode::Finished reply;
                    std::memcpy(&reply,msg.text,sizeof reply);
                    sync.Confirm(h.sender,reply,now);
                    continue;
                }
                if (h.kind==SyncMode::Kind && h.length==sizeof(SyncMode::State))
                {
                    SyncMode::State state;
                    std::memcpy(&state,msg.text,sizeof state);
                    sync.Receive(h.sender,h.id,state,now);
                    continue;
                }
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
