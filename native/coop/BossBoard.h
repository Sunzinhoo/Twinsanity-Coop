#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <vector>

namespace Coop
{
// Original sign art, rasterised once into the native HUD's texture cache.
// Transparent outside the silhouette, independent of game assets and saves.
inline void BossBoard(std::vector<uint32_t>& pixels, int& width, int& height)
{
    constexpr int scale=3;
    width=680*scale;
    height=184*scale;
    pixels.assign(width*height,0);
    struct Point { int x,y; };
    auto paint=[&](uint32_t rgb,std::initializer_list<Point> path,bool mirror=false) {
        uint32_t ink=0xff000000u | (rgb>>16) | (rgb&0xff00) | ((rgb&255)<<16);
        int top=height, bottom=0;
        for (auto p:path) { top=std::min(top,p.y*scale); bottom=std::max(bottom,p.y*scale); }
        std::vector<int> hits;
        hits.reserve(path.size());
        for (int y=std::max(0,top); y<std::min(height,bottom); ++y)
        {
            hits.clear();
            Point a=*(path.end()-1);
            for (auto b:path)
            {
                if ((a.y*scale>y)!=(b.y*scale>y))
                {
                    int x=a.x*scale+(y-a.y*scale)*(b.x-a.x)/(b.y-a.y);
                    hits.push_back(std::clamp(mirror ? width-x : x,0,width));
                }
                a=b;
            }
            std::sort(hits.begin(),hits.end());
            auto row=pixels.begin()+y*width;
            for (size_t i=1;i<hits.size();i+=2) std::fill(row+hits[i-1],row+hits[i],ink);
        }
    };
    constexpr uint32_t bark=0x411931;
    for (bool flip:{false,true})
    {
        // Palm leaves behind the two planks.
        paint(0x123333,{{114,110},{40,124},{7,111},{31,93},{5,48},{39,56},{34,39},
                         {77,49},{63,6},{102,21},{128,45},{133,21},{158,31},{179,73}},flip);
        paint(0x088365,{{91,89},{69,12},{100,25},{120,46},{122,58},{132,56},{153,76}},flip);
        paint(0x91d627,{{69,12},{100,25},{120,46},{122,58},{132,56},{141,70}},flip);
        paint(0x4eb528,{{58,104},{13,54},{43,62},{39,44},{79,56},{105,83}},flip);
        paint(0xc8ec38,{{39,44},{79,56},{105,83},{50,61}},flip);
        paint(0x087156,{{14,55},{44,65},{84,87},{56,104},{15,110},{42,93}},flip);
        paint(0x68c62b,{{15,110},{42,93},{74,91}},flip);
        paint(0x3eb039,{{128,55},{136,28},{153,36},{170,67}},flip);
    }
    // Split ends, bevels and knots cut into a pair of mismatched boards.
    paint(bark,{{65,55},{247,46},{393,48},{600,43},{624,51},{614,81},{624,87},{618,114},
                {598,117},{608,152},{589,167},{387,161},{93,170},{76,154},{82,116},{57,110},{68,86},{57,73}});
    paint(0xbe5421,{{69,59},{245,51},{393,53},{599,48},{618,54},{607,84},{618,89},{613,108},
                    {444,104},{65,108},{76,85},{63,72}});
    paint(0xffb32e,{{69,59},{245,51},{393,53},{599,48},{618,54},{420,58},{363,64},{252,57},{70,66}},false);
    paint(0x8d331d,{{71,96},{247,88},{153,98},{440,94},{604,84},{557,98},{616,94},{613,108},{65,108}});
    paint(0x9b391b,{{88,115},{357,111},{592,114},{602,151},{587,161},{400,154},{94,163},{82,151}});
    paint(0xe87520,{{88,115},{357,111},{592,114},{594,121},{388,115},{112,124},{89,122}});
    paint(0x70232a,{{85,148},{165,152},{348,146},{262,154},{407,149},{596,149},{587,161},{392,154},{94,163}});
    for (bool flip:{false,true})
    {
        paint(0x792822,{{69,71},{162,65},{120,71},{83,72},{104,77},{179,73},{105,82}},flip);
        paint(bark,{{60,86},{89,89},{67,92}},flip);
        paint(0x5a2021,{{81,133},{176,127},{115,135},{160,141},{93,140}},flip);
        // Three wraps of golden rope, cinched around the planks.
        for (int x:{97,106,115})
        {
            paint(bark,{{x,51},{x+12,47},{x+10,100},{x+14,164},{x+3,171},{x-3,107}},flip);
            paint(0xe98820,{{x+2,54},{x+9,51},{x+6,105},{x+11,162},{x+5,166},{x,104}},flip);
            paint(0xffda54,{{x+2,54},{x+8,52},{x+5,71},{x+1,75}},flip);
            paint(0xffc547,{{x+1,97},{x+6,91},{x+6,103},{x+1,109}},flip);
            paint(0xffc547,{{x+3,130},{x+7,126},{x+9,140},{x+4,145}},flip);
        }
    }
    // Small enamel crest on top.
    paint(bark,{{226,33},{248,11},{431,12},{454,34},{431,60},{246,60}});
    paint(0x04665c,{{233,33},{250,16},{429,17},{447,34},{429,55},{248,55}});
    paint(0x10b791,{{233,33},{250,16},{429,17},{446,34},{358,30},{249,40}});
    paint(0x8bf3bb,{{233,33},{250,16},{429,17},{434,22},{254,21}});
    for (int x:{254,426})
    {
        paint(bark,{{x-10,36},{x,24},{x+10,36},{x,48}});
        paint(0xffbd14,{{x-6,36},{x,28},{x+6,36},{x,44}});
        paint(0xfff59a,{{x-6,36},{x,28},{x,36}});
    }
}
}
