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

// The spin is a one-joint effect mesh, with no limb transforms to transfer.
// Turn the selected rig with its arms extended for the duration of that effect.
void SpinPose(const GameOGI* dst,Matrix4x4* out)
{
    float angle=float(SDL_GetTicks()%250)*0.02513274123f;
    float s=std::sin(angle), c=std::cos(angle);
    Matrix4x4 turn{};
    turn.m[0][0]=turn.m[2][2]=c;
    turn.m[2][0]=s;
    turn.m[0][2]=-s;
    turn.m[1][1]=turn.m[3][3]=1;
    Matrix4x4 offsets[64];
    for (int i=0;i<dst->jointCount;++i)
    {
        auto& bone=dst->joints[i];
        Matrix4x4 bind;
        VuInvertRigid(&bind,&dst->jointMatrices[i]);
        auto& offset=offsets[i];
        offset=bone.parent<i ? offsets[bone.parent] : turn;
        if (bone.id==13 || bone.id==17)
        {
            float dir=bone.id==13 ? -1.f : 1.f;
            Matrix4x4 reach{};
            reach.m[0][1]=dir;
            reach.m[1][0]=-dir;
            reach.m[2][2]=reach.m[3][3]=1.f;
            float x=bind.m[3][0], y=bind.m[3][1];
            reach.m[3][0]=x+dir*y;
            reach.m[3][1]=y-dir*x;
            Platform::Math::MultiplyByParent(&reach,&turn,&offset);
        }
        Platform::Math::MultiplyByParent(&bind,&offset,&out[i]);
    }
}

// The three player rigs share semantic IDs for spine, limbs and toes, not
// array offsets. Transfer each bone's motion relative to its bind pose. Keep
// the target's proportions and parent connections, including hair and fingers.
bool Draw(int choice,const GameOGI* src,const Matrix4x4* world,const JointMatrices& pose,
          const ChunkLights* lights,u32 mode)
{
    auto* dst=Get(choice);
    bool spin=src->id==1 && src->jointCount==1 && choice>1;
    if (!dst || dst->jointCount>64 || src->id==dst->id || (!spin && !Index(src->id,src->jointCount)) ||
        !pose.start || pose.end!=pose.start+src->jointCount || pose.frame+1<g_RenderedFrames)
        return false;
    int map[26];
    std::fill_n(map,26,-1);
    for (int i=0;i<src->jointCount;++i)
        if (src->joints[i].id<26) map[src->joints[i].id]=i;
    auto* matrices=static_cast<Matrix4x4*>(Platform::Graphics::AllocFrameMemory(dst->jointCount,sizeof(Matrix4x4)));
    if (!matrices) return false;
    Matrix4x4 motion[64];
    if (spin) SpinPose(dst,matrices);
    for (int i=0;!spin && i<dst->jointCount;++i)
    {
        const auto& joint=dst->joints[i];
        int parent=joint.parent;
        int id=joint.id;
        int from=i==0 ? 0 : id<26 && id!=20 && id!=21 ? map[id] : -1;
        if (i && parent>=i) return false;
        if (from>=0)
            Platform::Math::MultiplyByParent(&src->jointMatrices[from],&pose.start[from],&motion[i]);
        else
            motion[i]=motion[parent];
        Matrix4x4 bind;
        VuInvertRigid(&bind,&dst->jointMatrices[i]);
        Platform::Math::MultiplyByParent(&bind,&motion[i],&matrices[i]);
        if (i)
        {
            Matrix4x4 attached;
            Platform::Math::MultiplyByParent(&bind,&motion[parent],&attached);
            for (int j=0;j<3;++j) matrices[i].m[3][j]=attached.m[3][j];
            Platform::Math::MultiplyByParent(&dst->jointMatrices[i],&matrices[i],&motion[i]);
        }
    }
    JointMatrices output{};
    output.start=matrices;
    output.end=matrices+dst->jointCount;
    output.frame=g_RenderedFrames;
    BlendShapeWeights neutral{};
    DrawOgi(dst,world,&output,&neutral,lights,mode);
    return true;
}
}
void ReleaseSkins()
{
    for (auto& asset:Skins::assets)
    {
        if (asset.loaded) DestroyOgi(&asset.model,0);
        asset.loaded=asset.failed=false;
    }
}
}
