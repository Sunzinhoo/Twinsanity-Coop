#pragma once
struct InstanceContext;

namespace Coop
{
// PAL model slots selected by the original crate scripts.
constexpr unsigned NitroCrate = 4, TntCrate = 5;
constexpr unsigned DetonatorCrate = 802, SpinDetonator = 8, PressDetonator = 9;
constexpr unsigned WoodBurst = 7, Blast = 4, FuseThree = 8, FuseTwo = 9, FuseOne = 10;
// Reserved interactions, never raw script IDs from the wire.
constexpr unsigned SpinCode = 0xffd0, WormCode = 0xffd1, PlantCode = 0xffd2;
constexpr unsigned CrystalCode = 0xffd3;
constexpr unsigned NitroSwitch = 18, NitroSwitchCode = 0xffd4;
constexpr unsigned NoteCode = 0xffd5, CrystalSound = 0x22e;
bool RemoteCrystalNote(InstanceContext* item, float pitch);
bool CrystalHit(InstanceContext* item, bool local);
// Three fuse stages. The final explosion uses the ordinary TNT key.
constexpr unsigned FuseCode = 0xffe0;
void CrateAnimation(InstanceContext* item, unsigned slot, unsigned animation);
}
