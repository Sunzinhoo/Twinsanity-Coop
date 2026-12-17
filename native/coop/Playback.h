#pragma once
#include "../../src/platform/native/coop_link.h"
#include <chrono>

namespace Coop
{
constexpr double PosePeriod = 1000.0 / 60.0;

inline double MotionTime()
{
    using namespace std::chrono;
    return duration<double, std::milli>(steady_clock::now().time_since_epoch()).count();
}

// Accumulate deadlines, not rounded frame durations. Never burst after a stall.
struct SendClock
{
    double next = 0;
    bool active = false;
    bool Due(double now, bool playing)
    {
        double period = playing ? PosePeriod : 250.0;
        if (active != playing || now >= next + period) next = now;
        active = playing;
        if (now + .5 < next) return false;
        next += period;
        return true;
    }
};

namespace Motion
{
struct Quat { float x,y,z,w; };
struct Basis { Quat q; float scale[3]; };

// Extract orientation separately from scale. Directly blending matrix entries
// collapses an arm (or the whole mesh) when its orientation turns 180 degrees.
inline bool Decompose(const Transform& src, Basis& out)
{
    float m[3][3];
    for (int r=0; r<3; ++r)
    {
        const float* v = src.m[r];
        float s = std::sqrt(v[0]*v[0]+v[1]*v[1]+v[2]*v[2]);
        if (s < .00001f) return false;
        out.scale[r] = s;
        for (int c=0; c<3; ++c) m[r][c] = v[c]/s;
    }
    float det = m[0][0]*(m[1][1]*m[2][2]-m[1][2]*m[2][1])
              + m[0][1]*(m[1][2]*m[2][0]-m[1][0]*m[2][2])
              + m[0][2]*(m[1][0]*m[2][1]-m[1][1]*m[2][0]);
    if (std::abs(det) < .999f) return false; // Keep authored shear or degenerate axes intact.
    if (det < 0)
    {
        out.scale[2] *= -1;
        for (float& v : m[2]) v = -v;
    }
    float trace = m[0][0]+m[1][1]+m[2][2];
    if (trace > 0)
    {
        float s = 2.f*std::sqrt(1.f+trace);
        out.q = {(m[2][1]-m[1][2])/s,(m[0][2]-m[2][0])/s,(m[1][0]-m[0][1])/s,.25f*s};
    }
    else
    {
        int i = m[1][1]>m[0][0] ? 1 : 0;
        if (m[2][2]>m[i][i]) i=2;
        int j=(i+1)%3, k=(i+2)%3;
        float s = 2.f*std::sqrt(1.f+m[i][i]-m[j][j]-m[k][k]);
        float q[3];
        q[i]=.25f*s;
        q[j]=(m[i][j]+m[j][i])/s;
        q[k]=(m[i][k]+m[k][i])/s;
        out.q = {q[0],q[1],q[2],(m[k][j]-m[j][k])/s};
    }
    return true;
}

inline void Blend(const Transform& a, const Transform& b, float t, Transform& out)
{
    out = t < .5f ? a : b;
    for (int i=0; i<3; ++i) out.m[3][i] = std::lerp(a.m[3][i], b.m[3][i], t);
    Basis from, to;
    if (!Decompose(a,from) || !Decompose(b,to) || from.scale[2]*to.scale[2]<0) return;
    // Normalized quaternion interpolation on the short arc.
    auto p=from.q, q=to.q;
    float u = p.x*q.x+p.y*q.y+p.z*q.z+p.w*q.w < 0 ? -t : t;
    float x=(1-t)*p.x+u*q.x, y=(1-t)*p.y+u*q.y, z=(1-t)*p.z+u*q.z, w=(1-t)*p.w+u*q.w;
    float k=2.f/(x*x+y*y+z*z+w*w);
    float rot[3][3] = {
        {1-k*(y*y+z*z), k*(x*y-z*w), k*(x*z+y*w)},
        {k*(x*y+z*w), 1-k*(x*x+z*z), k*(y*z-x*w)},
        {k*(x*z-y*w), k*(y*z+x*w), 1-k*(x*x+y*y)}
    };
    for (int r=0; r<3; ++r)
    {
        float s = std::lerp(from.scale[r],to.scale[r],t);
        for (int c=0; c<3; ++c) out.m[r][c] = rot[r][c]*s;
    }
}
}

// A short playout buffer for visuals only. Network liveness and pickups use
// the newest complete packet immediately. No prediction across missing poses.
class PosePlayback
{
    struct Sample { double time; Pose pose; };
    static constexpr U Size = 8;
    Sample frames[Size]{};
    U head=0, used=0;
    double arrival=0, period=PosePeriod;
    const Sample& Back(U n) const { return frames[(head+Size-n)%Size]; }
public:
    const Pose& Latest() const { return frames[head].pose; }
    double Delay() const { return std::clamp(period+8., 2*PosePeriod, 65.); }
    void Clear() { used=0; frames[head].pose.h.count=0; period=PosePeriod; }
    void Freeze() { used=std::min(used,1u); }
    void Push(const Pose& pose, double now)
    {
        const auto& a=Latest().h;
        const auto& b=pose.h;
        if (!b.count || b.count>=Capacity) { Freeze(); return; }
        float distance2=0;
        for (int i=0; i<3; ++i)
        {
            float d=b.root.m[3][i]-a.root.m[3][i];
            distance2+=d*d;
        }
        double gap=now-arrival, stamp=now;
        if (!used || a.session!=b.session || a.area!=b.area || a.model!=b.model ||
            a.count!=b.count || gap>120 || gap<=0 || distance2>=9)
            Clear();
        else
        {
            // Sequence gaps include frames coalesced by Poll. Softly correct
            // the local clock so alternating early/late packets don't jerk.
            U steps=std::clamp(b.sequence-a.sequence,1u,8u);
            period=std::lerp(period,std::clamp(gap/steps,8.,65.),.12);
            double expected=Back(0).time+steps*period;
            stamp=std::max(Back(0).time+.1, now+std::clamp((expected-now)*.8,-12.,12.));
        }
        arrival=now;
        head=(head+1)%Size;
        used=std::min(used+1,Size);
        auto& entry=frames[head];
        entry.time=stamp;
        entry.pose.h=b;
        std::copy_n(pose.joints,b.count,entry.pose.joints);
    }
    const Pose& At(double now, Pose& scratch) const
    {
        double time=now-Delay();
        if (used<2 || time>=Back(0).time) return Latest();
        for (U i=1; i<used; ++i)
        {
            const auto& a=Back(i);
            if (a.time>time) continue;
            const auto& b=Back(i-1);
            float t=static_cast<float>((time-a.time)/(b.time-a.time));
            scratch.h=b.pose.h;
            Motion::Blend(a.pose.h.root,b.pose.h.root,t,scratch.h.root);
            for (U j=0; j<scratch.h.count; ++j)
                Motion::Blend(a.pose.joints[j],b.pose.joints[j],t,scratch.joints[j]);
            return scratch;
        }
        return Back(used-1).pose;
    }
};
}
