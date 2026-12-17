#ifdef _WIN32
#include "coop_link.h"
#include "coop.h"
#include "../../../native/coop/PartnerTag.h"
#include "../../../native/coop/AdminMenu.h"
#include "ui/nativeui.h"
#include "../../../native/coop/Playback.h"
#include "../../../native/coop/Effects.h"
#include "../../../native/coop/StepSignals.h"
#include "../../../native/coop/Crates.h"
#include "../../../native/coop/CrateSignals.h"
#include "fixes.h"
#include "native.h"
#include "game/animation.h"
#include "game/agentparts.h"
#include "game/commands.h"
#include "game/decals.h"
#include "game/particles.h"
#include "game/instanceparticles.h"
#include "game/layout.h"
#include "game/chunkdata.h"
#include "game/collision.h"
#include "game/clock.h"
#include "game/controllers.h"
#include "game/gamecontroller.h"
#include "game/instances.h"
#include "game/lights.h"
#include "game/math.h"
#include "game/objectnode.h"
#include "game/objects.h"
#include "game/oleg.h"
#include "game/place.h"
#include "game/player.h"
#include "game/reference.h"
#include "game/resources.h"
#include "game/renderer.h"
#include "game/sound.h"
#include "game/view.h"
#include "platform/graphics.h"
#include "platform/math.h"
#include "../../../native/coop/SkinModel.h"
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cwchar>

namespace Coop
{
namespace
{
Link link;
Pose local, interpolated;
PosePlayback playback;
SendClock sender;
EffectHistory outgoing;
EffectQueue incoming;
CrateStream crateStream;
const bool checkSounds = std::getenv("TWIN_SOUND_CHECK") != nullptr;
std::atomic<const char*> status{nullptr};
bool enabled, together, hostRole;
U collected;
uint64_t lastPose, lastDraw, lastDisplay;
InstanceContext* controlled;
struct MotionStats
{
    double start;
    U sent, received, drawn, blended;
    U sounds, played, skipped, steps, sand;
} stats{};
constexpr uint64_t PoseGraceMs = 3000;
constexpr U PausedModel = 0xfffffffeu; // Only on an empty, inactive heartbeat.

// Separate diagnostics for sharing. Never copy the game's general log, command
// line, disk paths, network addresses, room credentials or player settings.
FILE* report;
void Record(const char* format, ...) __attribute__((format(printf, 1, 2)));
void Record(const char* format, ...)
{
    if (!report) return;
    SYSTEMTIME t;
    GetSystemTime(&t);
    std::fprintf(report, "%02d:%02d:%02d.%03d UTC | ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    va_list args;
    va_start(args, format);
    std::vfprintf(report, format, args);
    va_end(args);
    std::fputc('\n', report);
    std::fflush(report);
}

void OpenReport(bool guest)
{
    wchar_t path[32768];
    DWORD n = GetModuleFileNameW(nullptr, path, 32768);
    if (!n || n >= 32600) return;
    wchar_t* slash = std::wcsrchr(path, L'\\');
    if (!slash) return;
    std::wcscpy(slash+1, L"Logs");
    if (!CreateDirectoryW(path, nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) return;
    SYSTEMTIME t;
    GetSystemTime(&t);
    std::swprintf(slash+5, 128, L"\\Coop-%04d%02d%02d-%02d%02d%02d-%03d-%ls-%lu.log",
                  t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond,t.wMilliseconds,
                  guest ? L"Parceiro" : L"Host",GetCurrentProcessId());
    report = _wfopen(path, L"wbx");
    if (!report) Native::Log("coop: could not create session log");
    Record("Coop 20 | %s | %s | %04d-%02d-%02d", guest ? "Parceiro" : "Host",
           std::getenv("CTCOOP_RADMIN_IP") ? "Radmin" : "LAN/VPN", t.wYear,t.wMonth,t.wDay);
}

void TraceState(uint64_t now, const char* name, const char* reason)
{
    static const char* lastReason;
    static uint64_t lastReport;
    static U lastArea, lastPeerArea, lastModel, lastPeerModel;
    const Header& peer = link.rx.current.h;
    if (!report || (lastReason == reason && lastArea == local.h.area && lastPeerArea == peer.area &&
                    lastModel == local.h.model && lastPeerModel == peer.model && now-lastReport < 5000)) return;
    lastReport = now;
    lastReason = reason;
    lastArea = local.h.area;
    lastPeerArea = peer.area;
    lastModel = local.h.model;
    lastPeerModel = peer.model;
    const auto& display = playback.Latest();
    auto age = [now](uint64_t stamp) { return stamp ? static_cast<long long>(now-stamp) : -1LL; };
    Record("%s | mapa=%s estado=%u | areas=%08x/%08x modelos=%u/%u juntas=%u/%u | "
           "ms desde dados=%lld pose=%lld desenho=%lld captura=%lld | seq=%u | "
           "local=(%.1f,%.1f,%.1f) parceiro=(%.1f,%.1f,%.1f)",
           reason, name ? name : "-", G_GameController ? G_GameController->State() : 0,
           local.h.area,peer.area,local.h.model,peer.model,local.h.count,peer.count,
           age(link.rx.seen),age(lastDisplay),age(lastDraw),age(lastPose),peer.sequence,
           local.h.root.m[3][0],local.h.root.m[3][1],local.h.root.m[3][2],
           display.h.root.m[3][0],display.h.root.m[3][1],display.h.root.m[3][2]);
}

void SetRoot(Transform& root, const Matrix4x4& world)
{
    static_assert(sizeof world == sizeof root);
    std::memcpy(&root, &world, sizeof world);
    for (int i=0; i<4; ++i) root.m[i][3] = i == 3 ? 1.f : 0.f;
}

U Area(const char* name);

ChunkData* VisibleChunk(ChunkData* here, U area)
{
    if (!here || !here->name.string) return nullptr;
    if (Area(here->name.string) == area) return here;
    // At a map seam each PC can be on a different side of the same portal.
    // Only use the neighbour's transform if the game drew it in this frame.
    for (auto* edge = here->links; edge; edge = edge->next)
    {
        auto* next = edge->linkedData;
        if (edge->flags.hasLinkedData && next && next->flags.state == ChunkShown &&
            next->drawnFrame == g_RenderedFrames && next->name.string && Area(next->name.string) == area)
            return next;
    }
    return nullptr;
}

// A spin uses a different OGI from an idle animation. Resolve the remote model
// through the current player's slots, never through an unchecked network index.
// Do not keep resource pointers across frames or level changes.
GameOGI* PartnerModel(InstanceContext* player, const Header& pose)
{
    auto* model = static_cast<ModelNode*>(GetGameNode(&player->nodes, NodeModel));
    auto matches = [&](GameOGI* ogi) {
        return ogi && ogi->id == pose.model && ogi->jointCount == pose.count;
    };
    if (model && matches(model->ogi)) return model->ogi;
    auto* node = static_cast<ObjectNodeBase*>(GetGameNode(&player->nodes, NodeObject));
    if (!node || !G_GameResourcesObjectPointer) return nullptr;
    auto* object = node->sourceNode ? SourceObject(node->sourceNode) : node->object;
    auto* table = G_GameResourcesObjectPointer->models;
    if (!object || !object->models.items || !table || !table->items) return nullptr;
    const U index = pose.model & ResourceIndexMask;
    if (index >= table->bits.capacity) return nullptr;
    for (U slot = 0; slot < object->models.count; ++slot)
    {
        const u16 id = object->models.items[slot];
        if (id == NoModelId || (id & ResourceIndexMask) != index) continue;
        auto* ogi = static_cast<GameOGI*>(table->items[index]);
        return matches(ogi) ? ogi : nullptr;
    }
    return nullptr;
}

// One randomly named mapping per host (native/coop/HostRoom.cs). The launcher
// owns TCP admission. The game never waits on the launcher.
constexpr size_t NickLength = 16;
struct RoomData
{
    LONG state; // 0 open, 1 paired, 2 closed
    unsigned char ip[4];
    char key[32];
    LONG received;
    unsigned char nickname[NickLength];
};
static_assert(sizeof(RoomData)==60 && offsetof(RoomData,nickname)==44);
RoomData* room=nullptr;
bool initialized=false;

// Both launchers use the Latin-1 subset of the port's Windows-1252 font.
// The game receives only the other player's nickname.
template<class T> void ReadNickname(const T* value, const char* fallback)
{
    std::string name;
    for (size_t i=0; value && i<NickLength && value[i]; ++i)
    {
        unsigned c = value[i];
        if (!((c>='A' && c<='Z') || (c>='a' && c<='z') || (c>='0' && c<='9') ||
              (c>=192 && c<=255 && c!=215 && c!=247) || c==' ' || c=='_' || c=='-' || c=='.'))
            break;
        name += static_cast<char>(c);
    }
    partnerTag.name = name.empty() ? fallback : name;
}

void ProjectPartner(const Matrix4x4& placed, const Pose& pose)
{
    partnerTag.visible = false;
    if (!g_RenderView || partnerTag.name.empty()) return;
    // Use the unskinned joints and the same interpolated placement as DrawOgi.
    // Measuring the uppermost joint also follows jumps, crouches and spins.
    const auto& m = placed.m;
    float top = m[3][1];
    for (U i=0; i<pose.h.count; ++i)
    {
        const auto& j = pose.joints[i].m[3];
        top = std::max(top, j[0]*m[0][1] + j[1]*m[1][1] + j[2]*m[2][1] + m[3][1]);
    }
    const auto& clip = g_RenderView->toClip.m;
    auto project = [&](int k) {
        return m[3][0]*clip[0][k] + (top+.20f)*clip[1][k] + m[3][2]*clip[2][k] + clip[3][k];
    };
    float w=project(3);
    if (!(w > .05f && w < 60.f) || std::abs(project(2)) > w) return;
    float x=project(0)/w, y=project(1)/w;
    if (!(std::abs(x)<=1.f && std::abs(y)<=1.f)) return;
    partnerTag.aspect = g_WidescreenTv ? NativeFixes::WideTvAspect() : 4.f/3.f;
    partnerTag.x=x;
    partnerTag.y=y;
    partnerTag.depth=w;
    partnerTag.visible=true;
}

U Area(const char* name)
{
    U hash = 2166136261u;
    while (*name)
    {
        unsigned char c = *name++;
        if (c >= 'A' && c <= 'Z') c += 'a'-'A';
        hash = (hash ^ (c == '/' ? '\\' : c)) * 16777619u;
    }
    return hash ? hash : 1;
}

bool Connect(const char* peer,const char* key,bool guest)
{
    // Keep local scripted tests independent of an open launcher room.
    const unsigned port = std::getenv("TWIN_SWEEP_LEVEL") && peer && !std::strcmp(peer,"127.0.0.1") ? 41365 : 52568;
    if (!link.Open(peer, key, guest ? port+1 : port, guest ? port : port+1))
    {
        Native::Log("coop: invalid settings or UDP port unavailable");
        Record("Falha ao abrir UDP");
        status = "COOP  |  Erro de IP ou porta";
        return false;
    }
    Native::Log("coop: waiting for peer");
    Record("UDP aberto, aguardando parceiro");
    return true;
}

void Start()
{
    initialized=true;
    if (std::getenv("CTCOOP_HOST_CHANNEL") || std::getenv("CTCOOP_PEER"))
        OpenReport(std::getenv("CTCOOP_GUEST") != nullptr);
    if (const char* channel=std::getenv("CTCOOP_HOST_CHANNEL"))
    {
        HANDLE mapping=OpenFileMappingA(FILE_MAP_READ|FILE_MAP_WRITE,FALSE,channel);
        if (mapping)
        {
            room=static_cast<RoomData*>(MapViewOfFile(mapping,FILE_MAP_READ|FILE_MAP_WRITE,0,0,sizeof(RoomData)));
            CloseHandle(mapping);
        }
        if (!room)
        {
            status="COOP  |  Sala indisponivel";
            Native::Log("coop: host launcher unavailable");
            Record("Launcher indisponivel");
            return;
        }
        status="COOP  |  Sala aberta";
        hostRole = true;
        Native::Log("coop: host started before pairing");
        Record("Sala aberta");
        return;
    }
    if (const char* peer=std::getenv("CTCOOP_PEER"))
    {
        ReadNickname(_wgetenv(L"CTCOOP_PARTNER"), std::getenv("CTCOOP_GUEST") ? "Jogador 1" : "Jogador 2");
        enabled=Connect(peer,std::getenv("CTCOOP_ROOM"),std::getenv("CTCOOP_GUEST")!=nullptr);
        hostRole = enabled && !std::getenv("CTCOOP_GUEST") && std::getenv("TWIN_SWEEP_LEVEL") &&
                   !std::strcmp(peer,"127.0.0.1");
    }
}

LONG ReadShared(LONG* value) { return InterlockedCompareExchange(value,0,0); }

void CheckHost()
{
    const LONG state=ReadShared(&room->state);
    if (state==0) return;
    if (state==1)
    {
        char peer[16], key[33]{};
        std::snprintf(peer,sizeof(peer),"%u.%u.%u.%u",room->ip[0],room->ip[1],room->ip[2],room->ip[3]);
        std::memcpy(key,room->key,32);
        ReadNickname(room->nickname, "Jogador 2");
        enabled=Connect(peer,key,false);
        SecureZeroMemory(key,sizeof(key));
        InterlockedExchange(&room->received,enabled?1:-1);
        Native::Log("coop: late join %s",enabled?"activated":"failed");
    }
    else
    {
        status=nullptr;
        Native::Log("coop: room closed, continuing solo");
        Record("Sala fechada, jogo solo");
    }
    UnmapViewOfFile(room);
    room=nullptr;
}
}

const char* Status() { return status.load(); }

namespace
{
struct RemoteCrate
{
    InstanceContext* instance;
    ChunkData* chunk;
    CrateKey key;
    uint64_t start;
    U fuse, ticks, savedFlags, scenerySteps;
    bool asleep, drawn;
};
RemoteCrate remoteCrates[64]{};

int PlayEffect(U id, ChunkData* chunk, const Vector4& position, float volume, float pitch)
{
    auto* table = G_GameResourcesObjectPointer ? G_GameResourcesObjectPointer->sounds : nullptr;
    auto* sound = table && table->items && id < table->bits.capacity ?
        static_cast<GameSound*>(table->items[id]) : nullptr;
    if (!sound || sound->soundId != id || !sound->flags.loaded) return -1;
    return PlaySoundAtPosition(.75f*volume,pitch,sound,EffectsGroup,chunk,&position,ListenerVoiceKind(),-1);
}

bool IdentifyCrate(InstanceContext* item, CrateKey& key)
{
    // Sleep releases dynamically spawned instances with an ID. Only level placements are reversible.
    if (!item || item->id != InstanceContext::NoId || !item->place || item->flags.released) return false;
    auto* node = static_cast<AgentNode*>(GetGameNode(&item->nodes,NodeCrate));
    auto* object = static_cast<ObjectNodeBase*>(GetGameNode(&item->nodes,NodeObject));
    if (!node || !node->agent || !node->agent->object || !object) return false;
    const char* name = node->agent->object->name.string;
    if (!name || !std::strstr(name,"CRATE") || std::strstr(name,"CHECKPOINT") ||
        std::strstr(name,"IRON") || std::strstr(name,"SWITCH")) return false;
    const auto& p = object->information.position;
    auto valid = [](float x) { return std::isfinite(x) && std::abs(x) < 4095.f; };
    if (!valid(p.x) || !valid(p.y) || !valid(p.z)) return false;
    auto encode = [](float x) { return int16_t(std::round(x*8)); };
    key = {encode(p.x),encode(p.y),encode(p.z),node->agent->objectId};
    return true;
}

void BoxLog(const char* action, CrateKey key, uint64_t elapsed=0)
{
    Record("Caixa | %s tipo=%u pos=%d/%d/%d tempo=%llu ms",action,unsigned(key.object),
           key.x,key.y,key.z,static_cast<unsigned long long>(elapsed));
    if (std::getenv("TWIN_SWEEP_LEVEL"))
        Native::Log("coop: crate %s %u %d/%d/%d %llu ms",action,unsigned(key.object),
                    key.x,key.y,key.z,static_cast<unsigned long long>(elapsed));
}

constexpr U HiddenFlags = ReferencedObjectFlags::CollisionActive | ReferencedObjectFlags::ShadowActive |
                          ReferencedObjectFlags::ReceivesTriggerSignals;

// Only use the locally loaded model/animation slots from the PAL crate scripts.
// The original script must not run on a remote break (drops, progress, network echo).
bool SetCrateVisual(InstanceContext* item, U slot, bool animate)
{
    auto* model = static_cast<ModelNode*>(GetGameNode(&item->nodes,NodeModel));
    auto* node = static_cast<AgentNode*>(GetGameNode(&item->nodes,NodeCrate));
    auto* obj = node && node->agent ? node->agent->object : nullptr;
    auto* resources = G_GameResourcesObjectPointer;
    if (!obj || !model || !resources || !obj->models.items || slot >= obj->models.count) return false;
    auto lookup = [](ResourceTable* table, u16 id) -> void* {
        U index = id & ResourceIndexMask;
        return id != 0xffff && table && table->items && index < table->bits.capacity ? table->items[index] : nullptr;
    };
    auto* ogi = static_cast<GameOGI*>(lookup(resources->models,obj->models.items[slot]));
    if (!ogi) return false;
    GameAnimation* anim = nullptr;
    if (animate)
    {
        if (!obj->animations.items || slot >= obj->animations.count) return false;
        anim = static_cast<GameAnimation*>(lookup(resources->animations,obj->animations.items[slot]));
        if (!anim) return false;
    }
    // SetOgi can destroy the previous animator between the update and draw passes.
    model->drawnAnimator = nullptr;
    model->drawnOgi = nullptr;
    model->SetOgi(ogi,obj->header.reactJoints,obj->header.exitPoints);
    if (!animate)
    {
        // Pressed and resting detonators share the same model. SetOgi alone
        // leaves the plunger at the end of its previous animation.
        if (node->agent->objectId == DetonatorCrate && model->animator)
            StopOgiAnimation(model->animator,0,OgiAnimator::RootJoint);
        return true;
    }
    if (!model->animator) return false;
    AnimationSettings settings;
    ConstructAnimationSettings(slot == WoodBurst ? .9f : 1.f,&settings,anim);
    PlayOgiAnimation(model->animator,&settings,OgiAnimator::RootJoint);
    DestroyAnimationSettings(&settings,DestroyOnly);
    return true;
}

void BlastEffects(InstanceContext* item, U type)
{
    const U first = type == TntCrate ? 71 : 74;
    Matrix4x4 frame = *ParticleFrame(item,NoParticleExitPoint);
    OrientParticleFrame(0,0,nullptr,&frame);
    unsigned started = 0;
    for (U system=first; system<first+3; ++system)
    {
        int emitter = StartEmitterKeepingTranslation(item,system,1,nullptr);
        if (emitter < 0) continue;
        SetEmitterFrame(emitter,&frame);
        ++started;
    }

    // Same character-only sphere and hit kind as the PAL script. Local collision,
    // masks and invincibility decide the outcome. Never relay a damage value.
    if (!controlled || !InstanceLive(controlled) || controlled->chunk != item->chunk) return;
    auto* target = static_cast<AgentNode*>(GetGameNode(&controlled->nodes,NodeCharacter));
    auto* source = static_cast<GameNode*>(GetGameNode(&item->nodes,NodeObject));
    if (!source || !target || !target->agent || !target->agent->part) return;
    auto* part = static_cast<CharacterPart*>(target->agent->part);
    U before = part->flags.hitPoints;
    CreateDamageCommand hit{};
    hit.flags.onlyCharacters = 1;
    hit.flags.joint = GameOGI::NoJoint;
    hit.shape.hull = CreateDamageCommand::Shape::NoHull;
    hit.shape.kind = CreateDamageCommand::ShapeSphereOnEvery;
    hit.hitKinds = HitExplosion;
    TaggedValue::MakeFloat(&hit.reach,2.f);
    TaggedValue::MakeInt(&hit.damage,100);
    hit.ExecuteOn(source);
    Record("Explosao | tipo=%u emissores=%u vida=%u/%u",type,started,before,unsigned(part->flags.hitPoints));
    if (std::getenv("TWIN_SWEEP_LEVEL"))
        Native::Log("coop: blast %u emitters=%u hp=%u/%u",type,started,before,unsigned(part->flags.hitPoints));
}

void HideCrate(CrateKey key, uint64_t now);

// Preserve the two PAL contact waves. If an adjacent Nitro was not already
// reported, give it a reversible remote burst, never a local pickup script.
void SceneryContact(InstanceContext* item, U step, uint64_t now)
{
    constexpr U MaxContacts = 64;
    void* results[MaxContacts]{};
    InstanceQuery query{};
    query.results = results;
    query.most = MaxContacts;
    query.distance = Infinite;
    query.unwantedFlags = ReferencedObjectFlags::Asleep;
    query.bits.allWanted = 1;
    SkipInQuery(&query,item);
    item->place->SyncPosition();
    Vector4 area = item->place->position;
    area.w = float(step);
    U count = ChunkInstancesInSphere(item->chunk,&area,(1u << NodeGenericObject) | (1u << NodeCrate),&query,1);
    ContactMessage message;
    ContactMessage::Construct(&message);
    message.damage = 1;
    message.hitKinds = HitExplosion;
    message.point.w = 50.f;
    U notified = 0;
    for (U i=0; i<count; ++i)
    {
        auto* other = static_cast<InstanceContext*>(results[i]);
        if (!InstanceLive(other) || other->chunk != item->chunk || other->flags.released) continue;
        if (other->nodes.mask & (1u << NodeCrate))
        {
            CrateKey target;
            if (other != item && controlled && controlled->chunk == item->chunk && together &&
                IdentifyCrate(other,target) && target.object == NitroCrate && other->flags.collisionActive)
                HideCrate(target,now);
            continue;
        }
        auto* node = static_cast<AgentNode*>(GetGameNode(&other->nodes,NodeGenericObject));
        if (!node || !node->agent) continue;
        auto* agent = node->agent;
        if (std::getenv("TWIN_SWEEP_LEVEL") && agent->object && agent->object->name.string)
            Native::Log("coop: scenery step=%u object=%s",step,agent->object->name.string);
        CallVirtual<void>(agent,agent->vtable,Agent::ContactSlot,&message,item,1u);
        ++notified;
    }
    Record("Cenario | etapa=%u objetos=%u",step,notified);
}

void Burst(RemoteCrate& slot, uint64_t now)
{
    auto* item = slot.instance;
    slot.start = now;
    slot.fuse = 0;
    slot.savedFlags = item->flags.value & HiddenFlags;
    item->flags.value &= ~HiddenFlags;
    item->place->SyncPosition();
    bool blast = slot.key.object == NitroCrate || slot.key.object == TntCrate;
    BoxLog("parceiro",slot.key);
    PlayEffect(blast ? 22 : 21,item->chunk,item->place->position,1.f,1.f);
    if (blast) BlastEffects(item,slot.key.object);
    if (!SetCrateVisual(item,blast ? Blast : WoodBurst,true))
    {
        slot.asleep = item->Sleep() != 0;
        BoxLog("sem-animacao",slot.key);
    }
}

void Countdown(RemoteCrate& slot, U phase, uint64_t now)
{
    slot.start = now;
    slot.fuse = phase;
    slot.ticks = 1;
    SetCrateVisual(slot.instance,phase,false);
    PlayEffect(14,slot.chunk,slot.instance->place->position,1.f,1.f);
    BoxLog(phase == FuseThree ? "TNT-3" : phase == FuseTwo ? "TNT-2" : "TNT-1",slot.key);
}

void ReleaseCrate(RemoteCrate& slot)
{
    auto* node = static_cast<AgentNode*>(GetGameNode(&slot.instance->nodes,NodeCrate));
    node->agent->eventFlags.eventsOff = 0;
    SetCrateVisual(slot.instance,0,false);
    if (!slot.fuse)
        slot.instance->flags.value = (slot.instance->flags.value & ~HiddenFlags) | slot.savedFlags;
    if (slot.asleep) slot.instance->Wake();
    slot = {};
}

void RestoreCrates(uint64_t now)
{
    for (auto& slot : remoteCrates)
    {
        auto* item = slot.instance;
        if (!item) continue;
        CrateKey key;
        if (!InstanceLive(item) || item->chunk != slot.chunk || !item->chunk ||
            item->chunk->flags.state >= ChunkReleasing || !IdentifyCrate(item,key) || key != slot.key ||
            bool(item->flags.asleep) != slot.asleep)
        {
            slot = {};
            continue;
        }
        auto* crate = static_cast<AgentNode*>(GetGameNode(&item->nodes,NodeCrate));
        // The level can reinitialize the same instance when restarting a checkpoint.
        if (!crate->agent->eventFlags.eventsOff)
        {
            slot = {};
            continue;
        }
        if (item->chunk->flags.state != ChunkShown) continue;
        uint64_t elapsed = now-slot.start;
        if (key.object == DetonatorCrate)
        {
            if (!slot.ticks && elapsed >= 180)
            {
                PlayEffect(149,slot.chunk,item->place->position,1.f,1.f);
                ++slot.ticks;
            }
            if (elapsed >= CrateRespawnMs)
            {
                BoxLog("voltou",key,elapsed);
                ReleaseCrate(slot);
            }
            continue;
        }
        if (slot.fuse)
        {
            if (!controlled || controlled->chunk != item->chunk || !together)
            {
                ReleaseCrate(slot);
                continue;
            }
            U beats = 1u << (slot.fuse-FuseThree);
            if (slot.ticks < beats && elapsed >= (1100*slot.ticks)/beats)
            {
                PlayEffect(14,slot.chunk,item->place->position,1.f,1.f);
                ++slot.ticks;
            }
            // Continue across lost countdown packets. A received break always takes precedence.
            if (elapsed >= 1250)
            {
                if (slot.fuse == FuseOne) Burst(slot,now);
                else Countdown(slot,slot.fuse+1,now);
            }
            continue;
        }
        if (!slot.asleep && (key.object == TntCrate || key.object == NitroCrate))
        {
            while (slot.scenerySteps < 2 && elapsed >= (slot.scenerySteps+1)*100)
                SceneryContact(item,++slot.scenerySteps,now);
        }
        if (!slot.asleep && elapsed >= 680)
        {
            slot.asleep = item->Sleep() != 0;
        }
        if (elapsed < CrateRespawnMs) continue;
        BoxLog("voltou",key,elapsed);
        ReleaseCrate(slot);
    }
}

void HideCrate(CrateKey key, uint64_t now)
{
    auto* chunk = controlled->chunk;
    if (!chunk || !chunk->instances || chunk->flags.state != ChunkShown) return;
    U phase = 0;
    if (key.object >= FuseCode && key.object <= FuseCode+2)
    {
        phase = FuseThree + (key.object-FuseCode);
        key.object = TntCrate;
    }
    if (crateStream.Local(key,now)) return;
    RemoteCrate* free = nullptr;
    for (auto& slot : remoteCrates)
    {
        if (!slot.instance) { free = &slot; continue; }
        if (slot.chunk != chunk || slot.key != key) continue;
        if (!slot.fuse) return;
        if (!phase) Burst(slot,now);
        else if (phase > slot.fuse) Countdown(slot,phase,now);
        return;
    }
    if (!free) return;
    InstanceContext* found = nullptr;
    for (auto* n=chunk->instances->nodes[NodeCrate]; n; n=n->next)
    {
        auto* item = n->owner;
        CrateKey candidate;
        if (!IdentifyCrate(item,candidate) || candidate != key || item->chunk != chunk ||
            item->flags.asleep || !item->flags.visible || !item->flags.collisionActive) continue;
        if (found) return;
        found = item;
    }
    if (!found) return;
    auto* node = static_cast<AgentNode*>(GetGameNode(&found->nodes,NodeCrate));
    if (node->agent->eventFlags.eventsOff) return;
    if (key.object == DetonatorCrate)
    {
        // The sender reports the actual linked blasts separately. Keep the
        // plunger solid, suppress its local script and reset it with the boxes.
        auto* model = static_cast<ModelNode*>(GetGameNode(&found->nodes,NodeModel));
        if (!model || !model->animator || !model->animator->root) return;
        auto* chain = model->animator->root->chain;
        if (chain && chain->main) return; // already pressed by the local player
        if (!SetCrateVisual(found,PressDetonator,true)) return;
        node->agent->eventFlags.eventsOff = 1;
        free->instance = found;
        free->chunk = chunk;
        free->key = key;
        free->start = now;
        free->savedFlags = found->flags.value & HiddenFlags;
        PlayEffect(147,chunk,found->place->position,1.f,1.f);
        BoxLog("detonador-parceiro",key);
        return;
    }
    if (key.object == TntCrate)
    {
        // A fuse already started by this player stays under the local script's control.
        auto* model = static_cast<ModelNode*>(GetGameNode(&found->nodes,NodeModel));
        auto& models = node->agent->object->models;
        if (!model || !model->ogi || !models.items || models.count <= FuseOne) return;
        for (U i=FuseThree; i<=FuseOne; ++i)
            if (model->ogi->id == models.items[i]) return;
    }
    // Suppress a second local script if both players touch the same armed crate.
    node->agent->eventFlags.eventsOff = 1;
    free->instance = found;
    free->chunk = chunk;
    free->key = key;
    if (phase) Countdown(*free,phase,now);
    else Burst(*free,now);
}
}

void CrateAnimation(InstanceContext* item, unsigned slot, unsigned anim)
{
    CrateKey key;
    if (!enabled || !together || !controlled || !InstanceLive(controlled) || !item || !item->chunk || item->chunk != controlled->chunk ||
        !IdentifyCrate(item,key)) return;
    if (key.object == DetonatorCrate && slot == PressDetonator && anim != NoAnimationId)
    {
        if (crateStream.Add(key,uint64_t(MotionTime()))) BoxLog("detonador-local",key);
    }
    else if (slot == Blast && (key.object == TntCrate || key.object == NitroCrate) && anim != NoAnimationId)
        CrateBroken(item);
    else if (slot == WoodBurst && anim == 9)
        CrateBroken(item);
    else if (key.object == TntCrate && slot >= FuseThree && slot <= FuseOne)
    {
        auto signal = key;
        signal.object = uint16_t(FuseCode+slot-FuseThree);
        if (crateStream.Add(signal,uint64_t(MotionTime()))) BoxLog("contagem-local",key);
    }
}

void CrateBroken(InstanceContext* instance)
{
    CrateKey key;
    if (!enabled || !together || !controlled || !instance || instance->flags.asleep ||
        !instance->chunk || !instance->chunk->name.string || Area(instance->chunk->name.string) != local.h.area ||
        !IdentifyCrate(instance,key)) return;
    if (key.object == DetonatorCrate) return;
    auto now = uint64_t(MotionTime());
    if (key.object == NitroCrate && !crateStream.LinkedBlast(key,now))
    {
        // Beach runs a scripted Nitro explosion well away from the player.
        // Only apply the player distance limit to independent detonations.
        if (!InstanceLive(controlled) || !controlled->place || controlled->chunk != instance->chunk) return;
        const auto& a = controlled->place->position;
        const auto& b = instance->place->position;
        float x=a.x-b.x, y=a.y-b.y, z=a.z-b.z;
        if (x*x+y*y+z*z > 8.f*8.f) return;
    }
    if (crateStream.Add(key,now)) BoxLog("local",key);
}

// Resolve the original PAL step slots on this PC. The peer never supplies
// an audio sample, emitter ID or mixer group.
static const CollisionSurface* StepMaterial(U index)
{
    if (index > StepSurfaceMask || index >= g_CollisionSurfaces.count) return nullptr;
    return &g_CollisionSurfaces.surfaces[index];
}

void PlayerStep(InstanceContext* instance, unsigned index, unsigned contact,
                float x, float z, float volume, float pitch, bool audible)
{
    if (!enabled || !together || !instance || instance != controlled) return;
    auto* surface = StepMaterial(index);
    if (!surface || (contact != ContactStep1 && contact != ContactStep2)) return;
    U serial = outgoing.Step(uint64_t(MotionTime()),index,contact == ContactStep2,audible,volume,pitch,x,z);
    if (!serial) return;
    if (audible) ++stats.sounds;
    if (checkSounds)
    {
        if (audible) Native::Log("coop: local sound %#x event=%u",GetSurfaceSoundId(surface,contact),serial);
        Native::Log("coop: local step type=%u event=%u x=%.3f z=%.3f",unsigned(surface->surfaceId),serial,x,z);
    }
}

static void SandStep(Vector4 position, U serial)
{
    constexpr s32 SandPuffSystem = 0xf5; // StepTrail's sand fallback
    s32 puff = -1;
    StartParticleEmitter(&puff,SandPuffSystem,&position.x,1,controlled->chunk);
    if (puff >= 0) ++stats.sand;
    if (checkSounds) Native::Log("coop: sand event=%u emitter=%d",serial,puff);

    const float* forward = playback.Latest().h.root.m[2];
    float length = std::hypot(forward[0],forward[2]);
    if (!(length > .001f)) return;
    DecalDescriptor print{};
    print.place = position;
    print.place.y += FootprintLift;
    print.normal = {0,1,0,1};
    print.direction = {forward[0]/length,0,forward[2]/length,1};
    print.variant = print.flags = print.key = 1;
    print.chunk = controlled->chunk;
    AddDecal(&g_DecalData,&print);
}

static void PartnerSound(SoundEvent event, float x, float y, float z)
{
    int voice = -1;
    if (controlled && g_PlayerInstance && g_PlayerInstance->object == controlled && InstanceLive(controlled))
    {
        Vector4 position{x,y,z,1.f};
        if (IsStep(event.id))
        {
            auto* surface = StepMaterial(event.id & StepSurfaceMask);
            if (!surface) return;
            ++stats.steps;
            if (checkSounds)
                Native::Log("coop: partner step type=%u event=%u x=%.3f z=%.3f",unsigned(surface->surfaceId),event.serial,x,z);
            if (surface->surfaceId == SurfaceSand && surface->stepParticles == NoSurfaceEffect)
                SandStep(position,event.serial);
            if (event.id & StepSilent) return;
            event.id = GetSurfaceSoundId(surface,(event.id & StepSecond) ? ContactStep2 : ContactStep1);
            if (event.id == NoSurfaceEffect) return;
        }
        voice = PlayEffect(event.id,controlled->chunk,position,event.volume/100.f,event.pitch/100.f);
    }
    if (voice >= 0) ++stats.played;
    else ++stats.skipped;
    if (checkSounds)
        Native::Log("coop: partner sound %#x event=%u voice=%d", unsigned(event.id), event.serial, voice);
}

// Only local F2 input can request a move. The remote pose provides a point
// in a named chunk, never a command, file path or level number.
static void AdminFrame(InstanceContext* player,const char* name,bool playing,uint64_t now)
{
    static_assert(AdminMenu::Count == NativeUi::LevelCount);
    static struct { U session,area; uint64_t deadline; } following{};
    bool owner = hostRole && (room || enabled);
    bool active = (owner || enabled) && playing && name && player && InstanceLive(player) && player->place &&
                  player->chunk && player->chunk->flags.state == ChunkShown;
    admin.host = owner;
    admin.allowed = active && !chat.editing;
    if (!admin.allowed) admin.Close();
    if (!owner || now > following.deadline) following = {};
    if (!active) return;
    if (admin.action==AdminMenu::Action::Skin)
    {
        int choice=admin.skinRow;
        if (choice && !Skins::Get(choice,true)) admin.Notify("Modelo indispon\xedvel.",now);
        else
        {
            admin.skin=choice;
            Record("F2 | skin=%d",choice);
            admin.Notify(std::string("Skin: ")+SkinNames[choice],now);
        }
    }
    if (admin.skin) Skins::Get(admin.skin,true);
    if (!owner) return;
    const Header& peer = link.rx.current.h;
    const auto* p = peer.root.m[3];
    bool ready = enabled && peer.session && peer.area && peer.count && now-link.rx.seen < 500 &&
                 std::abs(p[0]) < 4096 && std::abs(p[1]) < 4096 && std::abs(p[2]) < 4096;
    U here = Area(name);
    if (following.session && (following.session != peer.session || (ready && following.area != peer.area)))
        following = {};
    bool arrived = following.session && ready && here == following.area;
    if (!arrived && !admin.Open())
    {
        admin.available = ready;
        return;
    }
    auto action = admin.action;
    admin.action = AdminMenu::Action::None;
    if (action == AdminMenu::Action::Level)
    {
        following = {};
        if (!NativeUi::StartHostLevel(admin.level)) admin.Notify("Ocupado. Tente novamente.",now);
        else { Record("F2 | fase=%d",admin.level+1); admin.Close(); }
        return;
    }
    if ((action == AdminMenu::Action::Player || (admin.page == AdminMenu::Page::Confirm && !admin.row)) &&
        (!ready || admin.peerSession != peer.session || admin.peerArea != peer.area))
    {
        admin.Notify("Posi\xe7\xe3o mudou. Tente de novo.",now);
        return;
    }
    admin.available = ready;
    admin.peerName = partnerTag.name;
    admin.peerSession = peer.session;
    admin.peerArea = peer.area;
    admin.peerLevel = -1;
    if (!ready) return;
    const LoadWall* wall = nullptr;
    if (here != peer.area)
    {
        for (auto* edge = player->chunk->links; edge; edge=edge->next)
        {
            auto* dest = edge->linkedData;
            if (edge->loadWall && edge->flags.linkedRm2Loaded && dest && dest->name.string &&
                Area(dest->name.string) == peer.area)
            {
                wall = edge->loadWall;
                break;
            }
        }
        if (!wall)
            for (int level=0; level<AdminMenu::Count; ++level)
                if (Area(NativeUi::LevelChunk(level)) == peer.area) admin.peerLevel = level;
    }
    if (!arrived && action != AdminMenu::Action::Player) return;
    if (here != peer.area && !wall)
    {
        if (admin.peerLevel < 0 || admin.page != AdminMenu::Page::Confirm)
        {
            admin.Notify("Entre na fase do parceiro.",now);
            return;
        }
        if (!NativeUi::StartHostLevel(admin.peerLevel))
        {
            admin.Notify("Ocupado. Tente novamente.",now);
            return;
        }
        following = {peer.session,peer.area,now+90000};
        Record("F2 | seguir pela fase=%d",admin.peerLevel+1);
        admin.Close();
        return;
    }
    Vector4 to{p[0],p[1]+.15f,p[2],1.f};
    if (wall)
    {
        // Cross the loaded link in local space before using the guest's coordinates.
        to = {wall->plane.x*.5f,wall->plane.y*.5f,wall->plane.z*.5f,1.f};
        for (const auto& corner : wall->corners)
        {
            to.x += corner.x*.25f;
            to.y += corner.y*.25f;
            to.z += corner.z*.25f;
        }
        following = {peer.session,peer.area,now+5000};
    }
    else following = {};
    player->place->SyncPosition();
    if (player->place->MoveTo(&to)) QueueObject(player);
    Record("F2 | %s | destino=(%.1f,%.1f,%.1f)",wall ? "passagem" : "parceiro",to.x,to.y,to.z);
    if (std::getenv("TWIN_SWEEP_LEVEL"))
        Native::Log("coop: F2 %s %.2f %.2f %.2f",wall ? "portal" : "player",to.x,to.y,to.z);
    admin.Notify(wall ? "Atravessando..." : "Teleporte conclu\xed" "do",now);
}

void Frame(InstanceContext* player, const char* name, bool playing)
{
    if (!initialized) Start();
    if (!playing) partnerTag.visible = false;
    if (room) CheckHost();
    AdminFrame(player,name,playing,uint64_t(MotionTime()));
    static bool wasEditing;
    if (chat.editing != wasEditing)
    {
        wasEditing = chat.editing;
        Record("Chat | %s | %s",wasEditing ? "aberto" : "fechado",chat.connected ? "online" : "local");
    }
    if (!enabled)
    {
        // An open host room has a launcher mapping before it has a UDP peer.
        chat.Update(uint64_t(MotionTime()),0,false,playing && room != nullptr);
        return;
    }
    double ms = MotionTime();
    uint64_t now = static_cast<uint64_t>(ms);
    if (!stats.start) stats.start=ms;
    if (ms-stats.start >= 5000)
    {
        double hz=1000./(ms-stats.start);
        Record("Movimento | envio=%.1f/s poses aplicadas=%.1f/s desenhos=%.1f/s interpolados=%.1f/s atraso visual=%.1f ms",
               stats.sent*hz,stats.received*hz,stats.drawn*hz,stats.blended*hz,playback.Delay());
        Record("Audio | eventos locais=%u parceiro reproduzidos=%u ignorados=%u", stats.sounds,stats.played,stats.skipped);
        Record("Passos do parceiro | contatos=%u efeitos de areia=%u",stats.steps,stats.sand);
        stats={};
        stats.start=ms;
    }
    auto* previousPlayer = controlled;
    controlled = playing && player && name ? player : nullptr;
    U area = controlled ? Area(name) : 0;
    RestoreCrates(now);
    bool switched = local.h.area != area || controlled != previousPlayer;
    if (switched)
    {
        crateStream.Reset();
        outgoing.Clear();
        local.h.count = 0;
    }
    else if (local.h.count && now-lastPose > 100 && player && player->place)
        // The player can be off camera or blinking. The skeleton stays still
        // but its world position continues to come from the live player.
        SetRoot(local.h.root, player->place->matrix);
    if (!area)
        local.h.model = G_GameController && G_GameController->State() == GameController::StatePaused ? PausedModel : 0;
    local.h.area = area;
    local.h.fruit = collected;
    if (sender.Due(ms, area != 0))
    {
        static bool sendError;
        local.sounds = outgoing.Pack(now,&local.h.root);
        local.crates = crateStream.Pack(now);
        bool failed = !link.Send(local);
        if (failed != sendError) Record("%s", failed ? "Falha ao enviar UDP" : "Envio UDP recuperado");
        sendError = failed;
        if (!failed && local.h.count) ++stats.sent;
    }
    const Header before = link.rx.current.h;
    uint64_t interval = now - link.rx.seen;
    bool recent = interval < 1500;
    bool changed = link.Poll(now,&chat);
    const Header& peer = link.rx.current.h;
    bool connected = peer.session && now - link.rx.seen < 1500;
    chat.Update(now,peer.session,connected,playing);
    if (connected)
    {
        link.SendSkin(admin.skin,now);
        if (area && peer.count && link.PeerSkin()) Skins::Get(link.PeerSkin(),true);
    }
    if (auto* line = chat.Due()) link.SendChat(Chat::Message,line->id,line->text);
    bool same = connected && area && area == peer.area;
    // The visual buffer is independent of shared gameplay. A pause heartbeat
    // keeps the pose still. Loading, a new session and prolonged silence clear it.
    bool paused = connected && !peer.area && !peer.count && peer.model == PausedModel;
    const auto& display = playback.Latest();
    if (!area || display.h.session != peer.session || (!paused && display.h.area != peer.area) ||
        now-lastDisplay > PoseGraceMs)
    {
        if (display.h.count && now-lastDisplay > PoseGraceMs)
        {
            Record("Pose removida por falta de atualizacao por %llu ms", static_cast<unsigned long long>(now-lastDisplay));
            Native::Log("coop: pose expired after %llu ms", static_cast<unsigned long long>(now-lastDisplay));
        }
        playback.Clear();
        lastDraw = 0;
    }
    if (paused && changed && display.h.count)
    {
        playback.Freeze();
        lastDisplay = now;
    }
    if (area && changed && peer.count)
    {
        if (before.session == peer.session && interval > 500)
            Record("Dados retomados apos %llu ms", static_cast<unsigned long long>(interval));
        playback.Push(link.rx.current,ms);
        ++stats.received;
        lastDisplay = now;
    }
    if (!same || !together || !recent || before.session != peer.session)
        crateStream.Reset();
    if (same && changed && peer.count)
        crateStream.Receive(link.rx.current.crates,now,HideCrate);
    if (switched || !same || !together || !peer.count || interval > 500 || before.session != peer.session)
    {
        incoming.Reset();
        outgoing.Clear();
    }
    if (same && peer.count)
    {
        if (changed) incoming.Receive(link.rx.current, ms, playback.Delay());
        incoming.Tick(ms, PartnerSound);
    }
    // Exchange only the increases observed during continuous shared play. Never replay a
    // previous session's pickups on join, unpause or reconnect. Incoming fruit goes straight
    // to the HUD queue, bypassing the pickup script (so it cannot echo back).
    if (same && together && changed && recent && before.session == peer.session && before.area == area)
    {
        U delta = peer.fruit - before.fruit;
        if (delta && delta <= 100)
        {
            auto& queue = G_GameController->oleg.wumpaToAdd;
            queue = static_cast<u8>(std::min(255u, queue + delta));
            Native::Log("coop: received %u Wumpa", delta);
        }
    }
    if (same != together)
    {
        if (same) Native::Log("coop: playing together");
        else Native::Log("coop: left shared area (%s)", !connected ? "UDP timeout" :
                         !area ? "local inactive" : paused ? "peer paused" : !peer.area ? "peer inactive" : "different chunks");
    }
    together = same;
    TraceState(now, name, !area ? "Jogo local inativo" : !peer.session ? "Aguardando parceiro" :
               paused ? "Parceiro em pausa" : !connected ? "Sem dados UDP completos" :
               !peer.area ? "Parceiro inativo" : !same ?
               (lastDraw && now-lastDraw < 250 ? "Trecho vizinho desenhado" : "Trechos diferentes") :
               !peer.count ? "Parceiro sem pose" : now-link.rx.seen > 500 ? "Atraso na rede" :
               !lastDraw || now-lastDraw > 250 ? "Sem desenho recente" :
               now-lastPose > 250 ? "Sem captura local recente" : "Dupla online");
    status = paused ? "COOP  |  Parceiro em pausa" :
             playback.Latest().h.count && now-lastDisplay > 500 ? "COOP  |  Sincronizando" :
             !connected ? "COOP  |  Aguardando parceiro" :
             !same && area && lastDraw && now-lastDraw < 500 ? "COOP  |  Area vizinha" :
             !same ? "COOP  |  Conectado, em outra area ou pausa" :
             lastDraw && now-lastDraw < 500 ? "COOP  |  Dupla online" : "COOP  |  Mesma area";
}

void PlayerSound(InstanceContext* instance, unsigned id, unsigned group, float volume, float pitch, int last)
{
    if (!enabled || !together || !instance || instance != controlled || group != EffectsGroup || last != -1) return;
    U serial = outgoing.Add(uint64_t(MotionTime()), id, volume, pitch);
    if (!serial) return;
    ++stats.sounds;
    if (checkSounds) Native::Log("coop: local sound %#x event=%u",id,serial);
}

void Fruit(int amount)
{
    if (together && amount > 0 && amount <= 100) collected += amount;
}

void Capture(InstanceContext* instance, const GameOGI* ogi, const JointMatrices& joints)
{
    static const bool checking = std::getenv("TWIN_SWEEP_LEVEL") != nullptr;
    if (checking && enabled && instance && (instance->nodes.mask & (1u << NodeCrate)) &&
        ogi && joints.start && ogi->jointCount > 1)
    {
        for (auto& slot : remoteCrates)
            if (slot.instance == instance && !slot.fuse && !slot.drawn && !slot.asleep)
            {
                Native::Log("coop: drew burst %u model=%u joints=%u",unsigned(slot.key.object),ogi->id,ogi->jointCount);
                slot.drawn = true;
                break;
            }
    }
    if (!enabled || !controlled || instance != controlled || !g_PlayerInstance || g_PlayerInstance->object != instance ||
        !instance->chunk || !instance->chunk->name.string || Area(instance->chunk->name.string) != local.h.area ||
        !instance->place || !ogi->jointCount || !joints.start || joints.frame + 1 < g_RenderedFrames ||
        joints.end != joints.start + ogi->jointCount)
        return;
    static_assert(sizeof(Matrix4x4) == sizeof(Transform));
    const auto& world = instance->place->matrix;
    const U count = ogi->jointCount;
    uint64_t now = static_cast<uint64_t>(MotionTime());
    if (!lastPose) Native::Log("coop: local model %u, %u joints", ogi->id, count);
    lastPose = now;
    local.h.count = count;
    local.h.model = ogi->id;
    SetRoot(local.h.root, world);
    std::memcpy(local.joints, joints.start, count * sizeof(Matrix4x4));
    // Only the affine part is significant. Some animation paths leave the fourth column unused.
    auto affine = [](Transform& transform) {
        for (int i=0; i<4; ++i) transform.m[i][3] = i == 3 ? 1.f : 0.f;
    };
    for (U i=0; i<count; ++i) affine(local.joints[i]);
}

bool DrawLocalSkin(InstanceContext* instance,GameOGI* ogi,const Matrix4x4* world,const JointMatrices& pose,
                   const ChunkLights* lights,u32 mode)
{
    return admin.skin && (enabled || room) && instance && g_PlayerInstance &&
           g_PlayerInstance->object==instance && Skins::Draw(admin.skin,ogi,world,pose,lights,mode);
}

void DrawPartner()
{
    partnerTag.visible = false;
    if (!playback.Latest().h.count || !controlled || !g_PlayerInstance ||
        g_PlayerInstance->object != controlled || !InstanceLive(controlled))
        return;
    auto* chunk = VisibleChunk(controlled->chunk, playback.Latest().h.area);
    if (!chunk || !chunk->lights)
        return;
    double ms = MotionTime();
    uint64_t now = static_cast<uint64_t>(ms);
    if (now-lastDisplay > PoseGraceMs) return;
    const Pose& display = playback.At(ms,interpolated);
    auto* ogi = PartnerModel(controlled, display.h);
    if (!ogi)
    {
        static U missing = NoResourceId;
        if (missing != display.h.model)
        {
            Record("Modelo indisponivel | local=%u parceiro=%u juntas=%u",local.h.model,display.h.model,display.h.count);
            Native::Log("coop: unavailable partner model %u (%u joints), local %u", display.h.model, display.h.count, local.h.model);
        }
        missing = display.h.model;
        return;
    }

    Matrix4x4 root, placed;
    std::memcpy(&root, &display.h.root, sizeof root);
    Platform::Math::MultiplyByParent(&root, &chunk->drawMatrix, &placed);
    const U count = display.h.count;
    JointMatrices copy{};
    copy.frame = g_RenderedFrames;
    copy.start = static_cast<Matrix4x4*>(Platform::Graphics::AllocFrameMemory(count, sizeof(Matrix4x4)));
    if (!copy.start)
    {
        static uint64_t lastFailure;
        if (now-lastFailure > 1000) Record("Sem memoria para desenhar o parceiro");
        lastFailure = now;
        return;
    }
    copy.end = copy.start + count;
    std::memcpy(copy.start, display.joints, count * sizeof(Matrix4x4));
    ChunkData* previous = g_DrawnChunk;
    g_DrawnChunk = chunk;
    if (!g_DrawnInstanceCount)
        Platform::Graphics::UseHelperPrograms(Platform::Graphics::StandardPrograms, true);
    ChunkLights blue = *chunk->lights;
    blue.position = *RowOf(&root, 3);
    GatherStrongestLights(&blue, &chunk->drawMatrix, nullptr);
    blue.ambient.x *= 0.80f;
    blue.ambient.y += 0.24f;
    blue.ambient.z += 0.55f;
    for (auto& colour : blue.colours) colour.x *= 0.80f;
    // Facial weights belong to the local animator and may not fit this mesh.
    BlendShapeWeights neutral{};
    if (!Skins::Draw(link.PeerSkin(),ogi,&placed,copy,&blue,2,true))
        DrawOgi(ogi, &placed, &copy, &neutral, &blue, 2);
    ++stats.drawn;
    if (&display == &interpolated) ++stats.blended;
    ProjectPartner(placed, display);
    g_DrawnChunk = previous;
    static const bool test = std::getenv("TWIN_SWEEP_LEVEL") != nullptr;
    if (test && now-lastDisplay > 500)
        Native::Log("coop: drew buffered pose age=%llu", static_cast<unsigned long long>(now-lastDisplay));
    if (test && chunk != controlled->chunk)
        Native::Log("coop: drew neighbour in %s", chunk->name.string);
    if (test && local.h.count && local.h.model != display.h.model)
        Native::Log("coop: drew different models local=%u partner=%u", local.h.model, display.h.model);
    if (!lastDraw)
        Native::Log("coop: drew partner at (%.2f, %.2f, %.2f)",root.m[3][0],root.m[3][1],root.m[3][2]);
    lastDraw = now;
}
}
#endif
