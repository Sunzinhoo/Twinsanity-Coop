#ifdef _WIN32
#include "coop_link.h"
#include "coop.h"
#include "../../../native/coop/FieldLanding.h"
#include "../../../native/coop/PartnerTag.h"
#include "../../../native/coop/SessionSounds.h"
#include "../../../native/coop/BossRingView.h"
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
#include "game/behaviours.h"
#include "cutsceneskiptable.h"
#include "game/agentparts.h"
#include "game/agents.h"
#include "game/commands.h"
#include "game/decals.h"
#include "game/events.h"
#include "game/memory.h"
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
#include "game/characters.h"
#include "game/vehicles.h"
#include "game/reference.h"
#include "game/resources.h"
#include "game/renderer.h"
#include "game/sound.h"
#include "game/view.h"
#include "platform/graphics.h"
#include "platform/math.h"
#include "../../../native/coop/SkinModel.h"
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <ctime>

namespace Coop
{
namespace
{
Link link;
Transform syncCamera{};
Pose local, interpolated;
PosePlayback playback, companionPlayback;
Pose localCompanion, companionScratch;
InstanceContext* capturedCompanion=nullptr;
s32 companionId=InstanceContext::NoId;
constexpr uint64_t CompanionGrace=650;
SendClock sender;
EffectHistory outgoing;
EffectQueue incoming;
CrateStream crateStream;
const bool checkSounds = std::getenv("TWIN_SOUND_CHECK") != nullptr;
std::atomic<const char*> status{nullptr};
bool enabled, together, hostRole;
U bossIntroArea;
bool introPending;
int introDuration;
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
    Record("Coop 32 | %s | %s | %04d-%02d-%02d", guest ? "Parceiro" : "Host",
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
           "ms desde dados=%lld pose=%lld desenho=%lld captura=%lld | sync=%lld hud=%lld posicao=%lld | seq=%u | "
           "local=(%.1f,%.1f,%.1f) parceiro=(%.1f,%.1f,%.1f)",
           reason, name ? name : "-", G_GameController ? G_GameController->State() : 0,
           local.h.area,peer.area,local.h.model,peer.model,local.h.count,peer.count,
           age(link.rx.seen),age(lastDisplay),age(lastDraw),age(lastPose),
           age(link.sync.seen),age(link.hud.seen),age(link.rx.positionAt),peer.sequence,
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
template<class T> std::string ReadNickname(const T* value, const char* fallback)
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
    return name.empty() ? fallback : name;
}

// The v20 launcher saves the local nickname as UTF-8 beside the exe.
std::string LocalNickname(bool guest)
{
    const char* fallback=guest ? "Jogador 2" : "Jogador 1";
    wchar_t path[32768],wide[NickLength+1]{};
    DWORD n=GetModuleFileNameW(nullptr,path,32768);
    if (!n || n>=32600) return fallback;
    auto* slash=std::wcsrchr(path,L'\\');
    if (!slash) return fallback;
    std::wcscpy(slash+1,L"User\\nickname.txt");
    auto* file=_wfopen(path,L"rb");
    if (!file) return fallback;
    char bytes[NickLength*2+4]{};
    size_t size=std::fread(bytes,1,sizeof bytes-1,file);
    std::fclose(file);
    size_t skip=size>=3 && !std::memcmp(bytes,"\xef\xbb\xbf",3) ? 3 : 0;
    if (!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,bytes+skip,-1,wide,NickLength+1)) return fallback;
    return ReadNickname(wide,fallback);
}

// The HUD pass has no scene depth buffer. Soften the glow behind the
// two characters using their projected foot and head positions.
void RingOcclusion(unsigned slot,float x,float y,float z)
{
    const auto& m=g_RenderView->toClip.m;
    auto clip=[&](int k,float h) { return x*m[0][k]+(y+h)*m[1][k]+z*m[2][k]+m[3][k]; };
    float w=clip(3,0), top=clip(3,1.55f);
    if (!(w>.1f && top>.1f)) return;
    auto& mask=ringView.actor[slot];
    float bottom=clip(1,0)/w,head=clip(1,1.55f)/top;
    mask[0]=clip(0,.78f)/clip(3,.78f);
    mask[1]=(bottom+head)*.5f;
    mask[2]=std::abs(head-bottom)*.30f;
    mask[3]=std::abs(head-bottom)*.60f;
}

void ProjectTag(PartnerTag& tag, const Matrix4x4& placed, const Pose& pose)
{
    tag.visible = false;
    if (!g_RenderView) return;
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
    tag.aspect = g_WidescreenTv ? NativeFixes::WideTvAspect() : 4.f/3.f;
    tag.x=x;
    tag.y=y;
    tag.depth=w;
    tag.visible=true;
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
    link.sync.host=!std::getenv("CTCOOP_GUEST");
    const char* syncSetting=std::getenv("CTCOOP_SYNC");
    link.sync.offer=link.sync.host && syncSetting && !std::strcmp(syncSetting,"1");
    if (std::getenv("CTCOOP_HOST_CHANNEL") || std::getenv("CTCOOP_PEER"))
    {
        sessionHud.guest=std::getenv("CTCOOP_GUEST")!=nullptr;
        sessionHud.mine.name=LocalNickname(sessionHud.guest);
        sessionHud.mine.data.joined=U(std::time(nullptr));
        OpenReport(sessionHud.guest);
    }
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
        partnerTag.name=ReadNickname(_wgetenv(L"CTCOOP_PARTNER"), std::getenv("CTCOOP_GUEST") ? "Jogador 1" : "Jogador 2");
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
        partnerTag.name=ReadNickname(room->nickname, "Jogador 2");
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
    bool asleep, drawn, spinning;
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

bool PlacementKey(ObjectNodeBase* object, uint16_t kind, CrateKey& key)
{
    const auto& p = object->information.position;
    auto valid = [](float x) { return std::isfinite(x) && std::abs(x) < 4095.f; };
    if (!valid(p.x) || !valid(p.y) || !valid(p.z)) return false;
    auto encode = [](float x) { return int16_t(std::round(x*8)); };
    key = {encode(p.x),encode(p.y),encode(p.z),kind};
    return true;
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
    return PlacementKey(object,node->agent->objectId,key);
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
    // COM_DETONATOR_CRATE_SPUN runs slot 8 at double speed before slot 9.
    bool spin=node->agent->objectId==DetonatorCrate && slot==SpinDetonator;
    ConstructAnimationSettings(spin ? 2.f : slot == WoodBurst ? .9f : 1.f,&settings,anim);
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
            if (!slot.spinning && !slot.ticks && elapsed >= 180)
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

// The creature scripts own the trail, movement between holes, and death pose.
// Match the original placement, not the current (moving) position.
constexpr u16 WormObject = 41, PlantObject = 306;
constexpr u16 SlamWorm = 3812, KillPlant = 1202;
bool CreatureKey(Agent* a, U code, CrateKey& key)
{
    if (!a || !a->instance || !a->object || !a->object->behaviours.items ||
        a->instance->flags.released || a->instance->flags.asleep || a->eventFlags.eventsOff) return false;
    bool worm = code == WormCode;
    U event = worm ? OnBodyslamAttacked : OnSpinAttacked;
    if (a->objectId != (worm ? WormObject : PlantObject) || event >= a->object->header.behaviourSlots ||
        a->object->behaviours.items[event] != (worm ? SlamWorm : KillPlant)) return false;
    auto* object = static_cast<ObjectNodeBase*>(GetGameNode(&a->instance->nodes,NodeObject));
    if (!object) return false;
    // A second hit can be queued after the first death animation has started.
    auto* r=object->runners[0];
    if (!worm && r && r->levels[0] && r->levels[0]->graph && r->levels[0]->graph->bits.id==1203) return false;
    return PlacementKey(object,code,key);
}

void ReplayCreature(ChunkData* chunk, CrateKey key)
{
    Agent* match = nullptr;
    for (auto* n=chunk->instances->nodes[NodeCreature]; n; n=n->next)
    {
        auto* a=static_cast<AgentNode*>(n)->agent;
        CrateKey candidate;
        if (!CreatureKey(a,key.object,candidate) || candidate!=key || a->instance->chunk!=chunk) continue;
        if (match) return;
        match=a;
    }
    if (!match) return;
    // Queue the local starter directly so RunAgentEvent cannot echo it.
    const u16 starter = key.object==WormCode ? SlamWorm : KillPlant;
    StartAgentBehaviour(match,&starter,controlled,0,0);
    BoxLog(key.object==WormCode ? "lagarta-parceiro" : "planta-parceiro",key);
}

// A peer hit is consumed once by the crystal's own script. The platform
// handles particles, correct/wrong order and rockfall locally. A spin can
// interrupt the note, so reproduce only the notes actually played by the sender.
struct CrystalInput
{
    CrateKey key{};
    uint64_t expires=0;
    bool consumed=false;
    float pitch=0;
};
CrystalInput crystalInputs[8]{};
U RootGraph(const BehaviourRunner* r);

// This switch stays metallic. Let its own script trigger every loaded Nitro,
// including chains longer than the ten entries available in a pose.
uint64_t nitroWaveUntil=0;
bool SwitchKey(Agent* a, CrateKey& key)
{
    if (!a || a->objectId!=NitroSwitch || !a->instance || a->instance->flags.released ||
        a->instance->flags.asleep || !a->object || !a->object->behaviours.items ||
        a->object->header.behaviourSlots<=OnSpinAttacked || a->eventFlags.eventsOff ||
        a->object->behaviours.items[OnSpinAttacked]!=70) return false;
    auto* node=static_cast<ObjectNodeBase*>(GetGameNode(&a->instance->nodes,NodeObject));
    return node && PlacementKey(node,NitroSwitchCode,key);
}

void ReplaySwitch(ChunkData* chunk,CrateKey key)
{
    Agent* match=nullptr;
    for (auto* n=chunk->instances->nodes[NodeCrate]; n; n=n->next)
    {
        auto* a=static_cast<AgentNode*>(n)->agent;
        CrateKey candidate;
        if (!SwitchKey(a,candidate) || candidate!=key || a->instance->chunk!=chunk) continue;
        if (match) return;
        match=a;
    }
    if (!match) return;
    const u16 trigger=70;
    StartAgentBehaviour(match,&trigger,controlled,0,0);
    BoxLog("interruptor-parceiro",key);
}

void HideCrate(CrateKey key, uint64_t now)
{
    auto* chunk = controlled->chunk;
    if (!chunk || !chunk->instances || chunk->flags.state != ChunkShown) return;
    if (key.object==NitroSwitchCode)
    {
        ReplaySwitch(chunk,key);
        return;
    }
    if (key.object>=NoteCode && key.object<NoteCode+3)
    {
        float pitch=.9f+.1f*(key.object-NoteCode);
        key.object=CrystalCode;
        // A second hit can arrive before an older animation finishes.
        CrystalInput* latest=nullptr;
        for (auto& input:crystalInputs)
            if (input.expires>now && input.key==key &&
                (!latest || input.expires>=latest->expires)) latest=&input;
        if (latest) latest->pitch=pitch;
        return;
    }
    if (key.object==CrystalCode)
    {
        for (auto& input:crystalInputs)
            if (input.expires<=now)
            {
                input={key,now+CrateResendMs};
                break;
            }
        return;
    }
    if (key.object==WormCode || key.object==PlantCode)
    {
        ReplayCreature(chunk,key);
        return;
    }
    bool spin = key.object==SpinCode;
    if (spin) key.object=DetonatorCrate;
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
        if (slot.spinning && !spin && key.object==DetonatorCrate)
        {
            CrateKey current;
            if (!InstanceLive(slot.instance) || slot.instance->chunk!=chunk ||
                !IdentifyCrate(slot.instance,current) || current!=key ||
                !SetCrateVisual(slot.instance,PressDetonator,true)) return;
            slot.spinning=false;
            slot.start=now;
            PlayEffect(147,chunk,slot.instance->place->position,1.f,1.f);
            BoxLog("detonador-parceiro",key);
            return;
        }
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
        if (!SetCrateVisual(found,spin ? SpinDetonator : PressDetonator,true)) return;
        free->spinning=spin;
        node->agent->eventFlags.eventsOff = 1;
        free->instance = found;
        free->chunk = chunk;
        free->key = key;
        free->start = now;
        free->savedFlags = found->flags.value & HiddenFlags;
        PlayEffect(147,chunk,found->place->position,1.f,1.f);
        BoxLog(spin ? "giro-parceiro" : "detonador-parceiro",key);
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

bool CrystalHit(InstanceContext* item, bool localHit)
{
    if (!enabled || !together || !item || !controlled || !InstanceLive(controlled) ||
        item->chunk!=controlled->chunk || !(item->nodes.mask & (1u<<NodeGenericObject))) return localHit;
    auto* node=static_cast<ObjectNodeBase*>(GetGameNode(&item->nodes,NodeObject));
    CrateKey key;
    if (!node || !PlacementKey(node,CrystalCode,key)) return localHit;
    auto now=uint64_t(MotionTime());
    for (auto& input:crystalInputs)
    {
        if (input.expires<=now || input.key!=key) continue;
        if (input.pitch && item->place)
        {
            // The listener may still be moving into the cave. Use the same bank
            // and pitch without distance attenuation if spatial playback fails.
            auto kind=ListenerVoiceKind();
            if (PlaySoundByIdAt(1.f,input.pitch,CrystalSound,EffectsGroup,item->chunk,
                                &item->place->position,kind,-1) ||
                PlaySoundById(.75f,input.pitch,CrystalSound,EffectsGroup,kind,-1))
                input.pitch=0;
        }
        if (!input.consumed)
        {
            input.consumed=true;
            // A crystal can become active several frames after the packet.
            // Cover the native cue from the actual hit, not packet arrival.
            input.expires=now+CrateResendMs;
            BoxLog("cristal-parceiro",key);
            return true;
        }
    }
    if (localHit && crateStream.Add(key,now)) BoxLog("cristal-local",key);
    return localHit;
}

bool RemoteCrystalNote(InstanceContext* item, float pitch)
{
    if (!enabled || !together || !item || !controlled || !InstanceLive(controlled) ||
        item->chunk!=controlled->chunk || !(item->nodes.mask & (1u<<NodeGenericObject))) return false;
    auto* node=static_cast<ObjectNodeBase*>(GetGameNode(&item->nodes,NodeObject));
    CrateKey key;
    if (!node || !node->runners[0] || RootGraph(node->runners[0])!=1711 ||
        !PlacementKey(node,CrystalCode,key)) return false;
    auto now=uint64_t(MotionTime());
    for (const auto& input:crystalInputs)
        if (input.consumed && input.expires>now && input.key==key) return true;
    if (crateStream.Local(key,now))
    {
        key.object=uint16_t(NoteCode+(pitch<.95f ? 0 : pitch>1.05f ? 2 : 1));
        crateStream.Add(key,now);
    }
    return false;
}

void NitroSwitchEvent(Agent* a)
{
    if (!enabled || !together || !controlled || !InstanceLive(controlled) || !a ||
        !a->instance || a->instance->chunk!=controlled->chunk) return;
    CrateKey key;
    auto now=uint64_t(MotionTime());
    // The wave can hit a second switch in the same chunk on both PCs.
    if (now>=nitroWaveUntil && SwitchKey(a,key) && crateStream.Add(key,now))
        BoxLog("interruptor-local",key);
}

void CreatureEvent(Agent* a, unsigned starter)
{
    if (!enabled || !together || !controlled || !a || !a->instance ||
        !InstanceLive(controlled) || a->instance->chunk!=controlled->chunk) return;
    CrateKey key;
    U code=starter==SlamWorm ? WormCode : PlantCode;
    if (CreatureKey(a,code,key) && crateStream.Add(key,uint64_t(MotionTime())))
        BoxLog(code==WormCode ? "lagarta-local" : "planta-local",key);
}

void CrateAnimation(InstanceContext* item, unsigned slot, unsigned anim)
{
    CrateKey key;
    if (!enabled || !together || !controlled || !InstanceLive(controlled) || !item || !item->chunk ||
        item->chunk != controlled->chunk) return;
    if (slot==2 || slot==6)
    {
        auto* n=static_cast<AgentNode*>(GetGameNode(&item->nodes,NodeCrate));
        if (n && n->agent && n->agent->objectId==NitroSwitch)
        {
            // Slot 6 is immediately followed by TriggerAllNitroCrates.
            if (slot==6) nitroWaveUntil=uint64_t(MotionTime())+CrateResendMs;
            if (std::getenv("TWIN_SWEEP_LEVEL")) Native::Log("coop: nitro switch slot=%u",slot);
            return;
        }
    }
    if (!IdentifyCrate(item,key)) return;
    if (key.object == DetonatorCrate && slot == SpinDetonator && anim != NoAnimationId)
    {
        auto signal=key;
        signal.object=SpinCode;
        if (crateStream.Add(signal,uint64_t(MotionTime()))) BoxLog("giro-local",key);
    }
    else if (key.object == DetonatorCrate && slot == PressDetonator && anim != NoAnimationId)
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
    if (key.object == NitroCrate && now<nitroWaveUntil) return;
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
// The movement and eye share the same basis. Never feed the collision-corrected
// chase camera back into first-person input.
struct FlightBasis
{
    float sy=std::sin(admin.yaw), cy=std::cos(admin.yaw);
    float sp=std::sin(admin.pitch), cp=std::cos(admin.pitch);
    Vector4 right{cy,0,-sy,0};
    Vector4 up{-sy*sp,cp,-cy*sp,0};
    Vector4 forward{sy*cp,sp,cy*cp,0};
};

static bool FirstPerson(InstanceContext* player)
{
    return admin.flying && admin.host && hostRole && (room || enabled) &&
           player && player->place && g_PlayerInstance && g_PlayerInstance->object==player &&
           G_GameController && G_GameController->State()==GameController::StatePlaying;
}

bool FlightCamera(RenderView* view, ChunkData* chunk, ObjectPlace* eye)
{
    if (G_GameController && view==&G_GameController->view && link.sync.Active(uint64_t(MotionTime())))
    {
        auto& sync=link.sync;
        auto* ref=view->cameraObject;
        auto* camera=ref ? static_cast<InstanceContext*>(ref->object) : nullptr;
        if (!sync.field.Ghost() && !link.rescue.Ghost() && camera && camera->place && chunk &&
            chunk->name.string && Area(chunk->name.string)==sync.area)
            SetRoot(syncCamera,camera->place->matrix);
        else syncCamera={};
        if ((sync.field.Ghost() || link.rescue.Ghost()) && chunk && chunk->name.string &&
            sync.area && sync.area==sync.remote.area && sync.area==Area(chunk->name.string) &&
            uint64_t(MotionTime())-sync.seen<500 && sync.remote.eye.Valid(true))
        {
            Matrix4x4 world{};
            std::memcpy(&world,&sync.remote.eye,sizeof world);
            auto right=Skins::Row(world,0),up=Skins::Row(world,1),forward=Skins::Row(world,2);
            float det=right.Cross(up).Dot(forward);
            if (std::abs(det-1.f)<.05f && right.Dot(right)<1.1f && up.Dot(up)<1.1f && forward.Dot(forward)<1.1f)
            {
                SetPlaceMatrix(eye,&world);
                eye->SyncPosition();
                InvertMatrix(&world,4,&view->toCamera);
                view->forward=*RowOf(&world,2);
                if (std::getenv("TWIN_SWEEP_LEVEL") && g_RenderedFrames%30==0)
                    Native::Log("coop: spectating camera %.2f %.2f %.2f",world.m[3][0],world.m[3][1],world.m[3][2]);
                return true;
            }
        }
    }
    if (!admin.flying || !G_GameController || view!=&G_GameController->view || !g_PlayerInstance) return false;
    auto* player=static_cast<InstanceContext*>(g_PlayerInstance->object);
    if (!FirstPerson(player) || player->chunk!=chunk) return false;
    player->place->SyncPosition();
    Vector4 origin=player->place->position;
    origin.y+=1.35f;
    origin.w=1.f;
    FlightBasis basis;
    Matrix4x4 world{};
    *RowOf(&world,0)=basis.right;
    *RowOf(&world,1)=basis.up;
    *RowOf(&world,2)=basis.forward;
    *RowOf(&world,3)=origin;
    SetPlaceMatrix(eye,&world);
    eye->SyncPosition();
    InvertMatrix(&world,4,&view->toCamera);
    view->forward=basis.forward;
    return true;
}

bool Fly(InstanceContext* player, float seconds)
{
    if (!FirstPerson(player)) return false;
    auto* place=player->place;
    place->SyncPosition();
    if (admin.Open() || chat.editing || !admin.allowed) return true;
    float dt=std::clamp(seconds,0.f,.1f);
    admin.Aim(admin.turn*dt*2.8f,admin.tilt*dt*2.2f);
    FlightBasis basis;
    float dx=basis.right.x*admin.right+basis.forward.x*admin.forward;
    float dy=admin.rise+basis.forward.y*admin.forward;
    float dz=basis.right.z*admin.right+basis.forward.z*admin.forward;
    constexpr float speed=24.f;
    float step=speed*dt/std::max(1.f,std::sqrt(dx*dx+dy*dy+dz*dz));
    Vector4 to=place->position;
    to.x+=dx*step;
    to.y+=dy*step;
    to.z+=dz*step;
    if (place->MoveTo(&to)) QueueObject(player);
    return true;
}

static void AdminFrame(InstanceContext* player,const char* name,bool playing,uint64_t now)
{
    static_assert(AdminMenu::Count == NativeUi::LevelCount);
    static struct { U session,area; uint64_t deadline; } following{};
    bool owner = hostRole && (room || enabled);
    bool active = (owner || enabled) && playing && name && player && InstanceLive(player) && player->place &&
                  player->chunk && player->chunk->flags.state == ChunkShown;
    admin.host = owner;
    bool paused = G_GameController && G_GameController->State()==GameController::StatePaused;
    bool onFoot = active && g_PlayerCharacter && g_PlayerCharacter->instance == player &&
                  !g_PlayerCharacter->vehicle && !g_PlayerCharacter->state.dead && !g_PlayerCharacter->state.boxOnly;
    if (!owner || (!onFoot && !paused)) admin.SetFlight(false);
    if (paused) admin.right=admin.forward=admin.rise=admin.turn=admin.tilt=0;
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
    if (admin.action==AdminMenu::Action::Flight)
    {
        following={};
        if (!onFoot) { admin.Notify("Noclip indisponivel agora.",now); return; }
        admin.SetFlight(!admin.flying);
        if (admin.flying && g_RenderView)
            admin.yaw=std::atan2(g_RenderView->forward.x,g_RenderView->forward.z);
        Record("F2 | noclip=%d",admin.flying);
        admin.Notify(admin.flying ? "Noclip: Espa\xe7o sobe, Ctrl desce" : "Noclip desligado",now);
        return;
    }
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
        else { admin.SetFlight(false); Record("F2 | fase=%d",admin.level+1); admin.Close(); }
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
    admin.SetFlight(false);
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

// Only the player's linked character or the other rider is a companion.
// An unrelated level actor can use exactly the same Cortex mesh.
static InstanceContext* PairedActor()
{
    auto* pc=g_PlayerCharacter;
    if (!controlled || !pc || pc->instance!=controlled) return nullptr;
    if (auto* pair=pc->link)
    {
        auto* other=pair->bits.leader ? pair->second : pair->leader;
        if (other && other->object) return static_cast<InstanceContext*>(other->object);
    }
    auto* ride=pc->vehicle;
    if (!ride || !ride->other) return nullptr;
    U kind=ride->Kind();
    if (kind==Vehicle::KindRollerbrawl || kind==Vehicle::KindHumiliskate || kind==Vehicle::KindPassenger)
        return ride->other->instance;
    return nullptr;
}

static bool CompanionActor(InstanceContext* actor)
{
    if (actor==PairedActor()) return true;
    // Unlink precedes a throw. Keep that actor until the move finishes.
    if (actor!=capturedCompanion || actor->id!=companionId) return false;
    auto* node=static_cast<ObjectNode*>(GetGameNode(&actor->nodes,NodeObject));
    if (!node || !node->agent || !node->agent->part) return false;
    U attack=static_cast<BasicAgentPart*>(node->agent->part)->bits.attackKind;
    return attack==AttackThrownFromSpin || attack==AttackThrownFromJump;
}

static GameOGI* CortexModel(bool load)
{
    auto* table=G_GameResourcesObjectPointer ? G_GameResourcesObjectPointer->models : nullptr;
    if (table && table->items && table->bits.capacity>84)
    {
        auto* model=static_cast<GameOGI*>(table->items[84]);
        if (model && model->id==84 && model->jointCount==50) return model;
    }
    return Skins::Get(2,load);
}

static void UpdateCompanion(const Header& peer,bool paused,double ms,uint64_t now)
{
    auto& rx=link.companion;
    const auto& h=rx.current.h;
    const auto& shown=companionPlayback.Latest().h;
    if (paused && playback.Latest().h.count && shown.session==peer.session)
    {
        companionPlayback.Freeze();
        return;
    }
    if (!playback.Latest().h.count || !peer.count || !h.count || h.session!=peer.session ||
        h.area!=peer.area || now-rx.seen>CompanionGrace)
    {
        companionPlayback.Clear();
        return;
    }
    // A reordered companion can arrive one frame ahead of the complete player.
    if (Newer(h.sequence,peer.sequence))
    {
        if (shown.count && (shown.session!=peer.session || shown.area!=peer.area)) companionPlayback.Clear();
        return;
    }
    if (!shown.count || shown.sequence!=h.sequence || shown.session!=h.session)
    {
        if (!shown.count) CortexModel(true);
        companionPlayback.Push(rx.current,ms);
    }
}

// The approach starts the director at the rim. Use the flat middle of
// the PAL party arena, not the exact frame each player crossed its ramp.
static constexpr BossCircle::Point PartyCenter{-2.6f,-16.5f,-2.5f};

// Only the intro subgraphs, never the idle behaviour that loads with the
// chunk. Hold at the first command, before camera and control changes.
static bool HoldMecha(const BehaviourRunner*,U);

bool HoldBossDirector(const BehaviourRunner* director,const BehaviourLevel* level)
{
    if (!enabled || !G_GameController || !director->levels[0] || !director->levels[0]->graph) return false;
    U root=director->levels[0]->graph->bits.id;
    U child=level->graph->bits.id;
    switch (root)
    {
    case 3751: return HoldMecha(director,child);
    case 3503: if (child!=4807) return false; break;
    case 6669: case 5451: case 6185: case 6233: if (child!=3487) return false; break;
    case 4015: if (child!=4017) return false; break;
    case 4509: if (child!=4561) return false; break;
    case 5229: if (child!=5227) return false; break;
    case 5721: if (child!=6515 && child!=3487) return false; break;
    default: return false;
    }
    auto& circle=link.circle;
    // The first director tick after unpausing precedes Frame's player
    // capture. Only the ring handshake can release an armed director.
    if (circle.Active())
        for (const auto& site:g_CutsceneSites)
            if (site.site==root && circle.local.arena==Area(site.chunk)) return true;
    if (G_GameController->State()!=GameController::StatePlaying || !circle.peer ||
        circle.peer!=link.rx.current.h.session || !controlled || !controlled->place ||
        !controlled->chunk || !controlled->chunk->name.string) return false;
    U here=Area(controlled->chunk->name.string);
    if (circle.local.arena==here) return circle.Active();
    for (const auto& site:g_CutsceneSites)
    {
        if (site.site!=root || here!=Area(site.chunk)) continue;
        auto p=controlled->place->position;
        BossCircle::Point anchor{p.x,p.y,p.z};
        if (root==3503 || (root==6669 && BossCircle::Distance(anchor,PartyCenter)<100))
            anchor=PartyCenter;
        circle.Arm(here,anchor,uint64_t(MotionTime()));
        auto center=circle.local.center;
        Record("Boss | circulo %u | centro=(%.2f,%.2f,%.2f)",root,center.x,center.y,center.z);
        Native::Log("coop: circle armed graph=%u center=(%.2f,%.2f,%.2f)",root,center.x,center.y,center.z);
        return true;
    }
    return false;
}

static void CircleFrame(U here,InstanceContext* player,bool connected,uint64_t now)
{
    auto& circle=link.circle;
    if (!circle.Active())
    {
        // One peer may have accepted the last echo just before the other
        // crossed the boundary. Reconfirm its new ticket during the intro
        // handshake so a lost final reply cannot strand it outside the scene.
        if (circle.done && circle.local.ticket && circle.remote.arena==circle.local.arena &&
            circle.local.echo!=circle.remote.ticket && link.boss.arena!=circle.local.arena)
        {
            circle.local.echo=circle.remote.ticket;
            circle.next=0;
        }
        return;
    }
    bool live=here==circle.local.arena && player && player->place && g_PlayerCharacter &&
              !g_PlayerCharacter->state.dead && !admin.flying;
    BossCircle::Point at{};
    if (live)
    {
        auto p=player->place->position;
        at={p.x,p.y,p.z};
    }
    auto ticket=circle.local.ticket;
    auto result=circle.Update(link.rx.current.h.session,live && connected,hostRole,at,now);
    if (ticket!=circle.local.ticket)
    {
        const char* state=circle.local.ticket ? "inside" : "outside";
        Native::Log("coop: circle %s at %.2f %.2f %.2f",state,at.x,at.y,at.z);
        Record("Boss | circulo %s",state);
    }
    if (result!=BossCircle::None)
    {
        const char* reason=result==BossCircle::Together ? "dupla no circulo" : "parceiro desconectado";
        Record("Boss | %s",reason);
        Native::Log("coop: circle released (%s)",reason);
    }
}

// The PAL arena is shared by two different bosses. Track the instance
// that enabled the first bar, never the player's companion or the Mecha.
namespace
{
struct CortexActor
{
    InstanceContext* instance=nullptr;
    s32 id=InstanceContext::NoId;
    uint64_t retry=0;
} cortex, robot;
U replayPart=0;
constexpr U RobotGraph=3751, RobotDamage=3753;
constexpr U CortexGraph=3503, DamageGraph=3501, DamageStarter=3500;
U FirstArena() { static const U area=Area("levels/earth/hub/bossarea"); return area; }

U RootGraph(const BehaviourRunner* r)
{
    if (!r || !r->agentNode || !r->receivers || !r->levels[0] || !r->levels[0]->graph) return 0;
    return r->levels[0]->graph->bits.id;
}
}

void BossBar(BehaviourRunner* runner,unsigned icon,int maximum)
{
    cortex=robot={};
    replayPart=0;
    if (!enabled) return;
    const bool mech=icon==1025 && maximum==MechaLife::Maximum && RootGraph(runner)==RobotGraph;
    if (!mech && (icon!=1122 || maximum!=CortexLife::Maximum || RootGraph(runner)!=CortexGraph)) return;
    auto* actor=runner->agentNode->owner;
    if (!actor || !actor->chunk || !actor->chunk->name.string || Area(actor->chunk->name.string)!=FirstArena()) return;
    if (mech)
    {
        robot={actor,actor->id,0};
        Native::Log("coop: Mecha bar ready");
        return;
    }
    cortex={actor,actor->id,0};
    Native::Log("coop: Cortex bar ready");
}

// Count what the game actually accepts, not collisions or projectiles.
// A queued remote reaction goes through the very same command once.
void BossHit(BehaviourRunner* runner,int change)
{
    if (robot.instance && change==-1 && RootGraph(runner)==RobotDamage &&
        runner->agentNode->owner==robot.instance && robot.instance->id==robot.id && link.mecha.peer)
    {
        const auto& progress=G_GameController->progress;
        if (progress.play.mode!=PlayHealth || progress.counts.mostHealth!=MechaLife::Maximum ||
            !progress.counts.health) return;
        auto* node=static_cast<ObjectNodeBase*>(GetGameNode(&robot.instance->nodes,NodeObject));
        if (!node) return;
        const U msg=node->message;
        bool replay=msg==replayPart && uint64_t(MotionTime())<=robot.retry;
        link.mecha.Hit(msg,replay);
        robot.retry=replayPart=0;
        const char* who=replay ? "parceiro" : "local";
        Record("Mecha | golpe=%s parte=%u vida=%u",who,msg,progress.counts.health-1);
        Native::Log("coop: Mecha hit %s part=%u hp=%u",who,msg,progress.counts.health-1);
        return;
    }
    if (!cortex.instance || change!=-1 || RootGraph(runner)!=DamageGraph ||
        runner->agentNode->owner!=cortex.instance || cortex.instance->id!=cortex.id) return;
    const bool replay=cortex.retry!=0;
    cortex.retry=0;
    auto& progress=G_GameController->progress;
    if (!link.life.peer || progress.play.mode!=PlayHealth ||
        progress.counts.mostHealth!=CortexLife::Maximum || !progress.counts.health) return;
    if (!replay) link.life.LocalHit();
    const char* source=replay ? "parceiro" : "local";
    Record("Cortex | golpe=%s vida=%u",source,progress.counts.health-1);
    Native::Log("coop: Cortex hit %s hp=%u",source,progress.counts.health-1);
}

// The HUD can show the agreed total immediately. The actor consumes it
// through the game's own damage scripts when its teleport has ended.
unsigned CortexBar(unsigned health)
{
    if (robot.instance && link.mecha.received && !link.deaths.latched)
        return std::min(health,MechaLife::Maximum-link.mecha.Damage());
    if (!cortex.instance || !link.life.received || link.deaths.latched) return health;
    return std::min(health,CortexLife::Maximum-link.life.Damage());
}

bool SpectatingCortex()
{
    return link.rescue.Ghost() && ((cortex.instance && link.life.received) ||
                                   (robot.instance && link.mecha.received));
}

// Use the same queued trigger as a local impact. The wire carries only
// per-part counts. Never accept an event or a starter number from a peer.
static bool RobotImpact(InstanceContext* player,U msg)
{
    auto* actor=robot.instance;
    if (!actor || !player || !InstanceLive(actor) || actor->id!=robot.id || actor->flags.released ||
        actor->flags.asleep || !actor->chunk || actor->chunk!=player->chunk || !actor->place ||
        (msg!=105 && msg!=106 && msg!=59)) return false;
    auto* node=static_cast<ObjectNodeBase*>(GetGameNode(&actor->nodes,NodeObject));
    if (!node || !node->object || !node->object->triggerBehaviours.items ||
        RootGraph(node->runners[0])!=RobotGraph || node->runners[0]->nextStarter) return false;
    for (U i=0;i<node->object->header.triggerBehaviourCount;++i)
    {
        const auto& trigger=node->object->triggerBehaviours.items[i];
        if (trigger.message!=msg || trigger.starter!=3752 || trigger.runner!=0) continue;
        auto* storage=static_cast<GameEvent*>(MemoryAllocate(sizeof(GameEvent)));
        if (!storage) return false;
        Reference* sender=AddReference(player);
        auto* event=GameEvent::Construct(storage,msg,&sender,ObjectNodeKinds);
        auto* handle=AddEventReference(event);
        QueueEvent(actor,&handle);
        return true;
    }
    return false;
}

bool TestRobotImpact(InstanceContext* player,unsigned part)
{
    return std::getenv("TWIN_SWEEP_LEVEL") && link.mecha.received && RobotImpact(player,part);
}

static void CortexFrame(InstanceContext* player,bool playing,bool connected,uint64_t now)
{
    auto& life=link.life;
    const auto& gate=link.boss;
    const auto& deaths=link.deaths;
    if (gate.arena!=FirstArena() || !deaths.peer || deaths.latched)
    {
        life={};
        link.mecha={};
        replayPart=0;
        robot.retry=cortex.retry=0;
        return;
    }
    if (robot.instance)
    {
        auto& mech=link.mecha;
        mech.Bind(deaths.peer,deaths.visit,deaths.target,deaths.losses);
        if (!connected) return;
        link.SendLife(now);
        auto* gc=G_GameController;
        if (!playing || !gc || !mech.received || !gc->progress.counts.health ||
            gc->progress.counts.mostHealth!=MechaLife::Maximum || gc->progress.play.mode!=PlayHealth ||
            now<robot.retry || link.finish.waiting) return;
        U part=mech.Pending();
        if (part && RobotImpact(player,part))
        {
            replayPart=part;
            robot.retry=now+350;
        }
        return;
    }
    if (life.peer!=deaths.peer || life.visit!=deaths.visit || life.target!=deaths.target ||
        life.attempt!=deaths.losses)
    {
        life={};
        cortex.retry=0;
        if (!cortex.instance) return;
        life.Begin(hostRole,deaths.peer,deaths.visit,deaths.target,deaths.losses);
        Native::Log("coop: Cortex sync attempt=%u host=%u",deaths.losses,unsigned(hostRole));
    }
    if (!connected) return;
    // Keep sending the final count through death and the transition to
    // Mecha so a lost last packet cannot strand the other PC at one HP.
    link.SendLife(now);
    auto* actor=cortex.instance;
    if (!playing || !player || !actor || !life.received || !G_GameController) return;
    auto& progress=G_GameController->progress;
    if (progress.play.mode!=PlayHealth || progress.counts.mostHealth!=CortexLife::Maximum ||
        !progress.counts.health || progress.counts.health>CortexLife::Maximum ||
        CortexLife::Maximum-progress.counts.health>=life.Damage()) return;
    if (!InstanceLive(actor) || actor->id!=cortex.id || actor->flags.released || actor->flags.asleep ||
        actor->chunk!=player->chunk || !actor->chunk || !actor->chunk->name.string ||
        Area(actor->chunk->name.string)!=FirstArena()) return;
    auto* node=static_cast<ObjectNodeBase*>(GetGameNode(&actor->nodes,NodeObject));
    if (!node || !node->object || node->object->header.behaviourSlots<=OnDamage ||
        !node->object->behaviours.items || node->object->behaviours.items[OnDamage]!=DamageStarter) return;
    auto* runner=node->runners[0];
    // Let the normal contact handler store the point and reaction before
    // entering the damage graph. Do not interrupt a previous hit/teleport.
    if (RootGraph(runner)!=CortexGraph || runner->nextStarter || !actor->place || now<cortex.retry) return;
    auto* agentNode=AgentNodeOf(actor);
    if (!agentNode || !agentNode->agent) return;
    auto* agent=agentNode->agent;
    ContactMessage hit{};
    ContactMessage::Construct(&hit);
    hit.point=actor->place->position;
    hit.hitKinds=HitExplosion;
    hit.damage=1;
    // Contact queues a script event. It may take several frames to reach
    // DamageBossCommand, so keep the hit pending until that command runs.
    cortex.retry=now+250;
    CallVirtual<void>(agent,agent->vtable,Agent::ContactSlot,&hit,player,1u);
}

namespace
{
using Battle=CortexBattle;
struct BattleActor
{
    InstanceContext* ref;
    s32 id;
    U kind,number;
    Battle::Point origin;
    bool Live() const
    {
        auto* boss=link.battle.machine ? robot.instance : cortex.instance;
        return boss && ref && InstanceLive(ref) && ref->id==id && ref->place && !ref->flags.asleep &&
               !ref->flags.released && ref->chunk==boss->chunk;
    }
};
struct Arena
{
    BattleActor actors[24]{};
    SpawnResidentAgentCommand* laser=nullptr;
    const Battle::Ray* firing=nullptr;
    U emitted=0,played=0,bombs=0,shots=0,sights=0;
    uint64_t nextLaser=0;
    uint64_t change=0,logAt=0;
    bool online=false;
    BattleActor* Find(InstanceContext* ref)
    {
        for (auto& a:actors) if (a.ref==ref && a.id==ref->id) return &a;
        return nullptr;
    }
} arena;
bool TraceBattle() { static bool yes=std::getenv("TWIN_SWEEP_LEVEL")!=nullptr; return yes; }
Battle::Point Spot(InstanceContext* actor)
{
    actor->place->SyncPosition();
    auto& p=actor->place->position;
    return {p.x,p.y,p.z};
}
void Position(InstanceContext* actor,Battle::Point p)
{
    Vector4 v{p.x,p.y,p.z,1};
    actor->place->SyncPosition();
    if (actor->place->MoveTo(&v)) QueueObject(actor);
}
}

bool CortexBattleActive() { return arena.online; }

static bool HoldMecha(const BehaviourRunner* runner,U action)
{
    auto& b=link.battle;
    if (!b.machine || !Battle::Action(action) || !runner->agentNode ||
        !robot.instance || runner->agentNode->owner!=robot.instance || robot.instance->id!=robot.id)
        return false;
    arena.shots=0;
    if (b.Hold(action,MotionTime())) return true;
    if (TraceBattle()) Native::Log("mecha: move %u part %u step %u",action,b.local.phase,b.local.wave>>16);
    return false;
}

static bool Outbound(InstanceContext* ref,U kind)
{
    auto* node=static_cast<ObjectNodeBase*>(GetGameNode(&ref->nodes,NodeObject));
    auto* runner=node ? node->runners[0] : nullptr;
    // Once a shot is spun back, let the local game deliver the hit. Pulling
    // it back to the host's outgoing path would cancel the guest's spin.
    return runner && !runner->nextStarter && RootGraph(runner)==(kind==Battle::Missile ? 3789u : 3563u);
}

bool HoldCortexLaser(InstanceContext* owner,SpawnResidentAgentCommand* cmd)
{
    if (!arena.online || owner!=cortex.instance || hostRole || arena.firing) return false;
    // The guest learns the local command from its own script. Never take a
    // command, object ID, resource slot or pointer from a network packet.
    arena.laser=cmd;
    return true;
}

void CortexSpawn(InstanceContext* owner,InstanceContext* child,unsigned kind)
{
    if (!link.battle.peer || !child || !child->place) return;
    if (link.battle.machine)
    {
        if (!robot.instance || owner!=robot.instance || owner->id!=robot.id ||
            (kind!=Battle::Missile && kind!=Battle::Shot)) return;
    }
    else if (!cortex.instance || owner!=cortex.instance ||
        (kind!=Battle::Mover && kind!=Battle::Board && kind!=Battle::Laser && kind!=Battle::Sight &&
         kind!=Battle::Bomb && kind!=Battle::Shot)) return;
    if (kind==Battle::Board || kind==Battle::Mover)
        for (auto& a:arena.actors) if (a.kind==kind) a={};
    auto* slot=arena.Find(child);
    if (!slot) for (auto& a:arena.actors) if (!a.Live()) { slot=&a; break; }
    if (!slot) return;
    U number=0;
    if (kind==Battle::Laser)
    {
        if (arena.firing)
        {
            number=arena.firing->number;
            Position(child,arena.firing->from);
        }
        else if (hostRole) number=++arena.emitted;
    }
    if (kind==Battle::Sight) number=++arena.sights;
    if (kind==Battle::Bomb) number=++arena.bombs;
    if (link.battle.machine) number=(link.battle.local.wave>>16)*4+ ++arena.shots;
    else if (kind==Battle::Shot) number=++arena.shots;
    *slot={child,child->id,kind,number,Spot(child)};
    if (kind==Battle::Laser && number && arena.online && hostRole)
    {
        // Publish the firing instant, before any local collision can remove
        // the projectile. Both scripts use the same spread around the sight.
        auto& b=link.battle;
        Battle::Point end=b.local.player;
        for (const auto& a:arena.actors)
            if (a.kind==Battle::Sight && a.number==arena.sights && a.Live()) end=Spot(a.ref);
        U seed=number*2654435761u + b.local.visit*2246822519u;
        end.x+=float(seed&1023)/1023.f-.5f;
        end.y-=.5f;
        end.z+=float((seed>>16)&1023)/1023.f-.5f;
        b.local.rays[number%Battle::History]={number,slot->origin,end};
        b.next=0;
    }
    if (TraceBattle()) Native::Log(link.battle.machine ? "mecha: spawn %u #%u" : "arena: spawn %u #%u",kind,number);
}

// Only packets actually addressed to the player by this fight are retargeted.
// Preserve script offsets and height, and never move either real player.
void CortexAim(InstanceContext* owner,InstanceContext* target,float& x,float& z)
{
    if (!arena.online || !owner || !target || target!=controlled || !target->place ||
        (owner!=(link.battle.machine ? robot.instance : cortex.instance) && !arena.Find(owner))) return;
    const auto& goal=hostRole ? link.battle.local.player : link.battle.remote.player;
    auto here=Spot(target);
    x+=goal.x-here.x;
    z+=goal.z-here.z;
}

void MechaFocus(InstanceContext* owner,InstanceContext* target,float& x,float& z)
{
    if (link.battle.machine && owner==robot.instance) CortexAim(owner,target,x,z);
}

void CortexSpread(InstanceContext* owner,float& x,float& y,float& z)
{
    if (!arena.online || !owner) return;
    auto* obj=arena.Find(owner);
    if (!obj || obj->kind!=Battle::Laser || !obj->number) return;
    auto& b=link.battle;
    auto& ray=(hostRole ? b.local : b.remote).rays[obj->number%Battle::History];
    if (ray.number!=obj->number) return;
    x=ray.to.x;
    y=ray.to.y;
    z=ray.to.z;
    if (TraceBattle()) Native::Log("arena: laser %u start %.2f %.2f %.2f end %.2f %.2f %.2f",
        obj->number,obj->origin.x,obj->origin.y,obj->origin.z,x,y,z);
}

static void ArenaFrame(InstanceContext* player,bool playing,bool connected,uint64_t now)
{
    auto& b=link.battle;
    bool machine=robot.instance!=nullptr;
    const auto& boss=machine ? robot : cortex;
    auto* actor=boss.instance;
    auto* gc=G_GameController;
    const auto& life=link.life;
    const auto& mech=link.mecha;
    U peer=machine ? mech.peer : life.peer;
    U maximum=machine ? MechaLife::Maximum : CortexLife::Maximum;
    if (!peer || !actor || !gc || link.deaths.latched || gc->progress.play.mode!=PlayHealth ||
        gc->progress.counts.mostHealth!=maximum || !gc->progress.counts.health || !InstanceLive(actor) ||
        actor->id!=boss.id || actor->flags.released || actor->flags.asleep)
    {
        if (b.peer) { b={}; arena={}; }
        return;
    }
    if (b.Bind(peer,machine ? mech.local.visit : life.visit,machine ? mech.local.target : life.target,
               machine ? mech.local.attempt : life.attempt,hostRole,machine)) arena={};
    arena.online=connected && b.Fresh(now) && playing && player && player->place && player->chunk==actor->chunk;
    if (!connected) return;
    auto& out=b.local;
    auto& in=b.remote;
    out.active=playing && player && player->place && !link.rescue.Ghost() && !admin.flying;
    // Equal health can mean different surviving weapons. Encode all three
    // damage counts to keep a previous arm's missiles out of the next phase.
    U phase=machine ? mech.applied[0]+3*mech.applied[1]+9*mech.applied[2] : maximum-gc->progress.counts.health;
    if (out.phase!=phase)
    {
        out.phase=phase;
        out.wave=0;
        b.waiting=false;
        b.next=0;
        arena.laser=nullptr;
        arena.shots=arena.bombs=arena.sights=0;
        for (auto& a:arena.actors)
            if (a.kind!=Battle::Board && a.kind!=Battle::Mover) a={};
        for (auto& r:out.rays) r={};
    }
    if (!playing || !player || !player->place || !actor->place)
    {
        link.SendBattle(now);
        return;
    }
    out.player=Spot(player);
    if (hostRole)
    {
        U prev=out.aim;
        b.Choose(out.active,arena.online && in.active && !link.rescue.PartnerDown(now),now,arena.change);
        if (out.aim) out.player=in.player;
        if (prev!=out.aim) Record(machine ? "Mecha | alvo=%s" : "Cortex | alvo=%s",out.aim ? "parceiro" : "host");
    }
    auto* node=static_cast<ObjectNodeBase*>(GetGameNode(&actor->nodes,NodeObject));
    auto* runner=node ? node->runners[0] : nullptr;
    U root=RootGraph(runner);
    U wave=root;
    if (!machine && root && runner->depth<BehaviourRunner::Levels)
        for (U i=1;i<=runner->depth;++i)
        {
            auto* l=runner->levels[i];
            U id=l && l->graph ? l->graph->bits.id : 0;
            if (id==3591 || id==3593 || id==3595) wave=id;
        }
    if (!machine) out.wave=wave;
    else wave=out.wave;
    U primary=machine ? Battle::Robot : Battle::Boss;
    U count=0;
    auto sync=[&](InstanceContext* ref,U kind,U number) {
        if (hostRole)
        {
            if (count>=Battle::Actors) return;
            auto p=Spot(ref);
            ref->place->SyncRotation();
            auto q=ref->place->rotation;
            Battle::Pose pose{kind,number,p,q.x,q.y,q.z,q.w};
            if (pose.Valid(machine)) out.pose[count++]=pose;
        }
        else if (arena.online && in.phase==phase &&
                 (machine ? root==RobotGraph : in.wave && root!=DamageGraph && in.wave!=DamageGraph))
        {
            for (const auto& pose:in.pose)
            {
                if (kind!=pose.kind || number!=pose.number) continue;
                Position(ref,pose.p);
                Vector4 q{pose.x,pose.y,pose.z,pose.w};
                ref->place->SyncRotation();
                if (ref->place->TurnTo(&q)) QueueObject(ref);
                ++count;
                break;
            }
        }
    };
    if (hostRole) for (auto& v:out.pose) v={};
    // A peer may still be waiting for its checkpoint animation to end.
    // Let both native take-offs start before correcting a jump in progress.
    if (!machine || (root==RobotGraph && (hostRole || in.wave==wave ||
        ((in.wave&0xffff)!=Battle::Jump && (wave&0xffff)!=Battle::Jump))))
        sync(actor,primary,0);
    for (auto& a:arena.actors)
    {
        if (!a.Live()) { a={}; continue; }
        if (machine && (a.ref->parent || !Outbound(a.ref,a.kind))) continue;
        if (a.kind!=Battle::Laser && !(a.kind==Battle::Bomb && a.ref->parent))
        {
            U before=count;
            sync(a.ref,a.kind,a.number);
            if (machine && !hostRole && before!=count && TraceBattle() && now>=arena.logAt)
            {
                auto pos=Spot(a.ref);
                Native::Log("mecha: projectile %u #%u at %.2f %.2f %.2f",a.kind,a.number,pos.x,pos.y,pos.z);
            }
        }
    }
    if (!hostRole && arena.online && arena.laser && in.phase==phase && root==CortexGraph &&
        in.wave==3595 && now>=arena.nextLaser)
    {
        // History heals dropped datagrams. Never replay a whole late burst.
        const Battle::Ray* latest=nullptr;
        for (const auto& r:in.rays)
            if (r.number>arena.played && (!latest || r.number>latest->number)) latest=&r;
        if (latest)
        {
            // Recover a single dropped packet, spacing shots across frames.
            const auto& missed=in.rays[(latest->number-1)%Battle::History];
            if (latest->number==arena.played+2 && missed.number==arena.played+1) latest=&missed;
            arena.played=latest->number;
            arena.nextLaser=now+65;
            arena.firing=latest;
            arena.laser->Execute(nullptr,runner,nullptr);
            arena.firing=nullptr;
        }
    }
    if (TraceBattle() && arena.online && now>=arena.logAt)
    {
        auto p=Spot(actor);
        if (!hostRole && in.pose[0].kind==primary && in.phase==phase && count)
        {
            auto& expected=in.pose[0].p;
            Native::Log(machine ? "mecha: error %.3f" : "arena: error %.3f",std::abs(expected.x-p.x)+std::abs(expected.y-p.y)+std::abs(expected.z-p.z));
        }
        auto& authority=hostRole ? out : in;
        Native::Log(machine ? "mecha: sync %u wave %u/%u aim %u %.2f %.2f pos %.2f %.2f %.2f actors %u" :
                              "arena: sync %u wave %u/%u aim %u %.2f %.2f pos %.2f %.2f %.2f actors %u",
            hostRole ? b.serial+1 : b.received,wave,authority.wave,authority.aim,authority.player.x,
            authority.player.z,p.x,p.y,p.z,count);
        arena.logAt=now+150;
    }
    link.SendBattle(now);
}

// The PAL directors that lead into combat. Use the port's site table for
// their areas, not the current player (some intros swap the player).
bool DeferBossIntro(const BehaviourRunner* director,int duration)
{
    // A new director can start before the previous vote's retransmit window ends.
    if (G_GameController && G_GameController->State()==GameController::StatePlaying)
        link.vote={};
    if (!enabled || !director) return false;
    auto now=uint64_t(MotionTime());
    if (link.sync.Active(now) && link.sync.peer==link.rx.current.h.session && G_GameController->State()==GameController::StatePlaying &&
        G_GameController->NextState()==GameController::NoState)
    {
        if (introPending) return true;
        // Key the exact director path and state, including scenes outside the
        // skip table. Multiple scenes can share a chunk or a parent graph.
        auto* owner=director->agentNode ? director->agentNode->owner : nullptr;
        auto* chunk=owner ? owner->chunk : nullptr;
        U key=chunk && chunk->name.string ? Area(chunk->name.string) : local.h.area;
        U graph=0,arena=0;
        bool boss=G_GameController->progress.play.mode==PlayHealth || link.boss.waiting || link.finish.waiting;
        for (U i=0;i<=director->depth && i<BehaviourRunner::Levels;++i)
        {
            auto* l=director->levels[i];
            if (!l || !l->graph || l->bits.finished) continue;
            graph=l->graph->bits.id;
            key=SyncMode::SceneStep(key,graph,l->graph->states,l->state);
            switch (graph)
            {
            case 6669: case 3503: case 4015: case 4509: case 5229: case 5451: case 6185: case 6233: case 5721:
                boss=true;
                for (const auto& site:g_CutsceneSites) if (site.site==graph) arena=Area(site.chunk);
            }
        }
        // HubA places three copies of the same training director. Their
        // graph, state and object name are identical, their authored spots
        // are not. Never key the scene on the moving player or a pointer.
        if (graph==3487 && owner && !boss)
        {
            auto* object=static_cast<ObjectNodeBase*>(GetGameNode(&owner->nodes,NodeObject));
            CrateKey spot{};
            if (object && PlacementKey(object,0,spot))
            {
                for (auto coordinate : {spot.x,spot.y,spot.z})
                    key=(key^uint16_t(coordinate))*16777619u;
            }
        }
        if (link.sync.Arrive(key ? key : 1,now,key && graph && !boss))
        {
            bossIntroArea=arena;
            introDuration=duration;
            introPending=true;
            admin.SetFlight(false);
            admin.Close();
            Record("Cena | aguardando parceiro, roteiro=%u chave=%08x visita=%u repetida=%u",
                   graph,link.sync.scene.arena,link.sync.scene.visit,unsigned(link.sync.completed.count(key)));
            Native::Log("coop: scene waiting graph=%u key=%u",graph,key);
            return true;
        }
    }
    if (!director->receivers) return false;
    for (U i=0; i<=director->depth && i<BehaviourRunner::Levels; ++i)
    {
        auto* level=director->levels[i];
        if (!level || level->bits.finished || !level->graph) continue;
        U graph=level->graph->bits.id;
        switch (graph)
        {
        case 6669: case 3503: // party arena and Mecha-Bandicoot
        case 4015: case 4509: // Tikimon and the high seas arena
        case 5229: case 5451: // Dingodile and Uka Uka
        case 6185: case 6233: // Madame Amberly
        case 5721:            // Evil Twins
            for (const auto& site : g_CutsceneSites)
                if (site.site==graph)
                {
                    bossIntroArea=Area(site.chunk);
                    Native::Log("coop: boss intro %u in %s",graph,site.chunk);
                    if (G_GameController->State()!=GameController::StatePlaying ||
                        G_GameController->NextState()!=GameController::NoState) return false;
                    // The circle already applied the disconnect grace period.
                    if (link.circle.done && link.circle.local.arena==bossIntroArea && !link.circle.local.ticket)
                        return false;
                    auto& gate=link.intro;
                    gate.Arrive(bossIntroArea,link.rx.current.h.session,uint64_t(MotionTime()),true);
                    if (!gate.waiting) return false;
                    introDuration=duration;
                    introPending=true;
                    admin.SetFlight(false);
                    admin.Close();
                    Record("Boss | aguardando antes da cena em %s",site.chunk);
                    Native::Log("coop: intro waiting before cutscene %u in %s",graph,site.chunk);
                    return true;
                }
        }
    }
    return false;
}

namespace
{
std::atomic<bool> spacePressed{};
uint64_t lastSkipPoll=0;
bool skipStarted=false;

U LocalIcon()
{
    auto type=G_GameController->progress.play.character;
    return admin.skin ? U(admin.skin) : type==CharacterCortex ? 2u : type==CharacterNina ? 3u : 1u;
}

void VoteFrame(uint64_t now)
{
    bool pressed=spacePressed.exchange(false);
    auto& vote=link.vote;
    auto state=G_GameController ? G_GameController->State() : GameController::NoState;
    if (state!=GameController::StateWatching)
    {
        lastSkipPoll=0;
        if (state!=GameController::StatePaused)
        {
            // Keep acknowledging for a short time if the last reply was lost.
            if (skipStarted && vote.peer && !vote.repeatUntil) vote.repeatUntil=now+1800;
            if (!vote.repeatUntil || now>=vote.repeatUntil) vote={};
            skipStarted=false;
        }
    }
    else if (!skipStarted)
    {
        // A brief UDP gap is not a solo session. Require a fresh press if
        // the synchronized room really dissolved during the movie.
        if (vote.peer && (!link.sync.Active(now) || vote.peer!=link.sync.peer)) vote={};
        if (pressed && !chat.editing && !admin.Open() && ScenePrompt().count && !vote.local.yes)
        {
            vote.Accept();
            Native::Log("coop: space vote (%s)",vote.peer ? "duo" : "individual");
        }
    }
    if (enabled && vote.peer) link.SendVote(now);
}
}

void PressSkip() { spacePressed.store(true); }

SkipPrompt ScenePrompt()
{
    SkipPrompt prompt{};
    if (!G_GameController || G_GameController->State()!=GameController::StateWatching ||
        !lastSkipPoll || uint64_t(MotionTime())-lastSkipPoll>200 || skipStarted) return prompt;
    auto& vote=link.vote;
    unsigned me=vote.peer && sessionHud.guest ? 1 : 0;
    prompt.count=vote.peer ? 2 : 1;
    prompt.icon[me]=LocalIcon();
    prompt.accepted[me]=vote.local.yes;
    if (vote.peer)
    {
        prompt.icon[1-me]=vote.otherIcon;
        prompt.accepted[1-me]=vote.local.ack;
    }
    return prompt;
}

// Called only by an actual skip rule or the verified fast-forward path.
bool SkipScene()
{
    if (!G_GameController || G_GameController->State()!=GameController::StateWatching) return false;
    auto now=uint64_t(MotionTime());
    if (link.vote.repeatUntil) link.vote={};
    if (!lastSkipPoll) Native::Log("coop: skip available (%s)",link.vote.peer ? "duo" : "individual");
    lastSkipPoll=now;
    if (!link.vote.Approved(now)) return false;
    if (!skipStarted) Native::Log("coop: skip approved (%s)",link.vote.peer ? "2/2" : "1/1");
    skipStarted=true;
    return true;
}

bool BossIntroPending() { return introPending; }

// Called just before the controller consumes the next state. The director
// and skip metadata were registered in the trigger frame. Only the fade
// duration is kept here, never a pointer into the script runner.
void ResumeBossIntro()
{
    if (!introPending || link.intro.waiting || link.sync.scene.waiting || G_GameController->State()!=GameController::StatePlaying ||
        G_GameController->NextState()!=GameController::NoState) return;
    introPending=false;
    auto& sync=link.sync;
    if (sync.lockedEcho && sync.scene.arena && sync.Active(uint64_t(MotionTime())))
    {
        link.vote.Begin(sync.peer,sync.scene.arena,sync.scene.visit,sync.lockedEcho,LocalIcon());
        if (sessionHud.other.data.icon) link.vote.otherIcon=sessionHud.other.data.icon;
    }
    if (G_GameController->StartCutscene(introDuration)) sync.Started();
}

void SceneFinished()
{
    if (auto key=link.sync.FinishedWatching())
    {
        Native::Log("coop: scene completed key=%u",key);
        Record("Cena | concluida | chave=%08x",key);
    }
}

unsigned ScenePartnersMissing()
{
    if (!enabled || !introPending || !G_GameController ||
        G_GameController->State()!=GameController::StatePlaying) return 0;
    // The reconnect panel takes over when heartbeats stop.
    if (uint64_t(MotionTime())-link.sync.scene.seen>=1500) return 0;
    return link.sync.MissingAtScene();
}

BossScreen::Stage BossWaitScreen()
{
    if (!enabled || !G_GameController || G_GameController->State()!=GameController::StatePlaying)
        return BossScreen::Hidden;
    if (link.sync.scene.waiting)
        return uint64_t(MotionTime())-link.sync.scene.seen>=1500 ? BossScreen::Reconnecting : BossScreen::Hidden;
    if (link.intro.waiting)
        return uint64_t(MotionTime())-link.intro.seen>=1500 ? BossScreen::Reconnecting : BossScreen::Entrance;
    return link.boss.waiting ? BossScreen::Combat : BossScreen::Hidden;
}

// A positive-to-zero transition in DamageBossCommand, not merely hiding
// the bar (phase changes, loading, restarting). The PAL damage graphs
// distinguish the two complete fights in bossarea.
void BossDefeated(const BehaviourLevel* level)
{
    if (!enabled || !G_GameController || !level || !level->graph ||
        G_GameController->State()!=GameController::StatePlaying || link.boss.waiting ||
        link.deaths.latched || link.deaths.Pending() || !g_PlayerCharacter || g_PlayerCharacter->state.dead) return;
    const U graph=level->graph->bits.id;
    // Evil Twins stages one and two, and earlier rounds of Henchmania.
    if (graph==5809 || graph==6055 || (graph==4555 && G_GameController->progress.counts.mostHealth!=1)) return;
    // Winning while the partner is still a ghost releases both characters
    // for the transition. There is no live boss left to survive.
    if ((graph==DamageGraph || graph==RobotDamage) && SpectatingCortex())
    {
        link.rescue.local.down=link.rescue.local.remaining=0;
        link.rescue.next=0;
    }
    if (!link.finish.Complete(graph,uint64_t(MotionTime()))) return;
    admin.SetFlight(false);
    admin.Close();
    Record("Boss | vitoria local, aguardando parceiro | roteiro=%u",graph);
    Native::Log("coop: boss finish waiting graph=%u",graph);
}

// Called by Playing, after the state transition. Even when just one player
// skips the intro, neither side starts combat until both can actually play.
bool BossWaiting()
{
    if (!enabled || !G_GameController) return false;
    // A director may already have swapped the active character or camera.
    if (introPending || link.sync.field.Ghost() || (link.rescue.Ghost() && !SpectatingCortex())) return true;
    auto& progress=G_GameController->progress;
    auto* player=progress.Instance(progress.play.character);
    const char* name=player && player->chunk ? player->chunk->name.string : nullptr;
    auto& gate=link.boss;
    if (!name) return gate.waiting || link.finish.waiting;
    U here=Area(name);
    if (here!=link.circle.local.arena && link.circle.local.arena) link.circle.Clear();
    if (here!=link.intro.arena) link.intro.Leave();
    if (here!=gate.arena) gate.Leave();
    if (!gate.arena && !link.circle.Active() && (bossIntroArea==here || progress.play.mode==PlayHealth))
    {
        uint64_t now=uint64_t(MotionTime());
        gate.Arrive(here,link.rx.current.h.session,now);
        if (gate.waiting)
        {
            admin.SetFlight(false);
            admin.Close();
            Record("Boss | aguardando parceiro em %s",name);
            Native::Log("coop: boss waiting in %s",name);
        }
    }
    bossIntroArea=0;
    return gate.waiting || (gate.arena && link.finish.waiting);
}

static bool forceBossDeath=false,protectRetry=false,restoreGround=false;
static BossRescue::Point lastGround{};
static uint64_t groundAt=0;

static FieldLanding landing;
static bool SyncGrounded(InstanceContext* player)
{
    auto* c=g_PlayerCharacter;
    return c && c->instance==player && player && player->place && c->part &&
           !c->state.dead && !c->vehicle && !admin.flying &&
           static_cast<CharacterPart*>(c->part)->flags.onGround;
}

// Check the local collision mesh as the two maps can have different bridges
// and crates. Never teleport to an airborne pose or across a map boundary.
static bool RestoreSpot(InstanceContext* player,BossRescue::Point spot)
{
    auto* c=g_PlayerCharacter;
    if (!c || c->instance!=player || !c->body || c->vehicle || !player->chunk ||
        !player->place || !BossRescue::Valid(spot)) return false;
    Vector4 from{spot.x,spot.y+.6f,spot.z,1.f},found{};
    auto* omit=player;
    if (!CastHullDown(1.4f,player->chunk,&c->body->standingHull,&from,SurfaceFlags::SolidToPlayerProbes,
                      SolidOrProjectileNodeKinds,&found,&omit,1) ||
        !BossRescue::Valid({found.x,found.y,found.z}) || std::abs(found.y-spot.y)>.8f) return false;
    found.y+=.08f;
    found.w=1;
    player->place->SyncPosition();
    if (!player->place->MoveTo(&found)) return false;
    QueueObject(player);
    c->Reset();
    c->velocity={0,0,0,1};
    c->verticalBoost=0;
    c->lastPosition=c->fallStart=found;
    return true;
}

static bool ReturnToPartner(InstanceContext* player,uint64_t now)
{
    auto& sync=link.sync;
    const auto& peer=link.rx.current.h;
    if (!sync.Active(now) || !sync.remote.grounded || now-sync.seen>400 || !peer.count ||
        !sync.area || sync.area!=peer.area || sync.area!=sync.remote.area ||
        !player || !player->chunk || !player->chunk->name.string ||
        Area(player->chunk->name.string)!=peer.area || sync.remote.rescue.down) return false;
    auto p=sync.remote.rescue.spot;
    for (int i=0;i<3;++i)
        if (std::abs(peer.root.m[3][i]-(i==0?p.x:i==1?p.y:p.z))>3.f) return false;
    return RestoreSpot(player,p);
}

// Ignore unsupported edges and damage surfaces, including death planes.
static bool FieldFloor(ChunkData* chunk,BossRescue::Point p,float& height)
{
    Vector4 from{p.x,p.y+.6f,p.z,1},to{p.x,p.y-.8f,p.z,1},hit{};
    CollisionHit tri{};
    if (!GetCollisionCheck(chunk,&from,&to,SurfaceFlags::SolidToPlayerProbes,nullptr,&hit,&tri) ||
        tri.surface>=128 || tri.surface>=g_CollisionSurfaces.count || !std::isfinite(hit.y)) return false;
    auto& surface=g_CollisionSurfaces.surfaces[tri.surface];
    if (surface.flags.sendsContactMessageToPlayer && surface.contact.damage) return false;
    height=hit.y;
    return true;
}

static bool FieldSpot(CharacterAgent* c,BossRescue::Point p,Vector4& target)
{
    auto* actor=c->instance;
    float floor;
    if (!c->body || !BossRescue::Valid(p) || !FieldFloor(actor->chunk,p,floor)) return false;
    for (auto offset : {BossRescue::Point{.28f,0,0},{-.28f,0,0},{0,0,.28f},{0,0,-.28f}})
    {
        float y;
        if (!FieldFloor(actor->chunk,{p.x+offset.x,floor,p.z+offset.z},y) || std::abs(y-floor)>.25f)
            return false;
    }
    Vector4 from{p.x,floor+.6f,p.z,1};
    if (!CastHullDown(1.4f,actor->chunk,&c->body->standingHull,&from,SurfaceFlags::SolidToPlayerProbes,
                      SolidOrProjectileNodeKinds,&target,&actor,1) ||
        !BossRescue::Valid({target.x,target.y,target.z}) || std::abs(target.y-floor)>.25f) return false;
    target.y+=.08f;
    target.w=1;
    return true;
}

static void PlaceOnField(CharacterAgent* c,Vector4 target)
{
    auto* actor=c->instance;
    actor->place->SyncPosition();
    if (actor->place->MoveTo(&target)) QueueObject(actor);
    c->Reset();
    c->velocity={0,0,0,1};
    c->verticalBoost=0;
    c->lastPosition=c->fallStart=actor->place->position;
}

static bool PlaceFieldPair(CharacterAgent* c,BossRescue::Point p)
{
    Vector4 lead{},tail{};
    if (c->vehicle || !FieldSpot(c,p,lead)) return false;
    CharacterAgent* other=nullptr;
    if (auto* pair=c->link)
    {
        if (!pair->bits.leader || pair->bits.state!=CharacterLink::StateTied) return false;
        other=pair->Second();
        if (!other || !other->link || other->link->Leader()!=c || other->state.dead || other->vehicle ||
            !other->instance || !InstanceLive(other->instance) || !other->instance->place ||
            other->instance->chunk!=c->instance->chunk) return false;
        auto* place=c->instance->place;
        RotateAndTranslate(place);
        const auto& facing=*RowOf(&place->matrix,2);
        if (!FieldSpot(other,{lead.x-1.3f*facing.x,lead.y,lead.z-1.3f*facing.z},tail) ||
            std::abs(lead.y-tail.y)>.4f) return false;
    }
    PlaceOnField(c,lead);
    if (other)
    {
        PlaceOnField(other,tail);
        other->link->swingPosition=other->instance->place->position;
        other->link->swingVelocity={0,0,0,1};
    }
    return true;
}

static void FieldCheckpoint(GameController* gc,const char* reason)
{
    landing={};
    link.sync.field={};
    link.sync.next=0;
    if (gc->NextState()==GameController::NoState && gc->RequestRestart(EntryCheckpoint))
    {
        Native::Log("coop: field checkpoint reason=%s lives=%u",reason,gc->progress.counts.lives);
        Record("Resgate | retorno=checkpoint | motivo=%s",reason);
    }
}

static bool FieldHit(InstanceContext* player,bool fatal,uint64_t now)
{
    auto& sync=link.sync;
    auto& rescue=sync.field;
    if (rescue.Ghost() || now<rescue.shield) return true;
    auto* c=g_PlayerCharacter;
    if (!fatal || !c || c->instance!=player || c->state.dead ||
        !player->chunk || !player->chunk->name.string ||
        sync.area!=Area(player->chunk->name.string) ||
        G_GameController->NextState()!=GameController::NoState || introPending) return false;
    const auto& p=player->place->position;
    BossRescue::Point spot{p.x,p.y,p.z};
    if (!sync.StartFieldRescue(link.rx.current.h.session,spot,now))
    {
        if (sync.peer && (sync.offer || sync.remote.enabled))
            Record("Resgate | sem inicio | areas=%08x/%08x visita=%u/%u sync=%llu ms falha=%u",
                   sync.area,sync.remote.area,sync.visit,sync.remote.visit,
                   static_cast<unsigned long long>(now-sync.seen),unsigned(rescue.failed));
        return false;
    }
    landing.fall=now;
    admin.SetFlight(false);
    admin.Close();
    Native::Log("coop: field down duration=%u lives=%u paired=%u vehicle=%u at %.2f %.2f %.2f",
                rescue.local.remaining,G_GameController->progress.counts.lives,c->link!=nullptr,
                c->vehicle ? c->vehicle->Kind() : 0,p.x,p.y,p.z);
    Record("Resgate | espectador por 5 s | veiculo=%u dupla=%u eco=%u",
           c->vehicle ? c->vehicle->Kind() : 0,unsigned(c->link!=nullptr),unsigned(rescue.Compatible(now)));
    return true;
}

static void FieldFrame(InstanceContext* player,bool playing,bool connected,U area,uint64_t now)
{
    auto& sync=link.sync;
    auto& rescue=sync.field;
    auto* gc=G_GameController;
    auto* c=g_PlayerCharacter;
    const auto& peer=link.rx.current.h;
    auto result=sync.Tick(peer.session,connected,now);
    if (result!=BossGate::None)
    {
        auto delay=static_cast<unsigned long long>(now-sync.scene.began);
        bool different=result==BossGate::DifferentScenes;
        bool catchup=result==BossGate::PartnerFinished;
        Native::Log("coop: scene released %s after %llu ms",
                    catchup ? "partner finished" : different ? "separately" : result==BossGate::Together ? "together" : "offline",delay);
        Record("Cena | %s | local=%08x/%u remoto=%08x/%u espera=%llu ms",
               catchup ? "parceiro ja concluiu, liberada para um" :
               different ? "cenas diferentes, liberadas individualmente" :
               result==BossGate::Together ? "dupla pronta" : "desconectado",
               sync.scene.arena,sync.scene.visit,sync.scene.remote.arena,sync.scene.remote.visit,delay);
    }
    bool paused=gc && gc->State()==GameController::StatePaused;
    bool active=sync.Active(now) && sync.peer==peer.session;
    bool ready=playing && active && area && gc && c && player && c->instance==player &&
               player->place && InstanceLive(player);
    U here=paused ? sync.area : ready ? area : 0;
    if (here!=sync.area)
    {
        landing={};
        sync.Enter(here);
    }
    bool grounded=ready && SyncGrounded(player) && !rescue.Ghost() && !link.rescue.Ghost();
    if (ready && gc->progress.play.mode!=PlayHealth && !link.boss.waiting)
    {
        if (!rescue.Ghost() && !rescue.failed)
        {
            if (connected && sync.remote.area==here && sync.remote.visit && !c->state.dead)
                rescue.Bind(peer.session,sync.visit,sync.remote.visit,0);
            else if (rescue.peer && now>=rescue.shield && peer.model!=PausedModel) rescue={};
        }
        if (landing.peer!=sync.peer)
        {
            landing={};
            landing.peer=sync.peer;
        }
        const auto& pos=player->place->position;
        if (landing.placed)
        {
            // A real landing can be followed immediately by a jump or a vehicle.
            if (landing.landed && (c->vehicle || admin.flying || pos.y>landing.height+.25f))
                landing.placed=0;
            else if (!grounded) landing.landed=0;
            else if (!landing.landed) landing.landed=now;
            if (!landing.placed || (landing.landed && now-landing.landed>=100))
            {
                Native::Log("coop: field landed at %.2f %.2f %.2f paired=%u lives=%u",
                            pos.x,pos.y,pos.z,c->link!=nullptr,gc->progress.counts.lives);
                Record("Resgate | pouso confirmado em (%.1f, %.1f, %.1f)",pos.x,pos.y,pos.z);
                landing.placed=0;
            }
            else if (pos.y<landing.height-2.f || now-landing.placed>1200)
            {
                FieldCheckpoint(gc,"sem pouso");
                return;
            }
        }
        landing.Observe(grounded && !landing.placed,{pos.x,pos.y,pos.z},now);
        auto p=sync.remote.rescue.spot;
        const auto* root=link.rx.RecentRoot(now);
        bool usable=connected && sync.remote.grounded && !sync.remote.failed && !sync.remote.rescue.down &&
                    sync.remote.area==here && sync.remote.visit==rescue.local.target &&
                    sync.remote.rescue.target==sync.visit && sync.remote.rescue.visit==sync.remote.visit &&
                    peer.count && peer.area==here && now-sync.seen<=400 && root &&
                    std::abs(root->m[3][0]-p.x)<3.f && std::abs(root->m[3][1]-p.y)<1.5f &&
                    std::abs(root->m[3][2]-p.z)<3.f;
        bool stable=landing.Stable(usable,p,sync.seen);
        auto outcome=rescue.Tick(connected && !c->state.dead && sync.remote.area==here,now,sync.PartnerFailed(now));
        // Native death animations can differ by several seconds. On a
        // double KO keep the faster player from starting a solo replay
        // while the other is still fading out, even after field is reset.
        if (outcome==BossRescue::BothDown) sync.restartTogetherUntil=now+8000;
        if (outcome==BossRescue::BothDown || outcome==BossRescue::Expired)
            Record("Resgate | encerrado=%s",outcome==BossRescue::BothDown ? "queda dupla" : "sem confirmacao");
        if (outcome==BossRescue::Revived)
        {
            bool together=stable && PlaceFieldPair(c,p);
            if (!together && !landing.RestorePrevious([&](auto spot){return PlaceFieldPair(c,spot);}))
            {
                FieldCheckpoint(gc,c->vehicle ? "veiculo" : "sem solo seguro");
                return;
            }
            landing.placed=now;
            landing.landed=0;
            landing.height=pos.y;
            Native::Log("coop: field revived where=%s lives=%u paired=%u",together ? "partner" : "ground",
                        gc->progress.counts.lives,c->link!=nullptr);
            Record("Resgate | retorno=%s | dupla=%u",together ? "parceiro" : "solo",c->link!=nullptr);
        }
        if (rescue.failed && !c->state.dead && gc->NextState()==GameController::NoState)
        {
            auto* ride=c->vehicle;
            if (ride && (!ride->other || !CallVirtual<u32>(ride->other,ride->other->vtable,Agent::IsCharacterSlot)))
            {
                FieldCheckpoint(gc,"veiculo sem passageiro");
                return;
            }
            if (outcome!=BossRescue::None) Native::Log("coop: field failed %s",outcome==BossRescue::BothDown ? "both" : "offline");
            ContactMessage hit{};
            ContactMessage::Construct(&hit);
            hit.point=player->place->position;
            hit.point.w=0;
            hit.hitKinds=HitGeneric;
            hit.damage=100;
            forceBossDeath=true;
            c->Contact(&hit,nullptr,0);
            forceBossDeath=false;
        }
    }
    else if (!paused)
    {
        landing={};
        if (rescue.peer || rescue.failed) rescue={};
    }
    if (grounded && !rescue.failed)
    {
        auto p=player->place->position;
        rescue.local.spot={p.x,p.y,p.z};
    }
    // Do not deadlock on silence: these small signed heartbeats have
    // their own cadence and can restore contact without a full skeleton.
    if (peer.session) link.SendSync(now,grounded,syncCamera);
}

bool PreserveLastLife() { return enabled && protectRetry; }

bool InterceptFieldHit(InstanceContext* player,bool fatal)
{
    auto* gc=G_GameController;
    return !forceBossDeath && enabled && gc && player && player->place &&
           gc->State()==GameController::StatePlaying && gc->progress.play.mode!=PlayHealth &&
           !link.finish.waiting && FieldHit(player,fatal,uint64_t(MotionTime()));
}

bool InterceptBossHit(InstanceContext* player,bool fatal)
{
    auto& rescue=link.rescue;
    auto* gc=G_GameController;
    if (InterceptFieldHit(player,fatal)) return true;
    if (forceBossDeath || !enabled || !gc || !player || !player->place ||
        gc->State()!=GameController::StatePlaying || !rescue.peer || link.deaths.latched ||
        link.deaths.Pending() || !player->chunk || !player->chunk->name.string ||
        Area(player->chunk->name.string)!=link.boss.arena) return false;
    auto now=uint64_t(MotionTime());
    // Boss hazards keep moving for several seconds after the last hit.
    // Ignore them until the next bar, checkpoint or departure. The two
    // health bars share the same chunk, so checking the area alone is unsafe.
    if (link.boss.arena==FirstArena() && (link.finish.won==DamageGraph || link.finish.won==RobotDamage) &&
        (link.finish.waiting || gc->progress.play.mode!=PlayHealth || !gc->progress.counts.health))
    {
        if (fatal && TraceBattle()) Native::Log("coop: victory protected graph=%u lives=%u",link.finish.won,gc->progress.counts.lives);
        return true;
    }
    if (rescue.Ghost() || now<rescue.shield) return true;
    if (!fatal || gc->progress.play.mode!=PlayHealth || !gc->progress.counts.health ||
        gc->NextState()!=GameController::NoState || !g_PlayerCharacter || g_PlayerCharacter->state.dead ||
        link.boss.waiting || link.finish.waiting || !rescue.Compatible(now)) return false;
    auto p=player->place->position;
    BossRescue::Point spot{p.x,p.y,p.z};
    // For a lethal fall the ghost belongs at the last reachable point.
    restoreGround=groundAt && now-groundAt<6000 && !g_PlayerCharacter->vehicle &&
                  (p.y<lastGround.y-.8f || p.y>lastGround.y+1.5f);
    if (restoreGround) spot=lastGround;
    if (!rescue.Fall(spot,now)) return false;
    admin.SetFlight(false);
    admin.Close();
    Native::Log("coop: ghost down id=%u lives=%u at %.2f %.2f %.2f",rescue.local.down,
                gc->progress.counts.lives,spot.x,spot.y,spot.z);
    Record("Boss | fantasma=%u vidas=%u",rescue.local.down,gc->progress.counts.lives);
    return true;
}

// Negotiated by the same arena handshake that releases the fight. The
// gate stays latched after a victory, so require live boss mode as well.
static void BossDeathFrame(InstanceContext* player,bool playing,bool connected,uint64_t now)
{
    auto& deaths=link.deaths;
    auto& rescue=link.rescue;
    auto& finish=link.finish;
    const auto& gate=link.boss;
    // A checkpoint outside the arena can make just one PC re-enter.
    // Bind again only after the new pair of visit numbers is confirmed.
    if (!gate.arena || gate.waiting || !gate.peer || gate.peer!=link.rx.current.h.session ||
        gate.remote.arena!=gate.arena || gate.remote.echo!=gate.visit || now-gate.seen>=8000)
    {
        if (finish.waiting) Native::Log("coop: boss finish cancelled (left arena or disconnected)");
        finish={};
        deaths={};
        rescue={};
        groundAt=0;
        protectRetry=restoreGround=false;
        return;
    }
    if (deaths.peer!=gate.peer || deaths.visit!=gate.visit || deaths.target!=gate.remote.visit)
        deaths.Begin(gate.peer,gate.visit,gate.remote.visit);

    finish.Bind(deaths.peer,deaths.visit,deaths.target,deaths.losses);
    rescue.Bind(deaths.peer,deaths.visit,deaths.target,deaths.losses);
    auto* gc=G_GameController;
    if (gc && gc->State()==GameController::StateRestarting)
    {
        deaths.Respawn();
        protectRetry=restoreGround=false;
        groundAt=0;
    }
    auto* character=g_PlayerCharacter;
    if (playing && gc && player && InstanceLive(player) && character && character->instance==player &&
        player->place && player->chunk && player->chunk->name.string &&
        Area(player->chunk->name.string)==gate.arena && !deaths.latched &&
        (finish.waiting || (gc->progress.play.mode==PlayHealth && gc->progress.counts.health)))
    {
        auto pos=player->place->position;
        if (rescue.Ghost() && restoreGround)
        {
            auto spot=rescue.local.spot;
            Vector4 to{spot.x,spot.y+.12f,spot.z,1.f};
            player->place->SyncPosition();
            if (player->place->MoveTo(&to)) QueueObject(player);
            character->Reset();
            restoreGround=false;
        }
        if (!rescue.Ghost() && !character->state.dead && !admin.flying && character->part &&
            static_cast<CharacterPart*>(character->part)->flags.onGround)
        {
            lastGround={pos.x,pos.y,pos.z};
            groundAt=now;
        }
        auto result=rescue.Tick(connected && !character->state.dead && !deaths.Pending(),now);
        if (result!=BossRescue::None)
        {
            if (result==BossRescue::Revived && !character->link) ReturnToPartner(player,now);
            const char* why=result==BossRescue::Revived ? "revived" :
                            result==BossRescue::BothDown ? "both down" : "expired";
            Native::Log("coop: ghost %s lives=%u",why,gc->progress.counts.lives);
            Record("Boss | resgate=%s vidas=%u",why,gc->progress.counts.lives);
        }
        bool shared=connected && deaths.Pending();
        if (!character->state.dead && (rescue.failed || shared) && gc->NextState()==GameController::NoState)
        {
            // Contact assumes a vehicle's other agent is a character.
            // Never pass it a board or another non-character passenger.
            auto* ride=character->vehicle;
            if (ride && (!ride->other || !CallVirtual<u32>(ride->other,ride->other->vtable,Agent::IsCharacterSlot)))
                return;
            // Use the normal instant-death path. It owns masks, death
            // animation, infinite lives, game over and the checkpoint.
            admin.SetFlight(false);
            admin.Close();
            ContactMessage hit{};
            ContactMessage::Construct(&hit);
            hit.point=player->place->position;
            hit.point.w=0.f;
            hit.hitKinds=HitGeneric;
            hit.damage=100;
            protectRetry=rescue.failed || rescue.Compatible(now);
            forceBossDeath=true;
            character->Contact(&hit,nullptr,0);
            forceBossDeath=false;
        }
        if (character->state.dead && deaths.Died())
        {
            if (finish.waiting) Native::Log("coop: boss finish cancelled (shared death)");
            finish.Bind(deaths.peer,deaths.visit,deaths.target,deaths.losses);
            rescue.Bind(deaths.peer,deaths.visit,deaths.target,deaths.losses);
            groundAt=0;
            const char* source=shared ? "parceiro" : "local";
            Record("Boss | morte=%s tentativa=%u",source,deaths.losses);
            Native::Log("coop: boss death %s attempt=%u",source,deaths.losses);
        }
    }
    auto outcome=finish.Tick(connected,now);
    if (outcome!=BossFinish::None)
    {
        const char* reason=outcome==BossFinish::Together ? "dupla venceu" : "parceiro desconectado";
        auto delay=static_cast<unsigned long long>(now-finish.began);
        Record("Boss | %s | espera final=%llu ms",reason,delay);
        Native::Log("coop: boss finish released (%s) after %llu ms",reason,delay);
    }
    if (connected)
    {
        link.SendDeaths(now);
        link.SendRescue(now);
        link.SendFinish(now);
    }
}

static void SessionFrame(InstanceContext* player,bool playing,bool connected,uint64_t now)
{
    auto& hud=sessionHud;
    auto& mine=hud.mine.data;
    auto* gc=G_GameController;
    hud.visible=(room || enabled) && gc && playing && player;
    hud.paired=connected;
    // Use the same authenticated barrier as the bottom hint. No new packets.
    const auto& sync=link.sync;
    bool fresh=hud.visible && connected && sync.peer==link.rx.current.h.session &&
               sync.Active(now) && now-sync.seen<1500;
    hud.mine.waiting=fresh && introPending && sync.MissingAtScene();
    hud.other.waiting=fresh && sync.remote.waiting &&
                      !(sync.scene.arena==sync.remote.scene.arena &&
                        (sync.scene.waiting || sync.lockedEcho==sync.remote.scene.visit));
    if (TraceBattle())
    {
        static int previous=0;
        int waiting=hud.mine.waiting+2*hud.other.waiting;
        if (waiting!=previous) Native::Log("coop test: waiting bubbles local=%d peer=%d",
                                          int(hud.mine.waiting),int(hud.other.waiting));
        previous=waiting;
    }
    const auto& rescue=link.sync.field.peer ? link.sync.field : link.rescue;
    hud.reviveMs=connected && !rescue.Ghost() && !rescue.failed && rescue.PartnerDown(now)
        ? rescue.TimeLeft(now) : 0;
    if (hud.visible)
    {
        // Match Oleg's panel: the internal count includes the current life.
        U count=gc->progress.counts.lives;
        mine.lives=count ? std::min(99u,count-1) : 0;
        mine.icon=LocalIcon();
        if (g_PlayerCharacter && g_PlayerCharacter->instance==player)
        {
            bool dead=g_PlayerCharacter->state.dead;
            if (dead && mine.status!=SessionInfo::Dead) mine.died=U(std::time(nullptr));
            mine.status=dead ? SessionInfo::Dead : rescue.Ghost() ? SessionInfo::Ghost : SessionInfo::Playing;
        }
    }
    if (enabled && link.rx.current.h.session) link.SendHud(mine,now);
    if (!connected) return;
    if (!admin.Open() && !chat.editing && hud.Welcome(link.rx.current.h.session,now))
    {
        sessionSounds.join.Play();
        if (TraceBattle()) Native::Log("coop test: welcome sound queued");
    }
    hud.other.name=partnerTag.name;
    if (link.hud.Fresh(link.rx.current.h.session,now)) hud.other.data=link.hud.remote;
    else
    {
        // Older versions still send skins and poses, but never a life count.
        hud.other.data={};
        const auto& h=link.rx.current.h;
        U skin=link.PeerSkin();
        hud.other.data.icon=skin ? skin : h.model==84 ? 2u : h.model==347 ? 3u : 1u;
    }
    if (TraceBattle() && hud.visible)
    {
        static SessionInfo::State last{},other{};
        if (last!=mine || other!=hud.other.data)
        {
            last=mine;
            other=hud.other.data;
            Native::Log("coop test: HUD local %u/%u/%u/%u peer %u/%u/%u/%u",
                last.icon,last.lives,last.status,last.died,other.icon,other.lives,other.status,other.died);
        }
    }
}

void Frame(InstanceContext* player, const char* name, bool playing)
{
    if (!initialized) Start();
    if (!playing) partnerTag.visible = false;
    if (G_GameController && G_GameController->State()!=GameController::StateWatching &&
        G_GameController->State()!=GameController::StatePaused)
        link.sync.watching=0;
    if (room) CheckHost();
    if (G_GameController && (G_GameController->State()==GameController::StateLoadingLevel ||
        G_GameController->State()==GameController::StateLoadingTitle || G_GameController->State()==GameController::StateTitle))
    {
        link.boss.Leave();
        cortex=robot={};
        link.intro.Leave();
        link.sync.LeaveScene();
        link.circle.Clear();
        introPending=false;
        bossIntroArea=0;
    }
    AdminFrame(player,name,playing && !introPending && !link.sync.field.Ghost() && !link.rescue.Ghost() && !link.boss.waiting && !link.finish.waiting,uint64_t(MotionTime()));
    static bool wasEditing;
    if (chat.editing != wasEditing)
    {
        wasEditing = chat.editing;
        Record("Chat | %s | %s",wasEditing ? "aberto" : "fechado",chat.connected ? "online" : "local");
    }
    if (!enabled)
    {
        // An open host room has a launcher mapping before it has a UDP peer.
        VoteFrame(uint64_t(MotionTime()));
        SessionFrame(player,playing,false,uint64_t(MotionTime()));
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
        for (auto& input:crystalInputs) input={};
        nitroWaveUntil=0;
        outgoing.Clear();
        local.h.count = 0;
        localCompanion.h.count=0;
        capturedCompanion=nullptr;
        companionPlayback.Clear();
    }
    else if (local.h.count && (admin.flying || now-lastPose > 100) && player && player->place)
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
        // When the companion is culled, keep moving its last skeleton with
        // the current game actor. Never reuse a pose from another area.
        auto* other=capturedCompanion;
        if (controlled && other && InstanceLive(other) && other->id==companionId && other->place &&
            other->chunk==controlled->chunk && !other->flags.released && CompanionActor(other))
        {
            RotateAndTranslate(other->place);
            SetRoot(localCompanion.h.root,other->place->matrix);
            // Encode the offset from this exact player sample. Even if a
            // secondary fragment is lost the board stays under its rider.
            for (int i=0;i<3;++i)
                localCompanion.h.root.m[3][i]-=local.h.root.m[3][i];
        }
        else
        {
            capturedCompanion=nullptr;
            localCompanion.h.count=0;
        }
        bool failed = !link.Send(local,localCompanion.h.count ? &localCompanion : nullptr);
        if (failed != sendError) Record("%s", failed ? "Falha ao enviar UDP" : "Envio UDP recuperado");
        sendError = failed;
        link.SendPosition(local.h,now);
        if (!failed && local.h.count) ++stats.sent;
    }
    const Header before = link.rx.current.h;
    uint64_t interval = now - link.rx.seen;
    bool recent = interval < 1500;
    bool changed = link.Poll(now,&chat);
    const Header& peer = link.rx.current.h;
    // Losing one of the four animation fragments is not a disconnect.
    bool connected=link.Online(now);
    chat.Update(now,peer.session,connected,playing);
    if (G_GameController && G_GameController->State()==GameController::StateRestarting && link.circle.Active())
        link.circle.Clear();
    CircleFrame(area,controlled,connected,now);
    auto introResult=link.intro.Tick(peer.session,connected,now,true);
    if (introResult!=BossGate::None)
    {
        const char* reason=introResult==BossGate::Together ? "dupla pronta" : "parceiro desconectado";
        auto delay=static_cast<unsigned long long>(now-link.intro.began);
        Record("Boss | cena liberada | %s | espera=%llu ms",reason,delay);
        Native::Log("coop: intro released (%s) after %llu ms",reason,delay);
    }
    auto result=link.boss.Tick(peer.session,connected,now);
    if (result!=BossGate::None)
    {
        const char* reason=result==BossGate::Together ? "dupla pronta" : "parceiro desconectado";
        Record("Boss | %s | espera=%llu ms",reason,static_cast<unsigned long long>(now-link.boss.began));
        Native::Log("coop: boss released (%s) after %llu ms",reason,static_cast<unsigned long long>(now-link.boss.began));
    }
    if (connected) link.SendBoss(now);
    FieldFrame(player,playing,connected,area,now);
    VoteFrame(now);
    BossDeathFrame(player,playing,connected,now);
    CortexFrame(player,playing,connected,now);
    ArenaFrame(player,playing,connected,now);
    SessionFrame(player,playing,connected,now);
    if (connected)
    {
        link.SendSkin(admin.skin,now);
        if (area && peer.model==84 && peer.count==50) CortexModel(true);
        if (area && peer.count && link.PeerSkin()) Skins::Get(link.PeerSkin(),true);
    }
    if (auto* line = chat.Due()) link.SendChat(Chat::Message,line->id,line->text);
    bool same=connected && area && area==peer.area &&
              (changed || interval<1500 || (link.rx.positionAt && now-link.rx.positionAt<1500 &&
                                           link.rx.position.area==area));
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
        companionPlayback.Clear();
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
    // Position-only updates are visual. Never replay pickups, sounds,
    // crate events or pose timestamps from the previous complete frame.
    if (area && !changed && connected && peer.count && interval>=100 &&
        link.rx.positionAt && now-link.rx.positionAt<400 &&
        Newer(link.rx.positionSeq,peer.sequence) &&
        (display.h.session!=peer.session || Newer(link.rx.positionSeq,display.h.sequence)) &&
        link.rx.position.area==peer.area && link.rx.position.model==peer.model &&
        link.rx.position.count==peer.count)
    {
        Pose sample=link.rx.current;
        sample.h.root=link.rx.position.root;
        sample.h.sequence=link.rx.positionSeq;
        playback.Push(sample,ms);
        lastDisplay=now;
    }
    UpdateCompanion(playback.Latest().h,paused,ms,now);
    if (!same || !together || !recent || before.session != peer.session)
    {
        crateStream.Reset();
        for (auto& input:crystalInputs) input={};
        nitroWaveUntil=0;
    }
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
               !peer.count ? "Parceiro sem pose" :
               now-link.rx.seen>500 && now-lastDisplay<400 ? "Animacao parcial, posicao ativa" :
               now-link.rx.seen>500 ? "Atraso na rede" :
               !lastDraw || now-lastDraw > 250 ? "Sem desenho recente" :
               now-lastPose > 250 ? "Sem captura local recente" : "Dupla online");
    static const char* watching[]={"COOP  |  Assistindo ao parceiro", "COOP  |  Voltando em 1 s",
        "COOP  |  Voltando em 2 s","COOP  |  Voltando em 3 s","COOP  |  Voltando em 4 s","COOP  |  Voltando em 5 s"};
    status = link.sync.field.Ghost() ? watching[std::min(5u,(link.sync.field.TimeLeft(now)+999)/1000)] :
             link.sync.scene.waiting ? nullptr :
             link.rescue.Ghost() || link.rescue.PartnerDown(now) ? nullptr :
             link.circle.Active() || link.intro.waiting ? nullptr :
             link.circle.remote.arena && !link.circle.local.arena && now-link.circle.seen<900 ?
                 "BOSS  |  Parceiro na entrada" :
             link.intro.peer==peer.session && peer.session && !link.intro.arena && link.intro.remote.arena &&
                 now-link.intro.seen<1500 ? "BOSS  |  Parceiro na entrada" :
             link.finish.waiting ? "BOSS  |  Vitoria! Aguardando o parceiro (1/2)" :
             link.finish.remote.won && link.finish.remote.won!=link.finish.won &&
                 now-link.finish.seen<1500 ? "BOSS  |  O parceiro venceu e esta esperando" :
             link.boss.waiting ? "BOSS  |  Aguardando o parceiro (1/2)" :
             link.boss.peer==peer.session && peer.session && !link.boss.arena && link.boss.remote.arena &&
                 now-link.boss.seen<1500 ? "BOSS  |  Parceiro na arena" :
             paused ? "COOP  |  Parceiro em pausa" :
             playback.Latest().h.count && now-lastDisplay > 500 ? "COOP  |  Sincronizando" :
             !connected ? "COOP  |  Aguardando parceiro" :
             !same && area && lastDraw && now-lastDraw < 500 ? "COOP  |  Area vizinha" :
             !same ? "COOP  |  Conectado, em outra area ou pausa" :
             link.sync.Active(now) ? "COOP  |  Modo sincronizado" :
             lastDraw && now-lastDraw < 500 ? "COOP  |  Dupla online" : "COOP  |  Mesma area";
}

void PlayerSound(InstanceContext* instance, unsigned id, unsigned group, float volume, float pitch, int last)
{
    if (!enabled || !together || !instance || !controlled || last != -1) return;
    if (WormEffect(id))
    {
        // The PAL script uses group 3 on the spring, not the player's effects group.
        // Other actors also use 0x27. Never relay their sounds or an idle worm.
        if (group != MovieGroup || !InstanceLive(controlled) || instance->chunk != controlled->chunk || !instance->place || !controlled->place) return;
        auto* node = static_cast<AgentNode*>(GetGameNode(&instance->nodes,NodeCreature));
        if (!node || !node->agent || node->agent->objectId != WormObject) return;
        const auto& p = controlled->place->position;
        const auto& q = instance->place->position;
        if (std::abs(p.x-q.x)>2.f || std::abs(p.z-q.z)>2.f || std::abs(p.y-q.y)>4.f) return;
    }
    else if (instance != controlled || group != EffectsGroup) return;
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
    if (!enabled || !controlled || !instance || !ogi || !g_PlayerInstance || g_PlayerInstance->object != controlled ||
        (instance!=controlled && (ogi->id!=84 || ogi->jointCount!=50)) ||
        !instance->chunk || !instance->chunk->name.string || Area(instance->chunk->name.string) != local.h.area ||
        !instance->place || !ogi->jointCount || !joints.start || joints.frame + 1 < g_RenderedFrames ||
        joints.end != joints.start + ogi->jointCount)
        return;
    static_assert(sizeof(Matrix4x4) == sizeof(Transform));
    const auto& world = instance->place->matrix;
    const U count = ogi->jointCount;
    uint64_t now = static_cast<uint64_t>(MotionTime());
    bool secondary=instance!=controlled;
    if (secondary)
    {
        if (!CompanionActor(instance)) return;
        if (checking && !localCompanion.h.count) Native::Log("coop: captured paired Cortex");
        capturedCompanion=instance;
        companionId=instance->id;
    }
    else
    {
        if (!lastPose) Native::Log("coop: local model %u, %u joints", ogi->id, count);
        lastPose = now;
    }
    Pose& pose=secondary ? localCompanion : local;
    pose.h.area=local.h.area;
    pose.h.count = count;
    pose.h.model = ogi->id;
    SetRoot(pose.h.root, world);
    std::memcpy(pose.joints, joints.start, count * sizeof(Matrix4x4));
    // Only the affine part is significant. Some animation paths leave the fourth column unused.
    auto affine = [](Transform& transform) {
        for (int i=0; i<4; ++i) transform.m[i][3] = i == 3 ? 1.f : 0.f;
    };
    for (U i=0; i<count; ++i) affine(pose.joints[i]);
}

bool DrawLocalSkin(InstanceContext* instance,GameOGI* ogi,const Matrix4x4* world,const JointMatrices& pose,
                   const ChunkLights* lights,u32 mode)
{
    // Capture still ran above this draw call, so the peer keeps seeing the host.
    if (FirstPerson(instance) || ((link.rescue.Ghost() || link.sync.field.Ghost()) && instance==controlled)) return true;
    return admin.skin && (enabled || room) && instance && g_PlayerInstance &&
           g_PlayerInstance->object==instance && Skins::Draw(admin.skin,ogi,world,pose,lights,mode);
}

static bool DrawRemotePose(ChunkData* chunk,GameOGI* ogi,const Pose& display,const Transform* parent,uint64_t now)
{
    Matrix4x4 root, placed;
    std::memcpy(&root, &display.h.root, sizeof root);
    if (parent)
        for (int i=0;i<3;++i) root.m[3][i]+=parent->m[3][i];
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
        return false;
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
    if (parent || !Skins::Draw(link.PeerSkin(),ogi,&placed,copy,&blue,2,true))
        DrawOgi(ogi, &placed, &copy, &neutral, &blue, 2);
    if (!parent)
    {
        if (ringView.visible)
            RingOcclusion(1,placed.m[3][0],placed.m[3][1],placed.m[3][2]);
        ProjectTag(partnerTag,placed,display);
    }
    g_DrawnChunk=previous;
    return true;
}

static void ProjectBossRing()
{
    ringView={};
    const auto& circle=link.circle;
    if (!enabled || !controlled || !controlled->chunk || !controlled->chunk->name.string ||
        !g_RenderView || introPending) return;
    auto now=uint64_t(MotionTime());
    U area=Area(controlled->chunk->name.string);
    if (circle.done || (area==link.boss.arena && link.rescue.TimeLeft(now))) return;
    bool active=circle.Active() && area==circle.local.arena;
    bool remote=area==circle.remote.arena && now-circle.seen<800;
    // Show the destination on the approach, before the first arrival.
    static const U party=Area("levels/earth/hub/bossarea");
    if (!active && !remote)
    {
        if (area!=party || !controlled->place || !circle.peer || now-circle.seen>1500 ||
            link.intro.arena || link.boss.arena) return;
        auto p=controlled->place->position;
        if (p.z<.5f || p.z>18.f || std::abs(p.x-PartyCenter.x)>10.f) return;
    }
    auto center=active ? circle.local.center : remote ? circle.remote.center : PartyCenter;
    const auto& m=controlled->chunk->drawMatrix.m;
    const auto& clip=g_RenderView->toClip.m;
    for (int k=0;k<3;++k)
    {
        int col=k==2 ? 3 : k;
        float t[4]{};
        for (int i=0;i<4;++i)
            for (int j=0;j<4;++j) t[i]+=m[i][j]*clip[j][col];
        ringView.axis[0][k]=center.x*t[0]+(center.y+.055f)*t[1]+center.z*t[2]+t[3];
        ringView.axis[1][k]=BossCircle::Radius*t[0];
        ringView.axis[2][k]=BossCircle::Radius*t[2];
    }
    if (controlled->place)
    {
        auto p=controlled->place->position;
        auto coord=[&](int col) { return p.x*m[0][col]+p.y*m[1][col]+p.z*m[2][col]+m[3][col]; };
        RingOcclusion(0,coord(0),coord(1),coord(2));
    }
    ringView.inside=active && circle.local.ticket;
    ringView.count=unsigned(ringView.inside)+unsigned(remote && circle.remote.ticket);
    ringView.aspect=g_WidescreenTv ? NativeFixes::WideTvAspect() : 4.f/3.f;
    ringView.phase=float(now%4000)*.00157079633f;
    ringView.visible=ringView.axis[0][2]<55.f;
}

void DrawPartner()
{
    ProjectBossRing();
    localWaitTag.visible=false;
    if (sessionHud.mine.waiting && local.h.count && controlled && controlled->chunk &&
        controlled->place && InstanceLive(controlled) && !FirstPerson(controlled))
    {
        Matrix4x4 placed;
        Platform::Math::MultiplyByParent(&controlled->place->matrix,&controlled->chunk->drawMatrix,&placed);
        ProjectTag(localWaitTag,placed,local);
    }
    partnerTag.visible = false;
    if (link.rescue.PartnerDown(uint64_t(MotionTime())) || link.sync.field.PartnerDown(uint64_t(MotionTime()))) return;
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
    if (!ogi && display.h.model==84 && display.h.count==50) ogi=CortexModel(false);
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

    if (!DrawRemotePose(chunk,ogi,display,nullptr,now)) return;
    const auto& extra=companionPlayback.Latest().h;
    // The embedded Cortex replaces the separate companion for this pose.
    // Keep receiving the latter so it can resume on the first non-spin frame.
    bool drawn=Skins::LinkedSpin(ogi);
    if (!drawn && extra.count && extra.session==display.h.session && extra.area==display.h.area)
    {
        if (auto* model=CortexModel(false))
            drawn=DrawRemotePose(chunk,model,companionPlayback.At(ms,companionScratch),&display.h.root,now);
    }
    static bool hadCompanion=false;
    if (drawn!=hadCompanion)
    {
        Record("Cortex do parceiro | visivel=%d",drawn);
        if (std::getenv("TWIN_SWEEP_LEVEL")) Native::Log("coop: drew paired Cortex=%d",drawn);
        hadCompanion=drawn;
    }
    ++stats.drawn;
    if (&display == &interpolated) ++stats.blended;
    const auto& root=display.h.root;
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
