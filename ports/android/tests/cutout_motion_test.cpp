// SPDX-License-Identifier: GPL-3.0-only
#include "../app/cutout_motion.h"
#include <cassert>
#include <iostream>
using namespace muse;
using namespace muse::android;
int main(){
 CutoutGroupMotion m;
 std::vector<RectF> baseline{{0,0,40,24},{150,0,35,24}};
 std::vector<uint64_t> keys{1,2};
 std::vector<RectF> a{{45,0,40,24},{150,0,35,24}};
 auto f=m.update(baseline,a,{{0,0,40,24}},keys,0.,true);
 assert(f.bounds==a&&!f.animating);
 auto b=a;b[0]=RectF(65,0,40,24);
 f=m.update(baseline,b,{{0,0,40,24}},keys,16.,true);
 assert(f.bounds[0].left()>45&&f.bounds[0].left()<65&&f.bounds[1]==a[1]&&f.animating);
 f=m.update(baseline,b,{{0,0,40,24}},keys,126.,true);
 assert(f.bounds==b&&!f.animating);
 // Cutout enters previous path. No interpolation through the camera.
 auto c=b;c[0]=RectF(0,0,40,24);
 f=m.update(baseline,c,{{42,0,23,24}},keys,140.,true);
 assert(f.bounds==c&&f.opacity[0]<1.&&f.opacity[1]==1.);
 f=m.update(baseline,c,{{42,0,23,24}},keys,250.,true);
 assert(!f.animating&&f.opacity[0]==1.);
 // Clear reduced motion/no cutout. No delayed return to baseline.
 f=m.update(baseline,baseline,{},keys,266.,false);
 assert(f.bounds==baseline&&!f.animating);
 // No stale interpolation on first new frame, or changed identity.
 f=m.update(baseline,b,{{0,0,40,24}},keys,282.,true);
 assert(f.bounds==b&&!f.animating);
 f=m.update(baseline,a,{{0,0,40,24}},{3,2},298.,true);
 assert(f.bounds==a&&!f.animating);
 // Sibling lies across intended path; never overlap it in visible transition.
 std::vector<RectF> d{{160,0,40,24},{105,0,35,24}};
 m.clear();m.update(baseline,a,{},keys,0.,true);
 f=m.update(baseline,d,{},keys,16.,true);
 assert(f.bounds==d);
 std::cout<<"Cutout motion same-lane, hard obstacle, sibling, identity, reset passed\n";
}
