// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "editor_controls.h"
#include "radio_indicator_motion.h"
#include "ui_text_fit.h"
#include "ui_cutout_controls.h"
#include "form_control_geometry.h"
#include "interface_preferences.h"
#include "window_theme.h"
#include "draw/fontmetrics.h"
#include "draw/types/fontstypes.h"
#include <optional>

namespace muse::android {
// All ordinary form controls derive from this palette and one rounded surface
// primitive, including Preferences. The themed painter resolves semantic
// tokens using its cached palette.
struct FormPalette {
    draw::Color field = windowTheme::fieldColor;
    draw::Color button = windowTheme::secondary;
    draw::Color border = windowTheme::stroke;
    draw::Color ink = windowTheme::title;
    draw::Color muted = windowTheme::disabled;
    draw::Color active = windowTheme::selected;
    draw::Color radio = windowTheme::link;
};

inline FormPalette formPalette(InterfaceTheme theme)
{
    const FormPalette p;
    return {interfaceColor(p.field,theme),interfaceColor(p.button,theme),interfaceColor(p.border,theme),
            interfaceColor(p.ink,theme),interfaceColor(p.muted,theme),interfaceColor(p.active,theme),interfaceColor(p.radio,theme)};
}

inline void drawFormFieldSurface(draw::Painter& painter,const RectF& bounds,bool enabled=true,const FormPalette& palette={})
{
    windowTheme::field(painter,bounds,palette.border,enabled?palette.field:palette.button);
}

// Keep the complete value in the model and accessibility title; shared measured
// fitting resolves the visual representation inside the value's own cell.
inline void drawFormText(draw::Painter& painter,const RectF& bounds,const String& value,bool enabled=true,
                         const FormPalette& palette={},int alignment=draw::AlignCenter)
{
    if (!bounds.isValid() || value.empty()) return;
    draw::Font font(u"Studio UI",draw::Font::Type::Text);
    font.setPointSizeF(12.*72./draw::DPI);
    painter.save();painter.setClipRect(bounds);
    painter.setPen(draw::Pen(enabled?palette.ink:palette.muted));
    drawFittedUiText(painter,bounds,alignment,value,font);
    painter.restore();
}

enum class FormAffordance { None, Choice, Edit };
inline void drawFormField(draw::Painter& painter,const RectF& bounds,const String& value,bool enabled=true,
                          FormAffordance affordance=FormAffordance::None,bool open=false,const FormPalette& palette={})
{
    if (!bounds.isValid()) return;
    windowTheme::field(painter,bounds,palette.border,open&&enabled?palette.active:enabled?palette.field:palette.button);
    const auto rect=formFieldRects(bounds,affordance!=FormAffordance::None);
    drawFormText(painter,rect.text,value,enabled,palette);
    if (affordance==FormAffordance::Choice) {
        draw::Font font(u"MusescoreIcon",draw::Font::Type::Icon);
        font.setPointSizeF(12.*72./draw::DPI);
        painter.save();painter.setClipRect(rect.trailing);painter.setFont(font);
        painter.setPen(draw::Pen(enabled?palette.ink:palette.muted));
        painter.drawText(rect.trailing,draw::AlignCenter,String::fromUcs4(static_cast<char32_t>(ui::IconCode::Code::SMALL_ARROW_DOWN)));
        painter.restore();
    } else if (affordance==FormAffordance::Edit) {
        drawFormText(painter,rect.trailing,String(u"…"),enabled,palette);
    }
}

inline void drawFormSearch(draw::Painter& painter,const RectF& bounds,const String& text,bool placeholder=false,const FormPalette& palette={})
{
    drawFormFieldSurface(painter,bounds,true,palette);
    const double glyph=std::min(29.,bounds.width()*.30);
    const RectF icon(bounds.left(),bounds.top(),glyph,bounds.height());
    painter.save();painter.setClipRect(icon);
    drawEditorIcon(painter,icon,ui::IconCode::Code::SEARCH,true);
    painter.restore();
    drawFormText(painter,bounds.adjusted(glyph+2.,0.,-4.,0.),text,!placeholder,palette,draw::AlignVCenter);
}

inline void formHit(std::vector<EditorButton>& buttons,const RectF& bounds,Action action,int argument,
                    const String& name,bool enabled=true,const RectF& clip={},bool active=false)
{
    const auto hit=clip.isValid()?bounds.intersected(clip):bounds;
    if(enabled&&hit.isValid())buttons.push_back({hit,action,argument,name,active});
}

inline void drawFormStepGlyph(draw::Painter& painter,const RectF& bounds,int direction,bool enabled=true,
                              bool navigation=false,const FormPalette& palette={})
{
    if(!bounds.isValid())return;
    windowTheme::fill(painter,bounds,palette.button);
    painter.save();painter.setClipRect(bounds);
    label(painter,bounds,String(navigation?(direction<0?u"‹":u"›"):(direction<0?u"−":u"+")),16,
          enabled?palette.ink:palette.muted,draw::AlignCenter);
    painter.restore();
}

struct FormEditBinding { Action action; int argument; String title; };
inline void drawFormStepper(draw::Painter& painter,std::vector<EditorButton>& buttons,const RectF& original,const String& value,
                            Action adjust,int decrement,int increment,bool enabled=true,bool canDecrease=true,bool canIncrease=true,
                            std::optional<FormEditBinding> edit={},bool navigation=false,const RectF& clip={},const FormPalette& palette={})
{
    const auto bounds=uiFitOrOriginal(painter,original,std::min(96.,original.width()),std::min(24.,original.height()));
    const auto r=formStepperRects(bounds);
    drawFormStepGlyph(painter,r.decrease,-1,enabled&&canDecrease,navigation,palette);
    drawFormField(painter,r.value,value,enabled,FormAffordance::None,false,palette);
    drawFormStepGlyph(painter,r.increase,1,enabled&&canIncrease,navigation,palette);
    formHit(buttons,r.decrease,adjust,decrement,uiText(navigation?u"Previous":u"Decrease"),enabled&&canDecrease,clip);
    formHit(buttons,r.increase,adjust,increment,uiText(navigation?u"Next":u"Increase"),enabled&&canIncrease,clip);
    if(edit)formHit(buttons,r.value,edit->action,edit->argument,edit->title,enabled,clip);
}

// Explicit semantic IDs are mandatory for all round choices. Unlike
// segmented controls these animate only their own circular artwork.
inline uint64_t radioMotionKey(Action action,int option,uint32_t group=0)
{
    return mixButtonKey(controlMotionKey(action,option,0x52414449u),group);
}
inline void drawFormRadio(draw::Painter& painter,const RectF& bounds,bool checked,bool enabled,const FormPalette& palette,uint64_t motionKey)
{
    if(!bounds.isValid())return;
    const double size=std::min({20.,bounds.width(),bounds.height()});
    const RectF mark(bounds.center().x()-size/2.,bounds.center().y()-size/2.,size,size);
    const auto artwork=radioIndicatorArtwork(buttonMotionValue(motionKey,checked,enabled));
    windowTheme::fill(painter,mark,palette.border,windowTheme::Shape::Track);
    const auto selectedInk=enabled?palette.radio:palette.muted;
    if(artwork.ringOpacity>0.) {
        // Keep exact semantic palette RGB values and vary alpha. A literal
        // RGB interpolation would bypass the themed painter's role mapper.
        auto ring=selectedInk;
        ring.setAlpha(int(std::round(ring.alpha()*artwork.ringOpacity)));
        windowTheme::fill(painter,mark,ring,windowTheme::Shape::Track);
    }
    windowTheme::fill(painter,mark.adjusted(1.,1.,-1.,-1.),enabled?palette.field:palette.button,windowTheme::Shape::Track);
    if(artwork.dotDiameterFactor>0.) {
        const double diameter=size*artwork.dotDiameterFactor;
        auto ink=selectedInk;
        ink.setAlpha(int(std::round(ink.alpha()*artwork.dotOpacity)));
        windowTheme::fill(painter,RectF(mark.center().x()-diameter/2.,mark.center().y()-diameter/2.,diameter,diameter),
                          ink,windowTheme::Shape::Track);
    }
}
}
