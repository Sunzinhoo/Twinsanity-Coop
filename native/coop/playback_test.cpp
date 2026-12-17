#include "Playback.h"
#include <cassert>
#include <cstdio>

using namespace Coop;

static Transform Rotation(float angle, float x=0)
{
    Transform out{};
    out.m[0][0]=out.m[1][1]=std::cos(angle);
    out.m[0][1]=std::sin(angle);
    out.m[1][0]=-out.m[0][1];
    out.m[2][2]=out.m[3][3]=1;
    out.m[3][0]=x;
    return out;
}

int main()
{
    for (int fps : {30,50,60,120,144,240})
    {
        SendClock clock;
        int sent=0;
        for (int frame=0; frame<fps*10; ++frame)
            sent+=clock.Due(500000.0+frame*1000.0/fps,true);
        assert(sent==std::min(fps,60)*10);
        assert(clock.Due(512000,true) && !clock.Due(512001,true));
        assert(clock.Due(512002,false) && !clock.Due(512200,false) && clock.Due(512201,true));
    }
    Transform mid;
    constexpr float pi=3.14159265f;
    Motion::Blend(Rotation(0),Rotation(pi,2),.5f,mid);
    assert(std::abs(mid.m[0][0])<.0001f && std::abs(mid.m[0][1])>.9999f && mid.m[3][0]==1);
    Motion::Blend(Rotation(pi-.2f),Rotation(-pi+.2f),.5f,mid);
    assert(mid.m[0][0]<-.9999f);
    auto flat=Rotation(0);
    flat.m[2][2]=0;
    Motion::Blend(flat,Rotation(1),.4f,mid);
    assert(mid.Valid(false) && mid.m[2][2]==0);
    Pose frame{}, scratch{};
    frame.h={Magic,1,0,25,0,0,51,0};
    for (int hz : {20,30,60})
    {
        PosePlayback track;
        float previous=-1;
        int updates=0;
        for (int tick=0; tick<180; ++tick)
        {
            double now=40000+tick*PosePeriod;
            if (tick%(60/hz)==0)
            {
                ++frame.h.sequence;
                frame.h.root=Rotation(.015f*tick,.01f*tick);
                for (U j=0;j<51;++j) frame.joints[j]=Rotation(.03f*tick,.02f*tick);
                track.Push(frame,now);
            }
            const Pose& rendered=track.At(now,scratch);
            float x=rendered.joints[50].m[3][0];
            assert(x>=previous && x<=frame.joints[50].m[3][0]+.0001f);
            assert(std::abs(x-2*rendered.h.root.m[3][0])<.0001f);
            if (tick>=60 && x>previous) ++updates;
            previous=x;
        }
        std::printf("source %d Hz -> %d distinct motion steps / 120 draws at 60 Hz\n",hz,updates);
        assert(updates==120);
        assert(&track.At(50000,scratch)==&track.Latest());
        track.Freeze();
        assert(&track.At(42990,scratch)==&track.Latest());
        auto snap=[&](double time) {
            frame.h.sequence++;
            track.Push(frame,time);
            assert(track.At(time,scratch).h.sequence==frame.h.sequence);
        };
        frame.h.root.m[3][0]+=10;
        snap(43000);
        frame.h.model++;
        snap(43015);
        frame.h.count=1;
        snap(43030);
        frame.h.area++;
        snap(43045);
        frame.h.session++;
        snap(43060);
        frame.h.count=51;
        snap(43075);
        snap(43500);
        track.Clear();
        assert(!track.Latest().h.count);
    }
    std::puts("PASS: deadlines, rotation, skeleton, pause, teleport, model, area, session, gap");
}
