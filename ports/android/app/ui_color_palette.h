// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <cmath>
#include "draw/types/color.h"

namespace muse::android {

enum class InterfaceTheme { Light, Dark, HighContrast };
inline constexpr std::array accentColors {
    "#F28585", "#F0AE75", "#E1CC86", "#81C6C2", "#70AFEA", "#A29EEF", "#DC9EC6"
};
inline constexpr std::array<uint32_t,7> accentRgb{0xF28585,0xF0AE75,0xE1CC86,0x81C6C2,0x70AFEA,0xA29EEF,0xDC9EC6};
inline constexpr int defaultAccent = 4;

// Named, stable color roles. Each light swatch is unique and serves as the
// transport token through the existing MuseScore Painter Color interface.
// The UI renderer resolves these once to actual theme RGB; literal artwork,
// color samples, music, texture and export paths explicitly bypass resolution.
enum class UiColorRole : size_t {
    Background, Secondary, Field, Border, Divider, Title, Muted, Disabled,
    Track, Raised, TileEven, TileOdd, Learning, Accent, Link, Selected, Active,
    Hover, OnAccent, Error, Danger, Master, Scrim, Shadow, Scrollbar, Check,
    OnCheck, Count
};
struct UiColorSpec { uint32_t light, dark, highContrast; };
inline constexpr std::array<UiColorSpec,size_t(UiColorRole::Count)> uiColorSpecs{{
    {0xF5F5F6,0x292C31,0xFFFFFF}, // background
    {0xE6E9ED,0x202227,0xF1F1F1}, // secondary
    {0xFFFFFF,0x343840,0xFFFFFF}, // field
    {0xCED1D4,0x51545B,0x202020}, // border
    {0xDEE0E4,0x41464F,0x555555}, // divider
    {0x111132,0xF1F1F4,0x000000}, // title and ordinary icon
    {0x536073,0xBEC6D2,0x373737}, // secondary text
    {0xA1A4B0,0x8A939F,0x5D5D5D}, // disabled controls
    {0xD7DCE4,0x414550,0xC8C8C8}, // track / unselected button
    {0xDCE0E6,0x383D46,0xE2E2E2}, // raised button
    {0xEDF0F4,0x30343B,0xFFFFFF}, // alternating row even
    {0xE2E7EE,0x282C33,0xE6E6E6}, // alternating row odd
    {0xDDE2E8,0x171A20,0xE8E8E8}, // inset gallery/learning viewport
    {0x70AFEA,0x70AFEA,0x70AFEA}, // accent line/focus (derived below)
    {0x0B69BF,0x88BEFF,0x0B69BF}, // strong accent / link (derived)
    {0xBCD9F3,0x315172,0xA4D3FF}, // selection (derived)
    {0x99C6F1,0x3B668D,0x85BCED}, // active surface (derived)
    {0xE7EFF6,0x293B4B,0xDAE9F5}, // hover (derived)
    {0xFFFFFE,0x111132,0xFFFFFF}, // ink on strong accent
    {0x9E3434,0xFF9B9B,0x8B0000}, // error text
    {0xE8C8C8,0x603F45,0xF4D7D7}, // destructive action surface
    {0xF4B9E8,0x653B60,0xF2D0EB}, // mixer master channel
    {0x111133,0x000000,0x000000}, // modal scrim
    {0x000000,0x000000,0x000000}, // shadow (alpha supplied by caller)
    {0x707680,0xA4ADBB,0x484F5B}, // scrollbar/handle
    {0xD6DCE4,0x414550,0xD6DCE4}, // checkbox surface
    {0x111134,0xF1F1F4,0x000000}, // checkbox mark
}};
static_assert([]{for(size_t i=0;i<uiColorSpecs.size();++i)for(size_t j=i+1;j<uiColorSpecs.size();++j)
    if(uiColorSpecs[i].light==uiColorSpecs[j].light)return false;return true;}());

constexpr uint32_t uiRgb(int r,int g,int b){return (uint32_t(r)<<16)|(uint32_t(g)<<8)|uint32_t(b);}
constexpr int uiRed(uint32_t c){return int(c>>16);}
constexpr int uiGreen(uint32_t c){return int((c>>8)&255);}
constexpr int uiBlue(uint32_t c){return int(c&255);}
constexpr uint32_t mixUiRgb(uint32_t a,uint32_t b,int weight)
{
    const auto lerp=[&](int x,int y){return (x*(100-weight)+y*weight+50)/100;};
    return uiRgb(lerp(uiRed(a),uiRed(b)),lerp(uiGreen(a),uiGreen(b)),lerp(uiBlue(a),uiBlue(b)));
}
inline double uiLuminance(uint32_t c)
{
    const auto channel=[](int n){const double x=n/255.;return x<=.04045?x/12.92:std::pow((x+.055)/1.055,2.4);};
    return .2126*channel(uiRed(c))+.7152*channel(uiGreen(c))+.0722*channel(uiBlue(c));
}
inline double uiContrast(uint32_t a,uint32_t b)
{
    const auto x=uiLuminance(a),y=uiLuminance(b);
    return (std::max(x,y)+.05)/(std::min(x,y)+.05);
}
// On-score overlays follow the selected accent and the actual paper (which
// can be white, inverted or any user RGB), independently of chrome theme.
inline uint32_t scoreOverlayRgb(uint32_t paper,int accentIndex,double ratio=4.5)
{
    const auto raw=accentRgb[size_t(std::clamp(accentIndex,0,int(accentRgb.size())-1))];
    const auto extreme=uiContrast(paper,0xFFFFFF)>uiContrast(paper,0x000000)?0xFFFFFFu:0x000000u;
    for(int step=0;step<=100;step+=2){
        const auto c=mixUiRgb(raw,extreme,step);
        if(uiContrast(c,paper)>=ratio)return c;
    }
    return extreme;
}
inline uint32_t readableAccent(uint32_t raw,InterfaceTheme theme,double ratio)
{
    const bool dark=theme==InterfaceTheme::Dark;
    const auto extreme=dark?0xFFFFFFu:0x000000u;
    // Contrast against every ordinary surface, including fields and the
    // slightly lighter/darker alternate group rows, not just the main window.
    const auto surface=dark?0x414550u:theme==InterfaceTheme::HighContrast?0xC8C8C8u:0xD7DCE4u;
    for(int step=0;step<=100;step+=2){
        const auto c=mixUiRgb(raw,extreme,step);
        if(uiContrast(c,surface)>=ratio)return c;
    }
    return extreme;
}

inline uint32_t uiRoleRgb(UiColorRole role,InterfaceTheme theme,int accentIndex=defaultAccent)
{
    const auto& spec=uiColorSpecs[size_t(role)];
    const auto raw=accentRgb[size_t(std::clamp(accentIndex,0,int(accentRgb.size())-1))];
    const bool dark=theme==InterfaceTheme::Dark;
    const bool contrast=theme==InterfaceTheme::HighContrast;
    switch(role){
    case UiColorRole::Accent:return readableAccent(raw,theme,3.);
    case UiColorRole::Link:return readableAccent(raw,theme,4.5);
    case UiColorRole::Selected:return mixUiRgb(dark?0x202227u:0xFFFFFFu,raw,dark?34:contrast?46:48);
    case UiColorRole::Active:return mixUiRgb(dark?0x202227u:0xFFFFFFu,raw,dark?43:contrast?55:72);
    case UiColorRole::Hover:return mixUiRgb(dark?0x292C31u:0xFFFFFFu,raw,dark?19:20);
    case UiColorRole::OnAccent:return dark?0x111132u:0xFFFFFFu;
    default:return dark?spec.dark:contrast?spec.highContrast:spec.light;
    }
}

inline draw::Color uiColor(uint32_t rgb,int alpha=255)
{
    return draw::Color(uiRed(rgb),uiGreen(rgb),uiBlue(rgb),alpha);
}
inline draw::Color uiColorToken(UiColorRole role,int alpha=255)
{
    return uiColor(uiColorSpecs[size_t(role)].light,alpha);
}
inline draw::Color resolvedUiColor(UiColorRole role,InterfaceTheme theme,int accent=defaultAccent,int alpha=255)
{
    return uiColor(uiRoleRgb(role,theme,accent),alpha);
}
using UiResolvedPalette=std::array<uint32_t,size_t(UiColorRole::Count)>;
inline UiResolvedPalette makeUiPalette(InterfaceTheme theme,int accent=defaultAccent)
{
    UiResolvedPalette palette{};
    for(size_t i=0;i<palette.size();++i)palette[i]=uiRoleRgb(UiColorRole(i),theme,accent);
    return palette;
}
inline draw::Color resolveUiColor(const draw::Color& color,const UiResolvedPalette& palette)
{
    const auto rgb=uiRgb(color.red(),color.green(),color.blue());
    for(size_t i=0;i<uiColorSpecs.size();++i)
        if(uiColorSpecs[i].light==rgb)return uiColor(palette[i],color.alpha());
    if(rgb==0xFAFAFA)return uiColor(palette[size_t(UiColorRole::Field)],color.alpha());
    return color;
}
inline draw::Color resolveUiColor(const draw::Color& color,InterfaceTheme theme,int accent=defaultAccent)
{
    return resolveUiColor(color,makeUiPalette(theme,accent));
}
namespace windowTheme {
#define MUSE_UI_ROLE(name,role) inline const draw::Color name=uiColorToken(UiColorRole::role)
MUSE_UI_ROLE(background,Background); MUSE_UI_ROLE(secondary,Secondary);
MUSE_UI_ROLE(fieldColor,Field); MUSE_UI_ROLE(stroke,Border); MUSE_UI_ROLE(divider,Divider);
MUSE_UI_ROLE(title,Title); MUSE_UI_ROLE(muted,Muted); MUSE_UI_ROLE(disabled,Disabled);
MUSE_UI_ROLE(track,Track); MUSE_UI_ROLE(raised,Raised); MUSE_UI_ROLE(tileEven,TileEven);
MUSE_UI_ROLE(tileOdd,TileOdd); MUSE_UI_ROLE(learning,Learning); MUSE_UI_ROLE(accent,Accent);
MUSE_UI_ROLE(link,Link); MUSE_UI_ROLE(selected,Selected); MUSE_UI_ROLE(active,Active);
MUSE_UI_ROLE(hover,Hover); MUSE_UI_ROLE(onAccent,OnAccent); MUSE_UI_ROLE(error,Error);
MUSE_UI_ROLE(danger,Danger); MUSE_UI_ROLE(master,Master); MUSE_UI_ROLE(scrollbar,Scrollbar);
MUSE_UI_ROLE(check,Check); MUSE_UI_ROLE(onCheck,OnCheck);
#undef MUSE_UI_ROLE
inline draw::Color scrim(int alpha=85){return uiColorToken(UiColorRole::Scrim,alpha);}
inline draw::Color shadow(int alpha){return uiColorToken(UiColorRole::Shadow,alpha);}
inline draw::Color withAlpha(draw::Color color,int alpha){color.setAlpha(alpha);return color;}
}
}
