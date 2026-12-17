#pragma once
struct InstanceContext;

namespace Coop
{
// PAL model slots selected by the original crate scripts.
constexpr unsigned NitroCrate = 4, TntCrate = 5;
constexpr unsigned DetonatorCrate = 802, PressDetonator = 9;
constexpr unsigned WoodBurst = 7, Blast = 4, FuseThree = 8, FuseTwo = 9, FuseOne = 10;
// Three reserved object codes in the existing event stream. The final
// explosion still uses the ordinary TNT key. No wire-supplied resource IDs.
constexpr unsigned FuseCode = 0xffe0;
void CrateAnimation(InstanceContext* item, unsigned slot, unsigned animation);
}
