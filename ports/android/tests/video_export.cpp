// SPDX-License-Identifier: GPL-3.0-only
#include "video_export.h"
#include <fcntl.h>
#include <unistd.h>
#include <iostream>
#include <cmath>
#include <algorithm>

using namespace muse;
using namespace muse::android;
int main(int argc,char** argv)
{
    if(argc!=4&&argc!=5)return 2;
    const bool widthMode=argc==5&&std::string_view(argv[4])=="width";
    const int page=open(argv[1],O_CREAT|O_RDWR|O_TRUNC,0600);
    const int output=open(argv[2],O_CREAT|O_RDWR|O_TRUNC,0600);
    const int audio=open(argv[3],O_RDONLY);
    if(page<0||output<0||audio<0)return 3;
    VideoOptions options{640,360,24,48000,96,.25,.25,false};
    options.followPageWidth=widthMode;
    VideoFrames source(page,options);
    RasterPage raster{Size(300,300),std::vector<uint8_t>(300*300*4,255)};
    // Synthetic five-line staff-like test card, no existing music.
    for(int y=110;y<=170;y+=15)for(int x=20;x<280;++x){
        auto p=size_t(y*300+x)*4;raster.rgba[p]=raster.rgba[p+1]=raster.rgba[p+2]=0;
    }
    if(!options.valid()||!source.append(raster,SizeF(300,300)))return 4;
    std::vector<VideoPosition> positions;
    std::vector<uint8_t> a(options.frameBytes()),b(a.size());
    if(widthMode){
        if(!source.read(0,a))return 7;
        auto addTall=[&](int height){
            const auto placement=source.beginWidthPage(SizeF(640,height));
            if(!placement||placement->rasterHeight!=height)return false;
            if(source.read(source.pageCount()-1,b)||source.beginWidthPage(SizeF(640,height)))return false;
            for(int y=0;y<height;y+=128){
                const int rows=std::min(128,height-y);
                RasterPage strip{Size(640,rows),std::vector<uint8_t>(size_t(640)*rows*4,255)};
                for(int r=0;r<rows;++r)for(int x=0;x<640;++x){
                    const size_t p=(size_t(r)*640+x)*4;
                    // Vertical gradient and horizontal guide marks enable
                    // decoded pixel verification of full-width motion.
                    const uint8_t shade=(y+r)%96<2?0:uint8_t(230-(y+r)*110/height);
                    strip.rgba[p]=strip.rgba[p+1]=strip.rgba[p+2]=shade;
                }
                if(y==0&&source.writeWidthStrip(strip,2))return false;
                if(!source.writeWidthStrip(strip,y))return false;
            }
            return true;
        };
        if(!addTall(1440)||!addTall(900))return 8;
        if(source.beginWidthPage(SizeF(1,1e12)))return 9;
        // Final card follows two variable-size disk regions: verifies offsets.
        if(!source.append(raster,SizeF(300,300))||!source.read(3,b)||a!=b)return 10;
        positions.assign(6,{0,{},false});
        for(int i=0;i<66;++i){
            const double y=i<22?100.:i<44?500.:900.;
            positions.push_back({1,RectF(320,y,3,80),true});
        }
        for(int i=0;i<18;++i)positions.push_back({2,RectF(320,180,3,80),true});
        positions.insert(positions.end(),6,VideoPosition{3,{},false});
        if(!source.planCamera(positions))return 11;
        // Each system stays stationary; camera cuts occur at the first frame
        // after leaving the previous viewport, with no intermediate offsets.
        for(size_t i=6;i<72;++i){
            const double expected=i<28?0.:i<50?360.:760.;
            if(positions[i].cameraTop!=expected)return 12;
        }
        if(positions[72].cameraTop!=0.||positions.front().cameraTop!=0||positions.back().cameraTop!=0)return 13;
        std::vector<VideoPosition> reverse{{1,RectF(320,900,3,80),true},{1,RectF(320,100,3,80),true},{1,RectF(330,120,3,80),true}};
        if(!source.planCamera(reverse)||reverse[0].cameraTop!=760.||reverse[1].cameraTop!=0.||reverse[2].cameraTop!=0.)return 17;
        // Verify crop and cursor in the actual frame buffer.
        if(!source.frame(positions[6],a)||!source.frame(positions[60],b)||a[50*640+100]==b[50*640+100])return 14;
        const int crop=int(positions[60].cameraTop)&~1;
        const int cy=940-crop;
        if(cy<0||cy>=360)return 15;
        const size_t uv=size_t(cy/2)*320+160,area=size_t(640)*360;
        if(b[area+uv]<145||b[area+area/4+uv]>120)return 16;
        std::cerr<<"WIDTH CAMERA PASS: "<<positions[6].cameraTop<<" -> "<<positions[60].cameraTop
                 <<" ; next page "<<positions[72].cameraTop<<"\n";
    }else{
        for(int i=0;i<48;++i) positions.push_back({0,RectF(20.+i*5,100,2,85),i>=6&&i<42});
        if(!source.planCamera(positions)||!source.read(0,a)||!source.frame(positions[10],b)||a==b)return 5;
    }
    std::atomic_bool canceled{false};
    const bool ok=encodeScoreVideo(output,audio,source,positions,canceled,[](unsigned progress){if(progress==100)std::cerr<<"done\n";});
    close(page);close(output);close(audio);return ok?0:6;
}
