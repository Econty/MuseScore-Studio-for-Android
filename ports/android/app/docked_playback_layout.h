// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <array>
#include <algorithm>
#include <cstddef>
#include "panel_placement.h"
namespace muse::android {
// No seek rail or +/-5 in the fixed toolbar: the floating player retains them.
enum class DockedPlaybackItem : size_t {
    Grip, Start, Play, Stop, Follow, Repeats, Metronome, CountIn, Loop, Tempo,
    Mixer, Time, Beat, Bpm, Count
};
// Icon hit targets stay 34 dp tall and wide. Numeric cells have just
// enough room for standard values and share the same dimensions in both
// modes; long values fit inside their cell without moving their neighbours.
inline constexpr std::array<double,size_t(DockedPlaybackItem::Count)> dockedPlaybackWidths{
    panelTouchGripSize,34.,34.,34.,34.,34.,34.,34.,34.,44.,0.,64.,36.,48.
};
inline constexpr auto compactPlaybackWidths=[] {
    auto widths=dockedPlaybackWidths;
    widths[size_t(DockedPlaybackItem::Mixer)]=0.;
    return widths;
}();
inline constexpr double dockedPlaybackRow = 34.;
constexpr bool playbackHeaderVisible(bool enabled, bool detached) { return enabled && !detached; }
constexpr double dockedPlaybackNaturalWidth(bool compact=false)
{
    double sum=0.;
    for(double w:compact?compactPlaybackWidths:dockedPlaybackWidths)sum+=w;
    return sum;
}
struct DockedPlaybackSlot { double x=0.,y=0.,width=0.,height=0.; };
struct DockedPlaybackLayout {
    std::array<DockedPlaybackSlot,size_t(DockedPlaybackItem::Count)> cells{};
    double height=0.;
};
inline DockedPlaybackLayout layoutDockedPlayback(double width,bool compact=false)
{
    DockedPlaybackLayout out;
    if(width<=0.)return out;
    double x=0.,y=0.;
    for(size_t i=0;i<out.cells.size();++i) {
        const double w=std::min(width,(compact?compactPlaybackWidths:dockedPlaybackWidths)[i]);
        if(w<=0.)continue; // Mixer lives beside Parts/Overview in compact mode.
        if(x>0. && x+w>width){x=0.;y+=dockedPlaybackRow;}
        out.cells[i]={x,y,w,dockedPlaybackRow};
        x+=w;
    }
    out.height=y+dockedPlaybackRow;
    return out;
}
}
