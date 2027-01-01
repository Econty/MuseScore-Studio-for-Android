// SPDX-License-Identifier: GPL-3.0-only
#include "desktop_score_shortcuts.h"
#include <cassert>
#include <string_view>
#include <set>
#include <iostream>
using namespace muse::android;
int main()
{
    DesktopScoreKeyState normal{.selection=true};
    DesktopScoreKeyState input{.noteInput=true,.selection=true};
    DesktopScoreKeyState tab{.noteInput=true,.tabInput=true,.selection=true};
    DesktopScoreKeyState range{.rangeSelected=true,.selection=true};
    auto expect=[](int key,int meta,const DesktopScoreKeyState& state,std::string_view id) {
        auto* binding=resolveDesktopScoreShortcut(key,meta,state);
        if(!binding||binding->code!=id){std::cerr<<"Expected "<<id<<" got "<<(binding?binding->code:"none")<<'\n';std::abort();}
        return binding;
    };
    assert(expect(AKEYCODE_PLUS,0,normal,"sharp")->action==Action::Accidental);
    expect(AKEYCODE_EQUALS,AMETA_SHIFT_LEFT_ON,normal,"sharp");
    expect(AKEYCODE_NUMPAD_ADD,0,normal,"sharp");
    assert(expect(AKEYCODE_PLUS,AMETA_CTRL_LEFT_ON,normal,"zoomin")->action==Action::Enlarge);
    expect(AKEYCODE_NUMPAD_ADD,AMETA_CTRL_RIGHT_ON,normal,"zoomin");
    assert(expect(AKEYCODE_F7,0,normal,"toggle-instruments")->action==Action::Instruments);
    expect(AKEYCODE_NUMPAD_1,0,normal,"pad-note-64");
    expect(AKEYCODE_NUMPAD_1,0,tab,"pad-note-64-TAB");
    expect(AKEYCODE_A,0,tab,"fret-0");
    expect(AKEYCODE_1,0,tab,"fret-1");
    expect(AKEYCODE_H,0,tab,"fret-7");
    assert(!resolveDesktopScoreShortcut(AKEYCODE_UNKNOWN,0,tab));
    expect(AKEYCODE_FORWARD_DEL,0,normal,"action://delete");
    expect(AKEYCODE_DEL,0,normal,"action://delete");
    expect(AKEYCODE_W,AMETA_ALT_ON,normal,"extend-to-next-note");
    expect(AKEYCODE_B,AMETA_ALT_ON,normal,"standard-bend");
    expect(AKEYCODE_B,AMETA_CTRL_ON|AMETA_ALT_ON,normal,"grace-note-bend");
    expect(AKEYCODE_1,AMETA_SHIFT_RIGHT_ON,tab,"pad-note-64-TAB");
    expect(AKEYCODE_H,0,input,"note-b");
    expect(AKEYCODE_DPAD_UP,0,tab,"string-above");
    expect(AKEYCODE_DPAD_UP,AMETA_CTRL_LEFT_ON,normal,"pitch-up-octave");
    expect(AKEYCODE_DPAD_UP,AMETA_ALT_ON,normal,"up-chord");
    expect(AKEYCODE_DPAD_UP,AMETA_ALT_ON,range,"move-measure-to-prev-system");
    expect(AKEYCODE_DPAD_UP,AMETA_ALT_ON|AMETA_CTRL_ON,normal,"top-chord");
    expect(AKEYCODE_DPAD_RIGHT,AMETA_SHIFT_ON,normal,"select-next-chord");
    expect(AKEYCODE_DPAD_RIGHT,AMETA_SHIFT_ON,input,"move-right");
    expect(AKEYCODE_DPAD_RIGHT,AMETA_CTRL_ON,normal,"notation-move-right-quickly");
    expect(AKEYCODE_C,AMETA_CTRL_LEFT_ON|AMETA_SHIFT_RIGHT_ON,input,"insert-c");
    assert(!expect(AKEYCODE_SPACE,AMETA_CTRL_ON,normal,"pause-and-select")->autoRepeat);
    assert(!resolveDesktopScoreShortcut(AKEYCODE_F7,0,normal,[](const char* id){return std::string_view(id)!="toggle-instruments";}));
    DesktopScoreKeyState lyrics{.selection=true,.textEditing=true,.textNavigable=true,.lyricsText=true};
    DesktopScoreKeyState harmony{.selection=true,.textEditing=true,.textNavigable=true,.harmonyText=true};
    DesktopScoreKeyState figured{.selection=true,.textEditing=true,.textNavigable=true,.figuredBassText=true};
    DesktopScoreKeyState ordinaryText{.selection=true,.textEditing=true};
    expect(AKEYCODE_B,AMETA_CTRL_LEFT_ON,ordinaryText,"text-b");
    expect(AKEYCODE_I,AMETA_CTRL_RIGHT_ON,ordinaryText,"text-i");
    expect(AKEYCODE_U,AMETA_CTRL_ON,ordinaryText,"text-u");
    expect(AKEYCODE_SPACE,0,lyrics,"next-word");
    expect(AKEYCODE_SPACE,AMETA_SHIFT_ON,lyrics,"prev-text-element");
    expect(AKEYCODE_MINUS,0,lyrics,"next-syllable");
    expect(AKEYCODE_NUMPAD_SUBTRACT,0,lyrics,"next-syllable");
    expect(AKEYCODE_MINUS,AMETA_SHIFT_ON,lyrics,"add-melisma");
    expect(AKEYCODE_DPAD_UP,0,lyrics,"prev-lyric-verse");
    expect(AKEYCODE_DPAD_DOWN,0,lyrics,"next-lyric-verse");
    expect(AKEYCODE_ENTER,0,lyrics,"add-lyric-verse");
    expect(AKEYCODE_DPAD_RIGHT,0,harmony,"next-text-element");
    expect(AKEYCODE_SEMICOLON,0,harmony,"next-beat-TEXT");
    expect(AKEYCODE_SEMICOLON,AMETA_SHIFT_ON,harmony,"prev-beat-TEXT");
    expect(AKEYCODE_9,AMETA_CTRL_ON,harmony,"advance-longa");
    expect(AKEYCODE_NUMPAD_1,AMETA_CTRL_ON,figured,"advance-64");
    assert(!resolveDesktopScoreShortcut(AKEYCODE_9,AMETA_CTRL_ON,lyrics));
    assert(!resolveDesktopScoreShortcut(AKEYCODE_SEMICOLON,0,figured));
    assert(!resolveDesktopScoreShortcut(AKEYCODE_F7,0,ordinaryText));
    assert(!resolveDesktopScoreShortcut(AKEYCODE_MINUS,0,ordinaryText));
    expect(AKEYCODE_H,AMETA_ALT_ON,normal,"hammer-on-pull-off");
    expect(AKEYCODE_L,AMETA_SHIFT_ON,normal,"get-location");
    expect(AKEYCODE_D,AMETA_CTRL_ON,normal,"add-dynamic");
    expect(AKEYCODE_F2,AMETA_SHIFT_ON,ordinaryText,"show-keys");
    expect(AKEYCODE_P,AMETA_CTRL_ON,normal,"print");
    std::vector<PlaybackBeat> beats{{0,.5,0,3},{.5,.5,1,3},{1,.5,2,3},{1.5,.5,0,2},{2,.5,1,2}};
    assert(desktopPlaybackSeekTarget(beats,.7,true,false)==1.);
    assert(desktopPlaybackSeekTarget(beats,.7,false,false)==0.);
    assert(desktopPlaybackSeekTarget(beats,.7,true,true)==1.5);
    assert(desktopPlaybackSeekTarget(beats,2.,false,true)==0.);
    assert(!desktopPlaybackSeekTarget({},0.,true,true));
    std::set<std::string_view> ids; for(const auto& binding:desktopScoreBindings)ids.insert(binding.code);
    std::cout<<"PASS desktop keyboard aliases, context conflicts, physical modifier normalization, repeat metadata and playback seeks; "<<std::size(desktopScoreBindings)<<" bindings/"<<ids.size()<<" action IDs\n";
}
