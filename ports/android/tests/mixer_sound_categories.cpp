// SPDX-License-Identifier: GPL-3.0-only
#include "../app/mixer_sound_categories.h"
#include "../app/mixer_cascade_geometry.h"
#include <cmath>
#include <cassert>
#include <cstdint>
#include <iostream>
#include <set>
namespace muse::android {
// Match the generated sound-pack catalog declarations without loading audio.
struct SoundPack { const char* filename; const char* label; uint64_t bytes; const char* sha256; };
struct SoundPreset { int bank; int program; size_t pack; };
}
#include "../app/sound_pack_catalog.h"
using namespace muse::android;
int main()
{
    assert(std::size(mixerPresets) == 309);
    assert(std::size(mixerCategories) == 27);
    std::set<int> selectable, downloadable;
    int gm=0, drums=0, top=0, synth=0, kits=0;
    for (const auto& group: mixerCategories) {
        for (const auto code: group.programs) {
            assert(selectable.insert(code).second);
            assert(mixerPreset(code)->code()==code);
        }
        if (group.parent == MixerSoundGroup::Root) ++top;
        if (group.parent == MixerSoundGroup::Synth) ++synth;
        if (group.parent == MixerSoundGroup::Drumsets) ++kits;
    }
    for (auto& preset: soundPresets) {
        assert(downloadable.insert(preset.bank*128+preset.program).second);
        assert(preset.pack < std::size(soundPacks));
        gm += preset.bank==0;
        drums += preset.bank==128;
    }
    assert(selectable == downloadable);
    assert(gm==128 && drums==37);
    assert(top==15 && synth==3 && kits==9);
    assert(mixerGroupContains(MixerSoundGroup::Piano,0));
    assert(mixerGroupContains(MixerSoundGroup::Piano,1024));
    assert(!mixerGroupContains(MixerSoundGroup::Piano,24));
    assert(mixerGroupContains(MixerSoundGroup::Strings,2604));
    assert(mixerGroupContains(MixerSoundGroup::Lead,2641));
    assert(mixerGroupContains(MixerSoundGroup::Synth,2769));
    assert(mixerGroupContains(MixerSoundGroup::Drumsets,16409));
    assert(!mixerGroupContains(MixerSoundGroup::JazzKits,16409));
    assert(!mixerPreset(-1) && !mixerPreset(999999));
    size_t layouts=0;
    for(double width:{320.,420.,480.,680.,850.,1280.,1600.})for(double height:{320.,480.,800.})
      for(double anchorX:{1.,width*.5,width-2.})for(double anchorY:{22.,height*.5,height-2.})
       for(bool leftwards:{false,true})for(size_t count=1;count<=mixerCascadeCapacity;++count){
        const std::array<double,4> natural{168.,210.,265.,385.}, heights{120.,600.,300.,1000.}, rows{36.,360.,90.};
        const auto boxes=mixerCascadeBounds(width,height,22.,muse::PointF(anchorX,anchorY),
              std::span(natural).first(count),std::span(heights).first(count),rows,leftwards);
        for(size_t i=0;i<count;++i){const auto& box=boxes[i];
          assert(box.isValid() && box.left()>=-.01 && box.right()<=width-2.+.01 && box.top()>=22.-.01 && box.bottom()<=height-2.+.01);
          if(i){const auto& parent=boxes[i-1];const double strip=leftwards?parent.right()-box.right():box.left()-parent.left();assert(strip>=30.);
             if(width>=850.)assert(std::abs(leftwards?box.right()-parent.left():box.left()-parent.right())<.01);}
        }
        ++layouts;
    }
    std::cout << layouts << " bounded cascade layouts; accessible parent strips and adjacent desktop levels\n";
    std::cout << "309 unique selectable patches identical to sound-pack catalog; 128 GM, 37 drumsets, 15+3+9 hierarchy verified\n";
}
