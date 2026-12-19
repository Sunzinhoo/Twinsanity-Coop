#pragma once
namespace Coop
{
// Homogeneous coordinates of the centre and two radius vectors. They are
// copied into the frame so the presenter never reads live world data.
struct BossRingView
{
    float axis[3][3]{};
    float actor[2][4]{};
    float phase=0,aspect=16.f/9.f;
    unsigned count=0;
    bool visible=false,inside=false;
};
inline BossRingView ringView;
}
