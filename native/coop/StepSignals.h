#pragma once
struct InstanceContext;

namespace Coop
{
void PlayerStep(InstanceContext* instance, unsigned surface, unsigned contact,
                float x, float z, float volume, float pitch, bool audible);
}
