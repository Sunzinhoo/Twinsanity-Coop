#pragma once

struct InstanceContext;
struct Matrix4x4;
struct BehaviourRunner;
struct GameOGI;
struct JointMatrices;

namespace Coop
{
// Game thread only, except for Status (presenter).
void Frame(InstanceContext* player, const char* chunk, bool playing);
bool DeferBossIntro(const BehaviourRunner* director, int duration);
bool BossIntroPending();
void ResumeBossIntro();
namespace BossScreen { enum Stage { Hidden, Entrance, Reconnecting, Combat }; }
BossScreen::Stage BossWaitScreen();
bool BossWaiting();
bool Fly(InstanceContext* player, float seconds);
void Fruit(int amount);
void CrateBroken(InstanceContext* instance);
void PlayerSound(InstanceContext* instance, unsigned id, unsigned group, float volume, float pitch, int last);
void Capture(InstanceContext* instance, const GameOGI* ogi, const JointMatrices& joints);
void DrawPartner();
const char* Status();
}
