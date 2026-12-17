#pragma once

struct InstanceContext;
struct Matrix4x4;
struct GameOGI;
struct JointMatrices;

namespace Coop
{
// Game thread only, except for Status (presenter).
void Frame(InstanceContext* player, const char* chunk, bool playing);
void Fruit(int amount);
void CrateBroken(InstanceContext* instance);
void PlayerSound(InstanceContext* instance, unsigned id, unsigned group, float volume, float pitch, int last);
void Capture(InstanceContext* instance, const GameOGI* ogi, const JointMatrices& joints);
void DrawPartner();
const char* Status();
}
