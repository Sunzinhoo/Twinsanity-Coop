#pragma once
#include "game/graphicstables.h"
#include "game/stream.h"
#include "game/chunkfiles.h"
#include <vector>

namespace NativeFixes {
bool ReadCoopModel(const char*, const u32 (*)[2], size_t, std::vector<std::vector<u8>>&);
}

namespace Coop
{
namespace Skins
{
// PAL section/item IDs, in loading order. No model, texture or animation bytes
// are stored here. Refuse a different layout before calling the game's readers.
constexpr u32 crash[][2] = {
    {0,192239452u},{0,4122026711u},{0,4127028886u},{1,1040556074u},{1,2074545292u},
    {1,2554913096u},{1,4000268187u},{4,801810604u},{5,2696935364u},{10,0u}
};
constexpr u32 cortex[][2] = {
    {0,2061780091u},{0,3133370426u},{1,194638686u},{1,463967106u},{1,1875535734u},
    {2,617289694u},{2,767169118u},{3,1969651928u},{3,2089350390u},{4,2419677218u},
    {5,3127578778u},{10,84u}
};
constexpr u32 nina[][2] = {
    {0,1531644540u},{0,1924471622u},{0,2061780091u},{0,2288724956u},{1,121058386u},
    {1,227785446u},{1,708153250u},{1,2097814269u},{1,2472445560u},{1,2847481932u},
    {2,766661616u},{2,922611366u},{2,1215867580u},{3,1589002478u},{3,1744952228u},
    {3,3583042050u},{4,2337926254u},{10,347u}
};
struct Asset
{
    const u32 (*parts)[2];
    size_t count;
    uint64_t fingerprint;
    u32 id, joints;
    GameOGI model{};
    bool loaded=false, failed=false;
};
Asset assets[] = {
    {crash,std::size(crash),0x52282461654fa275ULL,0,51},
    {cortex,std::size(cortex),0xea9c8861339c6956ULL,84,50},
    {nina,std::size(nina),0xc2016159f9902df7ULL,347,47}
};
int Index(u32 id, u32 joints)
{
    for (int i=0;i<3;++i)
        if (assets[i].id==id && assets[i].joints==joints) return i+1;
    return 0;
}
template<class Kind>
void ReadPart(GraphicsTable<Kind>& table,u32 id,std::vector<u8>& bytes)
{
    bool created=false;
    GraphicsResourceReader<Kind> reader{};
    reader.item=table.Acquire(&id,&created);
    reader.table=&table;
    if (created) reader.Read(bytes.data(),u32(bytes.size()),nullptr);
}

template<class Fn> void Visit(u32 kind,Fn fn)
{
    switch (kind)
    {
        case 0: fn(g_TextureTable); break;
        case 1: fn(g_MaterialTable); break;
        case 2: fn(g_ModelTable); break;
        case 3: fn(g_RigidModelTable); break;
        case 4: fn(g_SkinTable); break;
        case 5: fn(g_BlendSkinTable); break;
    }
}

bool Load(Asset& asset)
{
    const char* path=asset.id==0 ? "levels/earth/hub/beach.rm2" : "levels/school/rooftop/roof01.rm2";
    std::vector<std::vector<u8>> data;
    if (!NativeFixes::ReadCoopModel(path,asset.parts,asset.count,data)) return false;
    uint64_t hash=14695981039346656037ULL;
    for (const auto& part : data) for (u8 value : part) hash=(hash^value)*1099511628211ULL;
    if (hash!=asset.fingerprint || !g_Rm2Queued) return false;
    for (size_t i=0;i+1<asset.count;++i)
        Visit(asset.parts[i][0],[&](auto& table){ReadPart(table,asset.parts[i][1],data[i]);});
    MemoryStream stream;
    MemoryStream::Construct(&stream,data.back().data(),u32(data.back().size()),0,MemoryStream::FileAlignment);
    InitOGI(&asset.model);
    ReadOgi(&asset.model,&stream);
    asset.model.id=asset.id;
    stream.Destroy(0);
    // ReadOgi now owns the model references. Drop the temporary loader references.
    for (size_t i=asset.count-1;i>0;--i)
        Visit(asset.parts[i-1][0],[&](auto& table){table.Release(&asset.parts[i-1][1]);});
    return true;
}

GameOGI* Get(int choice,bool load=false)
{
    if (choice<1 || choice>3) return nullptr;
    auto& asset=assets[choice-1];
    if (asset.loaded) return &asset.model;
    if (asset.failed || !load) return nullptr;
    asset.loaded=Load(asset);
    asset.failed=!asset.loaded;
    Native::Log("coop: skin %d model %u %s",choice,asset.id,asset.loaded?"ready":"unavailable");
    return asset.loaded ? &asset.model : nullptr;
}

// Work in model space. IDs 6..11 and 13..19 are the paired limb chains.
// Bind-pose arms have very different spreads, especially on Nina. Rotate a
// segment towards the animated source segment, retaining its length and twist.
struct V3
{
    float x,y,z;
    V3 operator-(V3 b) const { return {x-b.x,y-b.y,z-b.z}; }
    V3 operator+(V3 b) const { return {x+b.x,y+b.y,z+b.z}; }
    V3 operator*(float s) const { return {x*s,y*s,z*s}; }
    float Dot(V3 b) const { return x*b.x+y*b.y+z*b.z; }
    V3 Cross(V3 b) const { return {y*b.z-z*b.y,z*b.x-x*b.z,x*b.y-y*b.x}; }
};
V3 Row(const Matrix4x4& m,int i=3) { return {m.m[i][0],m.m[i][1],m.m[i][2]}; }
void SetRow(Matrix4x4& m,int i,V3 v) { m.m[i][0]=v.x; m.m[i][1]=v.y; m.m[i][2]=v.z; }
V3 Vector(const Matrix4x4& m,V3 p) { return Row(m,0)*p.x+Row(m,1)*p.y+Row(m,2)*p.z; }
V3 Point(const Matrix4x4& m,V3 p) { return Vector(m,p)+Row(m); }

void Aim(Matrix4x4& matrix,V3 a,V3 b)
{
    float product=std::sqrt(a.Dot(a)*b.Dot(b));
    if (!(product>1.e-6f)) return;
    float cosine=a.Dot(b)/product;
    if (cosine<0.f) return; // a collapsed or reversed animation track
    V3 axis=a.Cross(b)*(1.f/product);
    for (int r=0;r<3;++r)
    {
        V3 v=Row(matrix,r), cross=axis.Cross(v);
        SetRow(matrix,r,v+cross+axis.Cross(cross)*(1.f/(1.f+cosine)));
    }
}

struct Rig
{
    int byId[26];
    Matrix4x4 bind[64];
    bool Read(const GameOGI* model)
    {
        if (!model->jointCount || model->jointCount>64 || !model->joints || !model->jointMatrices) return false;
        std::fill_n(byId,26,-1);
        for (int i=0;i<model->jointCount;++i)
        {
            auto& joint=model->joints[i];
            if (i && joint.parent>=i) return false;
            if (joint.id<26) byId[joint.id]=i;
            VuInvertRigid(&bind[i],&model->jointMatrices[i]);
        }
        return byId[5]>=0 && bind[byId[5]].m[3][1]>.1f;
    }
};

void Retarget(const GameOGI* src,const GameOGI* dst,const Rig& a,const Rig& b,
              const Matrix4x4* input,Matrix4x4* out)
{
    Matrix4x4 delta[64];
    const float ratio=Row(b.bind[b.byId[5]]).y/Row(a.bind[a.byId[5]]).y;
    for (int i=0;i<dst->jointCount;++i)
    {
        int parent=dst->joints[i].parent, id=dst->joints[i].id;
        int from=i==0 ? 0 : id<26 && id!=20 && id!=21 ? a.byId[id] : -1;
        if (from>=0)
            Platform::Math::MultiplyByParent(&src->jointMatrices[from],&input[from],&delta[i]);
        else
            delta[i]=delta[parent];
        Platform::Math::MultiplyByParent(&b.bind[i],&delta[i],&out[i]);
        if (!i) continue;

        V3 attached=Point(delta[parent],Row(b.bind[i]));
        if (id==5)
        {
            // The pelvis is keyed independently from the root. Its translation
            // contains the stride, jump wind-up, landing and crouch.
            V3 shift=Row(input[from])-Point(delta[0],Row(a.bind[from]));
            shift.y*=ratio;
            attached=attached+shift;
        }
        SetRow(out[i],3,attached);
        int end=(id==6 || id==7 || id==9 || id==10 || id==13 || id==14 || id==17 || id==18) ? id+1 :
                id==8 ? 24 : id==11 ? 25 : -1;
        if (end>=0 && from>=0 && a.byId[end]>=0 && b.byId[end]>=0)
        {
            V3 local=Row(b.bind[b.byId[end]])-Row(b.bind[i]);
            Aim(out[i],Vector(delta[i],local),Row(input[a.byId[end]])-Row(input[from]));
        }
        Platform::Math::MultiplyByParent(&dst->jointMatrices[i],&out[i],&delta[i]);
    }

    // Match the lower foot's clearance rather than forcing both feet onto
    // the floor. The authored height in a jump is preserved.
    auto clearance=[](const Rig& rig,const Matrix4x4* pose) {
        float lowest=100.f;
        for (int id:{8,11,24,25})
        {
            int i=rig.byId[id];
            if (i>=0) lowest=std::min(lowest,Row(pose[i]).y-Row(rig.bind[i]).y);
        }
        return lowest;
    };
    float dy=std::clamp(clearance(a,input)*ratio-clearance(b,out),-.12f,.12f);
    for (int i=0;i<dst->jointCount;++i) out[i].m[3][1]+=dy;
}

float Smooth(float t)
{
    t=std::clamp(t,0.f,1.f);
    return t*t*(3.f-2.f*t);
}

// Interpolate orientations, then place each joint from its parent. Independent
// world-space position lerps shorten the arms halfway through a fast turn.
void MixPose(const GameOGI* model,const Rig& rig,const Matrix4x4* from,Matrix4x4* to,float t)
{
    Matrix4x4 delta[64];
    for (int i=0;i<model->jointCount;++i)
    {
        Transform x,y,result;
        std::memcpy(&x,&from[i],sizeof x);
        std::memcpy(&y,&to[i],sizeof y);
        Motion::Blend(x,y,t,result);
        std::memcpy(&to[i],&result,sizeof result);
        if (i && model->joints[i].id!=5)
            SetRow(to[i],3,Point(delta[model->joints[i].parent],Row(rig.bind[i])));
        Platform::Math::MultiplyByParent(&model->jointMatrices[i],&to[i],&delta[i]);
    }
}

// Spin uses a one-joint model. Use its actual yaw and compression on both
// PCs, separating yaw from the pose so the arms can ease out and back.
void Attack(const GameOGI* dst,const Rig& rig,float compression,Matrix4x4* out)
{
    Matrix4x4 delta[64]{};
    for (int i=0;i<dst->jointCount;++i)
    {
        auto& bone=dst->joints[i];
        auto& offset=delta[i];
        if (i) offset=delta[bone.parent];
        else for (int k=0;k<4;++k) offset.m[k][k]=1.f;
        int id=bone.id;
        if (id==13 || id==17 || id==14 || id==18 || (id>=6 && id<=11))
        {
            float side=(id==13 || id==14 || id<9) ? -1.f : 1.f;
            bool arm=id>=13;
            // Bend knees forward and counter-rotate the ankles to keep the
            // soles level. The two feet are slightly staggered.
            float bend=.16f;
            if (id==13 || id==17) bend=1.24f+.18f*compression;
            if (!arm)
            {
                float crouch=.20f+.38f*compression;
                bend=(id==7 || id==10) ? -2.f*crouch :
                     crouch+((id==6 || id==9) ? .12f : -.12f)*side;
            }
            float c=std::cos(bend),s=std::sin(bend);
            Matrix4x4 rot{};
            rot.m[3][3]=1;
            rot.m[arm?2:0][arm?2:0]=1;
            int k=arm?0:2;
            rot.m[k][k]=rot.m[1][1]=c;
            rot.m[k][1]=s*(arm?side:1.f);
            rot.m[1][k]=-rot.m[k][1];
            Matrix4x4 composed;
            Platform::Math::MultiplyByParent(&rot,&offset,&composed);
            offset=composed;
        }
        Platform::Math::MultiplyByParent(&rig.bind[i],&offset,&out[i]);
        if (i)
        {
            SetRow(out[i],3,Point(delta[bone.parent],Row(rig.bind[i])));
            Platform::Math::MultiplyByParent(&dst->jointMatrices[i],&out[i],&offset);
        }
    }
    float dy=0.f;
    for (int id:{8,11,24,25})
    {
        int i=rig.byId[id];
        if (i>=0) dy=std::min(dy,Row(rig.bind[i]).y-Row(out[i]).y);
    }
    for (int i=0;i<dst->jointCount;++i) out[i].m[3][1]+=dy;
}

struct Transition
{
    Matrix4x4 last[64],start[64];
    u32 lastTick=0,change=0,model=0;
    bool valid=false,spinning=false,mixing=false;
    float angle=0;
    void Apply(const GameOGI* dst,const Rig& rig,bool spin,const Matrix4x4& root,Matrix4x4* out)
    {
        u32 now=G_GameClockController->clocks[CharacterClock].time;
        if (!valid || model!=dst->id || (now-lastTick)*g_SecondsPerClockUnit>.18f)
        {
            mixing=false;
            spinning=spin;
            model=dst->id;
            valid=true;
        }
        if (spin!=spinning)
        {
            std::copy_n(last,dst->jointCount,start);
            spinning=spin;
            mixing=true;
            change=lastTick;
        }
        lastTick=now;
        float elapsed=(now-change)*g_SecondsPerClockUnit;
        if (mixing)
        {
            float t=Smooth(elapsed/(spin ? .095f : .17f));
            if (t<1.f) MixPose(dst,rig,start,out,t);
            else mixing=false;
        }
        std::copy_n(out,dst->jointCount,last);
        float yaw=0;
        if (spin) yaw=angle=std::atan2(root.m[0][2],root.m[0][0]);
        else if (mixing)
        {
            // Finish the turn in its original direction, then face forward.
            constexpr float full=6.28318531f;
            float remaining=angle>.45f ? full-angle : -angle;
            float duration=std::clamp(remaining/24.f,.065f,.17f);
            float t=std::min(1.f,elapsed/duration);
            yaw=-remaining*(1.f-t)*(1.f-.4f*t);
        }
        if (yaw==0.f) return;
        float s=std::sin(yaw),c=std::cos(yaw);
        for (int i=0;i<dst->jointCount;++i)
            for (auto& row:out[i].m)
            {
                float x=row[0], z=row[2];
                row[0]=x*c-z*s;
                row[2]=x*s+z*c;
            }
    }
};
Transition localMotion{},peerMotion{};

// PAL 182 packs the spinning player and Cortex into one OGI. The third
// rigid model follows the same joint as the player throughout the attack.
bool LinkedSpin(const GameOGI* src)
{
    return src->id==182 && src->jointCount==1 && src->rigidModelCount==3 &&
           src->rigidModelIds && src->rigidModelIds[2]==3632610146u &&
           src->rigidModels && src->rigidModels[2] &&
           src->rigidModelJoints && src->rigidModelJoints[2]==0;
}

bool Draw(int choice,const GameOGI* src,const Matrix4x4* world,const JointMatrices& pose,
          const ChunkLights* lights,u32 mode,bool remote=false)
{
    auto& state=remote ? peerMotion : localMotion;
    auto* dst=Get(choice);
    bool linked=choice==3 && LinkedSpin(src);
    bool spin=linked || (src->jointCount==1 && src->id==1 && choice>1);
    if (!dst || src->id==dst->id || (!spin && !Index(src->id,src->jointCount)) ||
        !pose.start || pose.end!=pose.start+src->jointCount || pose.frame+1<g_RenderedFrames ||
        !G_GameClockController)
    {
        state.valid=false;
        return false;
    }
    Rig a,b;
    if (!b.Read(dst) || (!spin && !a.Read(src))) return false;
    auto* matrices=static_cast<Matrix4x4*>(Platform::Graphics::AllocFrameMemory(dst->jointCount,sizeof(Matrix4x4)));
    if (!matrices) return false;
    if (spin) Attack(dst,b,std::clamp((1.f-pose.start[0].m[1][1])*4.7f,0.f,1.f),matrices);
    else Retarget(src,dst,a,b,pose.start,matrices);
    state.Apply(dst,b,spin,pose.start[0],matrices);
    JointMatrices output{};
    output.start=matrices;
    output.end=matrices+dst->jointCount;
    output.frame=g_RenderedFrames;
    BlendShapeWeights neutral{};
    DrawOgi(dst,world,&output,&neutral,lights,mode);
    if (linked)
    {
        // Draw only Cortex with the original spin transform. This view borrows
        // the game's resources and never modifies the shared model or pose.
        GameOGI companion{};
        companion.rigidModelCount=1;
        companion.rigidModelJoints=src->rigidModelJoints+2;
        companion.rigidModels=src->rigidModels+2;
        JointMatrices original=pose;
        DrawOgi(&companion,world,&original,&neutral,lights,mode);
    }
    return true;
}
}
void ReleaseSkins()
{
    Skins::localMotion.valid=Skins::peerMotion.valid=false;
    for (auto& asset:Skins::assets)
    {
        if (asset.loaded) DestroyOgi(&asset.model,0);
        asset.loaded=asset.failed=false;
    }
}
}
