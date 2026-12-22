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
void SceneFinished();
namespace BossScreen { enum Stage { Hidden, Entrance, Reconnecting, Combat }; }
BossScreen::Stage BossWaitScreen();
unsigned ScenePartnersMissing();
struct SkipPrompt
{
    // Shared normalized layout for OLEG text and the native HUD portraits.
    static constexpr float Right=.967f, Y=.959f, SlotHeight=.074f;
    float TextRight(float aspect) const { return Right-(count*SlotHeight+.007f)/aspect; }
    unsigned count=0,icon[2]{},accepted[2]{};
};
SkipPrompt ScenePrompt();
void PressSkip();
bool SkipScene();
bool BossWaiting();
bool Fly(InstanceContext* player, float seconds);
void Fruit(int amount);
void CrateBroken(InstanceContext* instance);
void PlayerSound(InstanceContext* instance, unsigned id, unsigned group, float volume, float pitch, int last);
void Capture(InstanceContext* instance, const GameOGI* ogi, const JointMatrices& joints);
void DrawPartner();
const char* Status();
}
