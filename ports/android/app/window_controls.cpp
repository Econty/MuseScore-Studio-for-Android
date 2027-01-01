// SPDX-License-Identifier: GPL-3.0-only
#include "ui_text_fit.h"
#include "list_scrollbar.h"
#include "window_controls.h"
#include "package_catalog.h"
#include "window_theme.h"
#include <array>
#include "form_controls.h"
#include "ui_cutout_controls.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>

#include <unistd.h>

namespace muse::android {
namespace {
using namespace draw;

const auto& ink = windowTheme::title;
const Color quiet(windowTheme::muted);
const auto& rule = windowTheme::stroke;
const auto& blue = windowTheme::link;

void openDialog(Painter& painter, std::vector<EditorButton>& buttons, const RectF& screen,
               const RectF& panel, const String& title, Action dismiss)
{
    painter.fillRect(screen, windowTheme::scrim(96));
    buttons.clear();
    const RectF outside[] {
        screen.adjusted(0., 0., 0., panel.top() - screen.bottom()),
        screen.adjusted(0., panel.bottom() - screen.top(), 0., 0.),
        screen.adjusted(0., panel.top() - screen.top(), panel.left() - screen.right(), panel.bottom() - screen.bottom()),
        screen.adjusted(panel.right() - screen.left(), panel.top() - screen.top(), 0., panel.bottom() - screen.bottom()),
    };
    for (const auto& area : outside) {
        if (const RectF visible = area.intersected(screen); visible.isValid()) {
            buttons.push_back({ visible, dismiss });
        }
    }
    buttons.push_back({ panel, Action::BlockInput });
    windowTheme::frame(painter, panel);
    label(painter, RectF(panel.left() + 15., panel.top() + 1., panel.width() - 30., 31.), title, 18, ink);
    painter.fillRect(RectF(panel.left() + 1., panel.top() + 31., panel.width() - 2., 1.), rule);
}
}

int interfaceScaleAt(const RectF& track, double x)
{
    if (!track.isValid()) {
        return defaultInterfaceScale;
    }
    const double position = std::clamp((x - track.left()) / track.width(), 0., 1.);
    const int steps = (maxInterfaceScale - minInterfaceScale) / interfaceScaleStep;
    return minInterfaceScale + static_cast<int>(std::lround(position * steps)) * interfaceScaleStep;
}

bool isUpwardTabSwipe(const PointF& delta, double threshold)
{
    const double travel = -delta.y();
    return travel >= threshold && travel > std::abs(delta.x()) * 1.25;
}

namespace {
using Icon = ui::IconCode::Code;
struct Category {
    const char16_t* title;
    Icon icon;
};
constexpr Category categories[] {
    { u"General", Icon::SETTINGS_COG }, { u"Appearance", Icon::EYE_OPEN }, { u"Canvas", Icon::PAGE },
    { u"Save & publish", Icon::CLOUD }, { u"Note input", Icon::EDIT }, { u"Score", Icon::SCORE },
    { u"Audio & MIDI", Icon::AUDIO }, { u"MIDI", Icon::AUDIO }, { u"Percussion", Icon::SCORE },
    { u"Import", Icon::EDIT }, { u"Folders", Icon::PAGE }, { u"Braille", Icon::EYE_OPEN },
    { u"Video", Icon::EYE_OPEN }, { u"Shortcuts", Icon::SHORTCUTS }, { u"Advanced", Icon::CONFIGURE }
};
static_assert(std::size(categories) == size_t(PreferencesTab::Count));


void prefText(Painter& painter, const RectF& rect, const String& title, Color color, bool bold = false, int align = AlignVCenter)
{
    Font font(u"Studio UI", Font::Type::Text);
    font.setPointSizeF(12. * 72. / draw::DPI);
    font.setBold(bold);
    painter.setFont(font);
    painter.setPen(Pen(color));
    const auto* provider=uiCutoutPainter(painter);
    if(provider&&provider->uiCutoutsActive()){
        if(!rect.isValid())return;
        painter.save();painter.setClipRect(rect);drawFittedUiText(painter,rect,align,title,font);painter.restore();
    }else drawFittedUiText(painter,rect,align,title,font);
}

void prefIcon(Painter& painter, const RectF& rect, Icon icon, Color color, double size = 16.)
{
    Font font(u"MusescoreIcon", Font::Type::Icon);
    font.setPointSizeF(size * 72. / draw::DPI);
    painter.setFont(font);
    painter.setPen(Pen(color));
    painter.drawText(rect, AlignCenter, String::fromUcs4(static_cast<char32_t>(icon)));
}
}

// Draw the same slider in Preferences and in the isolated live preview.
void drawInterfaceScaleControl(Painter& painter,const RectF& track,const InterfacePreferences& prefs,bool isolated)
{
    const auto& field=windowTheme::track;
    const auto& text=windowTheme::title;
    const auto& accent=windowTheme::accent;
    const double f=std::clamp(double((prefs.scale?prefs.scale:minInterfaceScale)-minInterfaceScale)
                        /(maxInterfaceScale-minInterfaceScale),0.,1.);
    const double x=track.left()+track.width()*f, y=track.center().y();
    if(isolated) {
        const auto& base=windowTheme::background;
        windowTheme::fillRadius(painter,track.adjusted(-12.,-5.,68.,5.),base,12.);
    }
    windowTheme::fill(painter,RectF(track.left(),y-2.,track.width(),4.),field,windowTheme::Shape::Track);
    if(f>0.)windowTheme::fill(painter,RectF(track.left(),y-2.,x-track.left(),4.),accent,windowTheme::Shape::Track);
    windowTheme::fill(painter,RectF(x-8.,y-8.,16.,16.),accent,windowTheme::Shape::Track);
    prefText(painter,RectF(track.right()+9.,y-15.,55.,30.),prefs.scale?String::number(prefs.scale)+u"%":String(u"1:1"),text,false,AlignCenter);
}

RectF drawPreferences(Painter& painter, std::vector<EditorButton>& buttons, const RectF& screen,
                      const RectF& panel, PreferencesView& view, const InterfacePreferences& prefs, bool allSoundsInstalled)
{
    const bool dark=prefs.theme==InterfaceTheme::Dark;
    const bool contrast=prefs.theme==InterfaceTheme::HighContrast;
    const auto& text=windowTheme::title;
    const auto& edge=windowTheme::stroke;
    const auto& base=windowTheme::background;
    const auto& surface=windowTheme::secondary;
    const auto& field=windowTheme::track;
    const auto& accent=windowTheme::accent;
    const FormPalette controls;
    const bool narrow = panel.width() < 540.;
    const bool shortPanel = panel.height() < 430.;
    double sidebarWidth = 168.;
    for (const auto& category : categories) sidebarWidth = std::max(sidebarWidth, localizedWidth(category.title, 12) + 50.);
    const double sidebar = narrow ? 46. : std::clamp(panel.width() / 4., std::min(sidebarWidth, 220.), 220.);
    const double footer = shortPanel ? 46. : 70.;
    const double top = panel.top() + 32.;
    const double bottom = panel.bottom() - footer;
    const double height = std::max(1., bottom - top);
    const double margin = panel.width() < 680. ? 16. : 30.;
    const double left = panel.left() + sidebar + margin + 1.;
    const double width = panel.right() - margin - left;
    const double right = left + width;
    const bool stacked = width < 405.;
    view.sidebar = RectF(panel.left() + 1., top, sidebar - 1., height);
    view.body = RectF(panel.left() + sidebar + 1., top, panel.width() - sidebar - 2., height);

    auto fitRow=[&](const RectF& rect,double minimum=36.) {
        const auto fitted=uiFitRow(painter,rect,std::min(minimum,rect.width()));
        return fitted.isValid()?fitted:rect;
    };
    auto fitGroup=[&](const std::vector<RectF>& preferred,const RectF& row,double minimum=24.) {
        auto fitted=uiFitControls(painter,preferred,row,minimum);
        if(std::any_of(fitted.begin(),fitted.end(),[](const RectF& rect){return !rect.isValid();})){
            const auto span=uiFitRow(painter,row,1.);
            if(span.isValid()&&row.width()>0.) {
                const double scale=span.width()/row.width();
                for(size_t i=0;i<preferred.size();++i) {
                    const auto& r=preferred[i];
                    fitted[i]=RectF(span.left()+(r.left()-row.left())*scale,r.top(),r.width()*scale,r.height());
                }
            }
        }
        for(size_t i=0;i<fitted.size();++i)if(!fitted[i].isValid())fitted[i]=preferred[i];
        return fitted;
    };
    const auto& category = categories[static_cast<size_t>(view.tab)];
    openDialog(painter, buttons, screen, panel, {}, Action::PreferencesCancel);
    windowTheme::field(painter, panel, edge, base, windowTheme::Shape::Window);
    prefText(painter, fitRow(RectF(panel.left() + 15., panel.top(), panel.width() - 30., 31.)),
             narrow ? uiText(category.title) : uiText(u"Preferences"), text, true);
    painter.fillRect(RectF(panel.left(), top - 1., panel.width(), 1.), edge);
    painter.fillRect(view.body, surface);
    painter.fillRect(RectF(panel.left() + sidebar, top, 1., height), edge);
    painter.fillRect(RectF(panel.left(), bottom, panel.width(), 1.), edge);

    const auto hit = [&](const RectF& area, Action action, int argument, const String& title, bool active = false) {
        if (area.isValid()) {
            buttons.push_back({ area, action, argument, title, active });
        }
    };
    constexpr double row = 36.;
    const double inset = shortPanel ? 2. : 12.;
    const double listHeight = 2. * inset + row * std::size(categories);
    if (view.revealTab) {
        const double y = inset + int(view.tab) * row;
        view.sidebarScroll = std::max(y + row - height, std::min(view.sidebarScroll, y));
        view.revealTab = false;
    }
    view.sidebarScroll = std::clamp(view.sidebarScroll, 0., std::max(0., listHeight - height));
    painter.save();
    painter.setClipRect(view.sidebar);
    std::vector<RectF> categoryCells;categoryCells.reserve(std::size(categories));
    for(size_t i=0;i<std::size(categories);++i)
        categoryCells.push_back(fitRow(RectF(view.sidebar.left(),top+inset+i*row-view.sidebarScroll,listScrollContent(view.sidebar,listHeight).width(),row),24.));
    drawSelectionGroup(painter,categoryCells,int(view.tab),controlMotionKey(Action::PreferencesPage,0,101),false,true,SelectionGroupStyle::SettingsRail);
    for (size_t i = 0; i < std::size(categories); ++i) {
        const auto& entry = categories[i];
        const bool selected = i == size_t(view.tab);
        const auto rect=categoryCells[i];
        const auto visible=rect.intersected(view.sidebar);
        if(!visible.isValid())continue;
        const double gutter = narrow ? rect.width() : std::min(rect.width(),sidebar >= 218. ? 55. : 34.);
        if(narrow)prefIcon(painter,RectF(rect.left(),rect.top(),gutter,row),entry.icon,text);
        else{
            Font font(u"Studio UI",Font::Type::Text);font.setPointSizeF(12.*72./draw::DPI);font.setBold(selected);
            Font iconFont(u"MusescoreIcon",Font::Type::Icon);iconFont.setPointSizeF(16.*72./draw::DPI);
            const std::array<UiInlineRun,2> runs{{{iconFont,String::fromUcs4(static_cast<char32_t>(entry.icon)),text,UiInlineAnchor::OpticalCenter,std::max(0.,gutter-3.)},{font,uiText(entry.title),text}}};
            drawInlineUiLabel(painter,rect.adjusted(0.,0.,-3.,0.),runs,AlignVCenter,3.);
        }
        hit(visible, Action::PreferencesPage, int(i), uiText(entry.title), selected);
    }
    drawListScrollBar(painter, view.sidebar, listHeight, view.sidebarScroll, &buttons);
    painter.restore();

    // All preference buttons take localization keys, not pre-rendered captions.
    const auto button = [&](const RectF& original, const char16_t* titleKey, Action action, int argument,
                            bool primary, bool enabled, const RectF& clip) {
        const auto rect=fitRow(original,36.);
        const auto visible = rect.intersected(clip);
        if (!visible.isValid()) {
            return;
        }
        const String title = uiText(titleKey);
        windowTheme::fill(painter, rect, primary ? windowTheme::active : field, windowTheme::Shape::Control);
        prefText(painter, rect, title, enabled ? text : windowTheme::disabled, false, AlignCenter);
        if (enabled) {
            hit(visible, action, argument, title);
        }
    };
    const double gap = narrow ? 5. : 10.;
    const double buttonWidth = std::min(132., (panel.width() - 4. * gap) / 3.);
    const double footerY = bottom + (footer - 30.) / 2.;
    const double pad = narrow ? 5. : std::min(20., (panel.width() - 3. * buttonWidth - 2. * gap) / 2.);
    // Keep the original English footer dimensions when the text fits; let
    // longer translated labels use the otherwise empty space between buttons.
    const auto resetKey = narrow ? u"Reset" : u"Reset preferences";
    const std::array desired { std::max(buttonWidth, localizedWidth(resetKey, 12) + 20.),
                               std::max(buttonWidth, localizedWidth(u"Cancel", 12) + 20.),
                               std::max(buttonWidth, localizedWidth(u"OK", 12) + 20.) };
    const double extra = std::max(0., panel.width() - 2. * pad - 2. * gap - 3. * buttonWidth);
    const double requested = desired[0] + desired[1] + desired[2] - 3. * buttonWidth;
    const double multiplier = requested > 0. ? std::min(1., extra / requested) : 0.;
    const double resetWidth = buttonWidth + (desired[0] - buttonWidth) * multiplier;
    const double cancelWidth = buttonWidth + (desired[1] - buttonWidth) * multiplier;
    const double doneWidth = buttonWidth + (desired[2] - buttonWidth) * multiplier;
    const auto footerCells=fitGroup({RectF(panel.left()+pad,footerY,resetWidth,30.),
         RectF(panel.right()-pad-doneWidth-cancelWidth-gap,footerY,cancelWidth,30.),
         RectF(panel.right()-pad-doneWidth,footerY,doneWidth,30.)},
         RectF(panel.left()+pad,footerY,panel.width()-2.*pad,30.),36.);
    button(footerCells[0],resetKey,Action::PreferencesReset,0,false,true,panel);
    button(footerCells[1],u"Cancel",Action::PreferencesCancel,0,false,true,panel);
    button(footerCells[2],u"OK",Action::PreferencesDone,0,true,true,panel);

    view.colorTracks = {};
    RectF slider, language;
    double scaleRow=0.;
    // Measure first, then draw at the clamped offset. Resizing or changing
    // categories must never leave a scrolled, empty page or stale touch zones.
    auto layout = [&](bool draw) {
        double y = top + (shortPanel ? 10. : 26.) - (draw ? view.scroll : 0.);
        auto section = [&](const char16_t* title) {
            if (draw) {
                prefText(painter, fitRow(RectF(left,y,width,24.)), uiText(title), text, true);
            }
            y += 39.;
        };
        auto divider = [&] {
            if (draw) {
                painter.fillRect(RectF(left, y + 16., width, 1.), edge);
            }
            y += 36.;
        };
        auto choice = [&](double x, double w, const char16_t* title, Action action, int arg, bool active, bool radio, bool enabled = true) {
            if (!draw) {
                return;
            }
            const auto rect=fitRow(RectF(x,y,w,34.),28.);
            const auto cy = rect.center().y();
            if (radio) {
                drawFormRadio(painter,RectF(rect.left(),cy-10.,20.,20.),active,enabled,controls,radioMotionKey(action,arg));
            } else {
                const RectF box(rect.left(), cy - 10., 20., 20.);
                drawCheckbox(painter,box,active,false,enabled,{windowTheme::check,windowTheme::onCheck},controlMotionKey(action,arg,3));
            }
            prefText(painter, rect.adjusted(26., 0., 0., 0.), uiText(title), text);
            if (enabled) {
                hit(rect.intersected(view.body), action, arg, uiText(title), active);
            } else {
                auto overlay = surface;
                overlay.setAlpha(190);
                windowTheme::fill(painter, rect, overlay);
            }
        };
        auto check = [&](const char16_t* title, Action action, bool active, int arg = 0) {
            choice(left, width, title, action, arg, active, false);
            y += 36.;
        };
        auto command = [&](const char16_t* title, Action action, bool enabled = true,int arg=0) {
            if (draw) {
                button(RectF(left, y, std::min(282., width), 30.), title, action, arg, false, enabled, view.body);
            }
            y += 40.;
        };
        auto number = [&](const char16_t* title, Action action, int value, const String& suffix, int step, int min, int max) {
            const RectF labelBase(left,y,stacked?width:218.,30.);
            const double x=left+(stacked?0.:220.);
            const RectF stepBase(x,y+(stacked?30.:0.),std::min(154.,right-x),30.);
            if(draw){
                if(stacked){
                    prefText(painter,fitRow(labelBase),uiText(title),text);
                    drawFormStepper(painter,buttons,fitRow(stepBase,96.),String::number(value)+suffix,
                                    action,-step,step,true,value>min,value<max,{},false,view.body,controls);
                }else{
                    const auto cells=fitGroup({labelBase,stepBase},RectF(left,y,width,30.),48.);
                    prefText(painter,cells[0],uiText(title),text);
                    drawFormStepper(painter,buttons,cells[1],String::number(value)+suffix,
                                    action,-step,step,true,value>min,value<max,{},false,view.body,controls);
                }
            }
            if(stacked)y+=30.;
            y+=42.;
        };
        switch (view.tab) {
        case PreferencesTab::General:
            section(u"Language");
            if (draw) {
                language = fitRow(RectF(left,y,std::min(208.,width),30.),64.);
                const auto selected = interfaceLanguageDisplayName(prefs.language);
                drawFormField(painter,language,selected,true,FormAffordance::Choice,view.languageCursor>=0,controls);
                hit(language.intersected(view.body), Action::PreferencesLanguage, -1, selected);
            }
            y += 38.;
            command(u"Components", Action::PackageLibraryLanguage);
            divider();
            section(u"Program start");
            choice(left, width, u"Start empty", Action::PreferencesStart, 0, !prefs.startWithNewScore, true);
            y += 36.;
            choice(left, width, u"Start with new score", Action::PreferencesStart, 1, prefs.startWithNewScore, true);
            y += 36.;
            divider();
            check(u"Disable all animations", Action::ToggleAnimations, prefs.disableAnimations);
            check(u"Outline-only window dragging", Action::ToggleOutlineDrag, prefs.outlineWindowDrag);
            section(u"Splash screen");
            number(u"Duration", Action::SplashDuration, prefs.splashSeconds, uiText(u" s"), 1, 0, maxSplashSeconds);
            command(u"Turn off", Action::SplashDuration, prefs.splashSeconds > 0);
            divider();
            section(u"Updates");
            command(u"Check for updates…", Action::CheckUpdate);
            break;
        case PreferencesTab::Appearance: {
            section(u"Theme");
            const double column = std::min(220., width / 2.);
            for (int i = 0; i < 2 && draw; ++i) {
                const auto preview=fitRow(RectF(left+column*i,y,std::min(112.,column-6.),84.),60.);
                const double x=preview.left(),w=preview.width();
                windowTheme::fill(painter,preview,edge,windowTheme::Shape::Compact);
                {   // Draw both theme samples with their own actual palette.
                    ScopedLiteralColors raw(uiCutoutPainter(painter));
                    const auto sampleTheme=i?InterfaceTheme::Dark:InterfaceTheme::Light;
                    const auto sample=[&](UiColorRole role){return resolvedUiColor(role,sampleTheme,prefs.accent);};
                    windowTheme::fill(painter,preview.adjusted(1.,1.,-1.,-1.),sample(UiColorRole::Background),windowTheme::Shape::Compact);
                    painter.fillRect(preview.adjusted(16.,12.,-1.,-1.),sample(UiColorRole::Secondary));
                    windowTheme::fill(painter,preview.adjusted(26.,18.,-10.,-28.),sample(UiColorRole::Background),windowTheme::Shape::Compact);
                    for(int j=0;j<3;++j)windowTheme::fill(painter,RectF(x+33.,y+25.+j*10.,(w-50.)*(j==2?.5:1.),4.),sample(UiColorRole::Title),windowTheme::Shape::Compact);
                    const double half=(w-44.)/2.;
                    windowTheme::fill(painter,RectF(x+26.,y+64.,half,12.),sample(UiColorRole::Accent),windowTheme::Shape::Compact);
                    windowTheme::fill(painter,RectF(x+32.+half,y+64.,half,12.),sample(UiColorRole::Track),windowTheme::Shape::Compact);
                }
                hit(preview.intersected(view.body), Action::PreferencesTheme, i, uiText(i ? u"Dark" : u"Light"), dark == bool(i));
            }
            y += 93.;
            if(draw){
                const auto choices=fitGroup({RectF(left,y,column,34.),RectF(left+column,y,column,34.)},RectF(left,y,width,34.),40.);
                choice(choices[0].left(),choices[0].width(),u"Light",Action::PreferencesTheme,0,!dark,true);
                choice(choices[1].left(),choices[1].width(),u"Dark",Action::PreferencesTheme,1,dark,true);
            }
            y += 44.;
            choice(left, width, u"Enable high-contrast", Action::PreferencesTheme, 2, contrast, false);
            y += 40.;
            if (draw) {
                prefText(painter, RectF(left, y, width, 30.), uiText(u"Accent color"), text);
            }
            if (width < 455.) {
                y += 32.;
            }
            if (draw) {
                const double start=left+(width<455.?0.:std::min(220.,width-230.));
                const auto accentRow=fitRow(RectF(start,y-3.,right-start,36.),80.);
                const double x=accentRow.left();
                const double cell=std::min(46.,accentRow.width()/accentColors.size());
                const double d = std::min(28., cell - 6.);
                for (size_t i = 0; i < accentColors.size(); ++i) {
                    const double cx = x + cell * i + cell / 2.;
                    const RectF circle(cx - d / 2., y + 15. - d / 2., d, d);
                    // A colour swatch is not a radio dot: preserve its real
                    // hue and size, but smoothly fade its separate circular
                    // selection ring via the same reversible scalar timeline.
                    const auto artwork=radioIndicatorArtwork(buttonMotionValue(radioMotionKey(Action::PreferencesAccent,int(i)),int(i)==prefs.accent));
                    if(artwork.ringOpacity>0.) {
                        auto outer=text,inner=surface;
                        outer.setAlpha(int(std::round(outer.alpha()*artwork.ringOpacity)));
                        inner.setAlpha(int(std::round(inner.alpha()*artwork.ringOpacity)));
                        windowTheme::fill(painter,circle.padded(4.),outer,windowTheme::Shape::Track);
                        windowTheme::fill(painter,circle.padded(2.5),inner,windowTheme::Shape::Track);
                    }
                    { ScopedLiteralColors raw(uiCutoutPainter(painter)); windowTheme::fill(painter, circle, Color(accentColors[i]), windowTheme::Shape::Track); }
                    hit(RectF(x + cell * i, y - 3., cell, 36.).intersected(view.body), Action::PreferencesAccent, int(i),
                        uiText(u"Accent color") + u" " + String::number(int(i + 1)), int(i) == prefs.accent);
                }
            }
            y += 40.;
            divider();
            section(u"Toolbars");
            check(u"Compact toolbars", Action::ToggleCompactToolbars, prefs.compactToolbars);
#if !defined(MUSE_LINUX_UI) || defined(MUSE_PACKAGE_FIXTURE_TEST)
#ifdef MUSE_LINUX_UI
            if(std::getenv("MUSE_LINUX_UI_VERIFY_CUTOUT")) {
#endif
            divider();
            section(u"Display cutout");
            for (int mode=0; mode<3; ++mode) {
                constexpr const char16_t* labels[]{u"Adaptive screen layout",u"Decorative cutout margins",u"Classic safe edges"};
                choice(left,width,labels[mode],Action::PreferencesCutout,mode,prefs.cutoutMode==mode,true);
                y+=36.;
            }
#ifdef MUSE_LINUX_UI
            }
#endif
#endif
            divider();
            section(u"Page");
            check(u"Corner rounding", Action::ToggleRoundScorePages, prefs.roundScorePages);
            // PageSection.qml. Follow the same two-column grid until the
            // translated controls need a second line on a phone.
            const double invertWidth = std::max(208., localizedWidth(u"Invert score colors", 12) + 56.);
            const double darkOnlyWidth = localizedWidth(u"Only invert colors in dark theme", 12) + 40.;
            const bool wrapToggle = width < invertWidth + darkOnlyWidth + 12.;
            if (draw) {
                const auto toggle=fitRow(RectF(left,y,wrapToggle?width:invertWidth,34.),48.);
                const double cy = toggle.center().y();
                windowTheme::fill(painter, RectF(toggle.left(), cy - 10., 36., 20.), prefs.invertScore ? accent : field, windowTheme::Shape::Track);
                windowTheme::fill(painter, RectF(toggle.left() + (prefs.invertScore ? 18. : 2.), cy - 8., 16., 16.), windowTheme::fieldColor, windowTheme::Shape::Track);
                prefText(painter, toggle.adjusted(42., 0., 0., 0.), uiText(u"Invert score colors"), text);
                hit(toggle.intersected(view.body), Action::PreferencesInvert, 0, uiText(u"Invert score colors"), prefs.invertScore);
            }
            if (wrapToggle) {
                y += 36.;
            }
            const double second = left + (wrapToggle ? 0. : (invertWidth + 12.));
            choice(second, right - second, u"Only invert colors in dark theme", Action::PreferencesDarkOnly, 0,
                   prefs.onlyInvertInDarkTheme, false, prefs.invertScore);
            y += 36.;

            // ColorAndWallpaperSection.qml, shared by Page and Background.
            for (int target = 0; target < 2; ++target) {
                if (target) {
                    divider();
                    section(u"Background");
                }
                const auto& fill = prefs.fill(target);
                const bool enabled = target || !prefs.shouldInvertScore();
                const double x = left + std::clamp(width - 250., 112., 220.);
                const double w = std::min(250., right - x);
                const auto chip=fitRow(RectF(x,y+2.,std::min(112.,w),30.),32.);
                choice(left, x - left - 6., u"Color", Action::PreferencesColor, target, !fill.useImage, true, enabled);
                if (draw) {
                    windowTheme::field(painter,chip,edge,field);
                    if(enabled&&!fill.useImage){ScopedLiteralColors raw(uiCutoutPainter(painter));windowTheme::fill(painter,chip.adjusted(1.,1.,-1.,-1.),fill.color());}
                    if (enabled && !fill.useImage) {
                        hit(chip.intersected(view.body), Action::PreferencesColorEditor, target,
                            uiText(target ? u"Background color" : u"Page color"), view.colorEditor == target);
                    }
                }
                y += 42.;
                if (enabled && !fill.useImage && view.colorEditor == target) {
                    constexpr const char16_t* channels[] { u"Red", u"Green", u"Blue" };
                    for (int i = 0; i < 3; ++i) {
                        if (draw) {
                            const int value = (fill.rgb >> (16 - 8 * i)) & 255;
                            const auto cells=fitGroup({RectF(left,y,65.,30.),RectF(left+68.,y,width-182.,30.),RectF(right-100.,y,100.,30.)},RectF(left,y,width,30.),30.);
                            const auto track=cells[1];
                            const double dx = track.width() * value / 255.;
                            prefText(painter, cells[0], uiText(channels[i]), text);
                            windowTheme::fill(painter, RectF(track.left(), y + 13., track.width(), 4.), field, windowTheme::Shape::Track);
                            windowTheme::fill(painter, RectF(track.left(), y + 13., dx, 4.), accent, windowTheme::Shape::Track);
                            windowTheme::fill(painter, RectF(track.left() + dx - 7., y + 8., 14., 14.), accent, windowTheme::Shape::Track);
                            view.colorTracks[i] = track.intersected(view.body);
                            drawFormStepper(painter,buttons,cells[2],String::number(value),
                                            Action::PreferencesChannel,-i-1,i+1,true,value>0,value<255,{},false,view.body,controls);
                        }
                        y += 38.;
                    }
                    if (draw) {
                        char hex[8];
                        std::snprintf(hex, sizeof(hex), "#%06X", unsigned(fill.rgb));
                        prefText(painter, RectF(left, y, 78., 30.), String::fromAscii(hex), text);
                        button(RectF(right - 96., y, 96., 30.), u"Reset", Action::PreferencesFillReset, target, false, true, view.body);
                    }
                    y += 40.;
                }
                choice(left, x - left - 6., u"Image", Action::PreferencesWallpaper, target, fill.useImage, true, enabled);
                if (draw) {
                    const auto path=fitRow(RectF(x,y+2.,w,30.),72.);
                    const bool active = enabled && fill.useImage;
                    const RectF browse(path.right() - 30., path.top(), 30., 30.);
                    const auto filename = path.adjusted(0., 0., -40., 0.);
                    const auto name = fill.customWallpaper.empty() ? String::fromAscii(wallpaperFiles[fill.wallpaper]) : uiText(u"Custom image");
                    drawFormField(painter,filename,active?name:String(),active,FormAffordance::Choice,
                                  active&&view.imageEditor==target,controls);
                    windowTheme::fill(painter,browse,controls.button);
                    prefIcon(painter, browse, Icon::OPEN_FILE, active ? text : edge);
                    if (active) {
                        hit(filename.intersected(view.body), Action::PreferencesWallpaper, target, name, view.imageEditor == target);
                        hit(browse.intersected(view.body), Action::PreferencesBrowseWallpaper, target, uiText(u"Choose image file"));
                    }
                }
                y += 42.;
                if (enabled && fill.useImage && view.imageEditor == target) {
                    const int columns = width >= 440. ? 4 : 2;
                    const double cell = width / columns;
                    if (draw) {
                        for (int i = 0; i < int(wallpaperFiles.size()); ++i) {
                            const auto tile=fitRow(RectF(left+cell*(i%columns),y+(i/columns)*74.,cell-6.,66.),36.);
                            const auto name = String::fromAscii(wallpaperFiles[i]);
                            windowTheme::fill(painter, tile, fill.customWallpaper.empty() && fill.wallpaper == i ? windowTheme::selected : field, windowTheme::Shape::Control);
                            if (const auto* image = view.previews[i]) {
                                painter.drawTiledPixmap(tile.adjusted(2., 2., -2., -24.), *image);
                            }
                            prefText(painter, RectF(tile.left(), tile.bottom() - 24., tile.width(), 24.), name,
                                     text, false, AlignCenter);
                            hit(tile.intersected(view.body), Action::PreferencesImage, i, name, fill.customWallpaper.empty() && fill.wallpaper == i);
                        }
                    }
                    y += 74. * ((wallpaperFiles.size() + columns - 1) / columns);
                }
            }
            divider();
            if (!prefs.shouldInvertScore() && !prefs.paper.useImage) {
                check(u"Warm paper", Action::PreferencesPaper, prefs.paper.rgb == warmPaper);
            }
            section(u"Interface scale");
            if (!draw) scaleRow=y-top;
            if (draw) {
                const auto rowRect=fitRow(RectF(left,y,width,30.),100.);
                const RectF track(rowRect.left()+8.,y,std::max(1.,rowRect.width()-72.),30.);
                drawInterfaceScaleControl(painter,track,prefs);
                slider=track.intersected(view.body);
            }
            y += 42.;
            divider();
            command(u"Desktop size (1:1 pixels)", Action::DesktopDensity, prefs.scale != 0);
            command(u"Reset appearance to default", Action::PreferencesRestoreAppearance);
            break;
        }
        case PreferencesTab::Canvas:
            section(u"Zoom");
            number(u"Default zoom", Action::PreferencesZoom, prefs.defaultZoom, u"%", 5, 25, 400);
            number(u"Mouse zoom precision", Action::PreferencesPrecision, prefs.zoomPrecision, {}, 1, 1, 20);
            divider();
            section(u"Windows & tabs");
            check(u"Swipe tabs to close", Action::ToggleWindowGestures, prefs.windowGestures);
            for (auto title : { u"Double-tap title to close", u"Pinch or drag an edge", u"Drag title to an edge or corner to dock" }) {
                if (draw) {
                    label(painter, RectF(left, y, width, 24.), title, 12, text);
                }
                y += 24.;
            }
            break;
        case PreferencesTab::Save:
            section(u"Auto save");
            number(u"Auto save every", Action::PreferencesInterval, prefs.recoverySeconds, uiText(u" s"), 30, 30, 1800);
            break;
        case PreferencesTab::NoteInput:
            section(u"Note preview");
            check(u"Audition notes", Action::PreferencesAudition, prefs.auditionNotes);
            y += 7.;
            number(u"Playback duration", Action::PreferencesDuration, prefs.previewMs, uiText(u" ms"), 10, 50, 2000);
            divider();
            section(u"MIDI devices");
            command(u"MIDI input…", Action::PreferencesMidi);
            break;
        case PreferencesTab::Score:
            section(u"Playback");
            check(u"Follow playback", Action::PreferencesFollow, prefs.followPlayback);
            break;
        case PreferencesTab::Audio:
            section(u"Audio");
            if (draw) {
                prefText(painter, RectF(left, y, width, 30.), uiText(u"Audio driver"), text);
                prefText(painter, RectF(left + std::min(220., width - 65.), y, 65., 30.), u"OpenAL", text);
            }
            y += 38.;
            divider();
            section(u"Sounds");
            command(allSoundsInstalled ? u"All sounds installed" : u"Download all sounds", Action::SoundLibraryAll, !allSoundsInstalled);
            command(u"Components", Action::SoundLibrary);
            divider();
            section(u"MIDI devices");
            command(u"MIDI input…", Action::PreferencesMidi);
            command(u"Audio output…", Action::AudioRoute);
            check(u"Pause when headphones disconnect", Action::PrefOption, prefs.pauseUnplugged, 6);
            command(u"Install SoundFont…", Action::InstallBank);
            check(u"Use installed SoundFont", Action::UseBank, prefs.useBank);
            break;
        case PreferencesTab::Midi:
            section(u"MIDI devices");
            command(u"MIDI input…", Action::PreferencesMidi);
            check(u"Preview incoming MIDI notes", Action::PrefOption, prefs.midiPreview, 7);
            break;
        case PreferencesTab::Percussion:
            section(u"Percussion");
            check(u"Preview percussion pads", Action::PrefOption, prefs.percussionPreview, 4);
            command(u"Drumset…", Action::PrefOption);
            break;
        case PreferencesTab::Import:
            section(u"MIDI and KAR");
            check(u"Choose tracks on import", Action::PrefOption, prefs.askMidi, 1);
            check(u"Import lyrics", Action::PrefOption, prefs.midiLyrics, 2);
            command(prefs.midiGrid == 8 ? u"Quantization 1/8" : prefs.midiGrid == 16 ? u"Quantization 1/16"
                    : prefs.midiGrid == 32 ? u"Quantization 1/32" : u"Quantization 1/64", Action::MidiGrid);
            break;
        case PreferencesTab::Folders:
            section(u"Scores");
            command(u"Downloads", Action::SystemFolder);
            command(u"Open score…", Action::OpenScore);
            divider();
            section(u"Sounds");
            command(u"Install SoundFont…", Action::InstallBank);
            command(u"Components", Action::SoundLibrary);
            break;
        case PreferencesTab::Braille:
            section(u"Braille input");
            check(u"Short values", Action::PrefOption, prefs.shortBraille, 3);
            break;
        case PreferencesTab::Video:
            section(u"Getting started");
            check(u"Open video lessons in browser", Action::PrefOption, prefs.showVideo, 5);
            break;
        case PreferencesTab::Shortcuts:
            section(u"Keyboard Shortcuts");
            command(u"Search",Action::PreferencesShortcut,true,-1);
            for(auto action:{-2,-3})command(action==-2?u"Clear":u"Reset to default",Action::PreferencesShortcut,bool(view.shortcutSelected),action);
            command(u"Add",Action::PreferencesShortcut,bool(view.shortcutSelected),-6);
            command(u"Import",Action::PreferencesShortcut,true,-4);
            command(u"Export",Action::PreferencesShortcut,true,-5);
            if(view.shortcutError&&!view.capture){
                if(draw)prefText(painter,fitRow(RectF(left,y,width,24.)),uiOriginal(u"musescore",u"global",u"Error"),text,true);
                y+=39.;
            }
            for (size_t i = 0; i < view.shortcuts.size(); ++i) {
                const auto& entry=view.shortcuts[i];
                auto title=entry.originalContext&&*entry.originalContext?uiOriginal(u"musescore",entry.originalContext,entry.name)
                                 :entry.managed?String(entry.name):uiText(entry.name);
                if(entry.originalContext&&*entry.originalContext){
                    // Qt action labels carry '&' mnemonic markers, which are
                    // not literal visible text in the shortcut preferences.
                    const auto source=title.toStdU16String();
                    std::u16string clean;
                    for(size_t c=0;c<source.size();++c){
                        if(source[c]==u'&'){
                            if(c+1<source.size()&&source[c+1]==u'&'){clean+=u'&';++c;}
                            continue;
                        }
                        clean+=source[c];
                    }
                    title=String(clean.c_str());
                }
                // Several original actions use parameterized TranslatableString
                // titles rather than a literal in UiAction. Restore those exact
                // action-context identities, not the technical action ID.
                const auto code=shortcutCode(entry,i);
                const auto actionTitle=[&](std::u16string_view source){return originalDesktopActionTitle(source);};
                if((code.starts_with("note-")||code.starts_with("chord-")||code.starts_with("insert-"))
                    &&code.size()==code.find('-')+2&&code.back()>='a'&&code.back()<='g'){
                    const char16_t pitch[]{char16_t(u'A'+code.back()-'a'),0};
                    const auto note=uiOriginal(u"musescore",u"action",pitch);
                    title=uiOriginal(u"musescore",u"action",code.starts_with("note-")?u"Enter note %1":
                        code.starts_with("chord-")?u"Add %1 to chord":u"Insert %1").arg(note);
                }else if(code.starts_with("fret-")){
                    const auto number=code.substr(5);int fret=-1;
                    const auto parsed=std::from_chars(number.data(),number.data()+number.size(),fret);
                    if(parsed.ec==std::errc()&&parsed.ptr==number.data()+number.size()&&fret>=0&&fret<=14)
                        title=uiOriginal(u"musescore",u"action",u"Fret %1 (TAB)").arg(fret);
                }else if(code=="toggle-braille-panel")title=actionTitle(u"&Braille");
                else if(code=="play-from-selection")title=actionTitle(u"Play from selection");
                else if(code=="fullscreen")title=actionTitle(u"Full screen");
                else if(code=="toggle-percussion-panel")title=actionTitle(u"Percussion");
                else if(code=="masterpalette")title=actionTitle(u"&Master palette…");
                else if(code=="action://cancel")title=uiOriginal(u"musescore",u"global",u"Cancel");
                else if(code=="notation-context-menu")title=uiOriginal(u"musescore",u"notation/timeline",u"Context menu");
                const auto query=view.shortcutQuery.toLower();
                if(!query.empty()&&!title.toLower().contains(query)
                    &&!shortcutSequenceLabel(entry).toLower().contains(query)
                    &&!String::fromUtf8(std::string(shortcutCode(entry,i))).toLower().contains(query))continue;
                if (draw) {
                    const auto& entry = view.shortcuts[i];
                    const RectF itemBase(left,y,width,stacked?56.:36.);
                    const auto item=fitRow(itemBase,80.);
                    const bool adjusted=item!=itemBase;
                    const double keyWidth=adjusted?std::min(150.,item.width()*.45):150.;
                    const double keyInset=adjusted?std::min(155.,item.width()*.45):155.;
                    const double labelReserve=adjusted?std::min(160.,item.width()*.45):160.;
                    const bool selected = view.shortcutSelected == i;
                    if (selected) {
                        windowTheme::fill(painter, item.adjusted(1., 1., -1., -1.), windowTheme::selected);
                    }
                    auto key=view.capture==i?(view.shortcutError?uiText(u"Shortcut in use"):uiOriginal(u"musescore",u"shortcuts",u"Type to set shortcut")):shortcutSequenceLabel(entry);
                    if(!entry.supported)key+=u" · "+uiOriginal(u"musescore",u"extensions",u"Disabled");
                    prefText(painter, RectF(item.left()+4.,y,std::max(1.,item.width()-(stacked?6.:labelReserve)),stacked?28.:36.), title, entry.supported?text:windowTheme::disabled);
                    prefText(painter, RectF(item.right()-keyInset,y+(stacked?25.:0.),keyWidth,stacked?28.:36.), key, text, false, AlignRight | AlignVCenter);
                    painter.fillRect(RectF(left, item.bottom() - 1., width, 1.), edge);
                    if(entry.supported)hit(item.intersected(view.body),Action::PreferencesShortcut,int(i),title+u" "+key,selected);
                }
                y += stacked ? 56. : 36.;
            }
            y += 15.;
            command(u"Reset shortcuts", Action::PreferencesShortcutReset);
            break;
        case PreferencesTab::Advanced:
            section(u"Services");
            command(u"Diagnostics…", Action::Diagnostics);
            command(u"Check for updates…", Action::CheckUpdate);
            command(u"MuseScore Studio Handbook", Action::Handbook);
            break;
        case PreferencesTab::Count: break;
        }
        return y + 12. - top;
    };
    view.maxScroll = std::max(0., layout(false) - height);
    if(view.revealInterfaceScale&&view.tab==PreferencesTab::Appearance) {
        view.scroll=std::max(scaleRow+34.-height,std::min(view.scroll,scaleRow-4.));
        view.revealInterfaceScale=false;
    }
    view.scroll = std::clamp(view.scroll, 0., view.maxScroll);
    painter.save();
    painter.setClipRect(view.body);
    layout(true);
    drawListScrollBar(painter, view.body, view.maxScroll + height, view.scroll, &buttons);
    painter.restore();
    view.languageMenu = {};
    if (view.languageCursor >= 0 && language.isValid()) {
        buttons.clear();
        hit(screen, Action::PreferencesPopupClose, 0, {});
        const auto codes = offeredLanguages();
        const double languageContentHeight = codes.size() * row;
        const double menuHeight = std::min(languageContentHeight, height);
        const double maxLanguageScroll = std::max(0., languageContentHeight - menuHeight);
        if (view.revealLanguage) {
            const auto position = std::find(codes.begin(),codes.end(),InterfaceLanguage(view.languageCursor));
            const double cursorY = (position==codes.end()?0:position-codes.begin()) * row;
            view.languageScroll = std::max(cursorY + row - menuHeight, std::min(view.languageScroll, cursorY));
            view.revealLanguage = false;
        }
        view.languageScroll = std::clamp(view.languageScroll, 0., maxLanguageScroll);
        const double menuY = std::clamp(language.bottom(), top, std::max(top, bottom - menuHeight));
        const RectF menu(language.left(), menuY, language.width(), menuHeight);
        view.languageMenu = menu;
        windowTheme::menuFrame(painter, menu.padded(1.));
        windowTheme::field(painter, menu, edge, base, windowTheme::Shape::Menu);
        painter.save();
        painter.setClipRect(menu);
        for (size_t index = 0; index < codes.size(); ++index) {
            const int i=int(codes[index]);
            const auto option=fitRow(RectF(menu.left(),menuY+index*row-view.languageScroll,
                               menu.width()-(maxLanguageScroll>0.?scrollRailInset:0.),row),36.);
            if (!option.intersects(menu)) continue;
            if (view.languageCursor == i) {
                windowTheme::fill(painter, option.adjusted(4., 2., -4., -2.), windowTheme::active);
            }
            if (int(prefs.language) == i) {
                prefIcon(painter, RectF(option.left(), option.top(), 25., row), Icon::TICK, text);
            }
            prefText(painter, option.adjusted(26., 0., -4., 0.), interfaceLanguageDisplayName(static_cast<InterfaceLanguage>(i)), text);
            hit(option.intersected(menu), Action::PreferencesLanguage, i, interfaceLanguageDisplayName(static_cast<InterfaceLanguage>(i)), int(prefs.language) == i);
        }
        drawListScrollBar(painter, menu, languageContentHeight, view.languageScroll, &buttons);
        painter.restore();
    }
    if (view.saveError || view.languageError) {
        windowTheme::fillRadius(painter, RectF(panel.left() + 1., panel.top() + 1., panel.width() - 2., 30.), base, windowTheme::windowRadius - 1., windowTheme::TopCorners);
        label(painter, RectF(panel.left() + 8., panel.top(), panel.width() - 16., 31.), view.languageError ? u"Language pack unavailable" : u"Could not save interface preferences", 12, text);
    }
    return slider;
}

WindowOverviewControls drawWindowOverview(Painter& painter, std::vector<EditorButton>& buttons, const RectF& screen,
                                 const String& title, std::span<const WindowPart> parts, std::span<const WindowPanel> panels,
                                 double& scroll, double& panelScroll, const RectF& panel)
{
    openDialog(painter, buttons, screen, panel, uiText(u"Windows & Tabs"), Action::WindowOverviewClose);
    const double split = panel.left() + panel.width() * .56;
    const double footerTop = panel.bottom() - 43.;
    const double left = panel.left() + 12.;
    const double tabsWidth = split - left - 9.;
    const double panelLeft = split + 11.;
    const double panelWidth = panel.right() - panelLeft - 10.;
    const double bodyTop = panel.top() + 48.;
    painter.fillRect(RectF(split, panel.top() + 45., 1., footerTop - panel.top() - 45.), rule);
    label(painter, RectF(left, bodyTop, tabsWidth, 24.), u"Score & parts", 13, quiet);
    label(painter, RectF(panelLeft, bodyTop, panelWidth, 24.), u"Panels", 13, quiet);

    const double y = bodyTop + 25.;
    textButton(painter, buttons, RectF(left, y, tabsWidth, 32.), title.empty() ? uiText(u"Full score") : title,
               Action::WindowPartOpen, -1, false, true, true);
    WindowOverviewControls controls;
    const double scrollTop = y + 37.;
    const double scrollBottom = footerTop - 6.;
    controls.scrollArea = RectF(left, scrollTop, tabsWidth, std::max(0., scrollBottom - scrollTop));
    constexpr double rowHeight = 32.;
    scroll = std::clamp(scroll, 0., std::max(0., parts.size() * rowHeight - controls.scrollArea.height()));
    if (controls.scrollArea.isValid()) {
        painter.save();
        painter.setClipRect(controls.scrollArea);
        const auto first = static_cast<size_t>(scroll / rowHeight);
        for (size_t index = first; index < parts.size(); ++index) {
            const double rowTop = scrollTop + index * rowHeight - scroll;
            if (rowTop >= scrollBottom) {
                break;
            }
            const auto& part = parts[index];
            const RectF base(left,rowTop,listScrollContent(controls.scrollArea,parts.size()*rowHeight).width(),rowHeight-2.);
            const auto fitted=uiFitRow(painter,base,80.);
            const auto row=fitted.isValid()?fitted:base;
            textButton(painter, buttons, row.adjusted(0., 0., -64., 0.), part.name, Action::WindowPartOpen,
                       static_cast<int>(index), part.active, true, true, controls.scrollArea);
            textButton(painter, buttons, RectF(row.right() - 62., row.top(), 62., row.height()), part.open ? u"Close" : u"Open",
                       part.open ? Action::PartTabClose : Action::WindowPartOpen, static_cast<int>(index),
                       false, true, false, controls.scrollArea);
        }
        drawListScrollBar(painter, controls.scrollArea, parts.size() * rowHeight, scroll, &buttons);
        painter.restore();
    }
    controls.panelScrollArea = RectF(panelLeft, y, panelWidth, std::max(0., scrollBottom - y));
    constexpr double panelRowHeight = 29.;
    if (controls.panelScrollArea.isValid()) {
        const RectF& viewport = controls.panelScrollArea;
        const double contentHeight = panels.size() * panelRowHeight;
        panelScroll = std::clamp(panelScroll, 0., std::max(0., contentHeight - viewport.height()));
        painter.save();
        painter.setClipRect(viewport);
        for (size_t index = static_cast<size_t>(panelScroll / panelRowHeight); index < panels.size(); ++index) {
            const double top = y + index * panelRowHeight - panelScroll;
            if (top >= viewport.bottom()) {
                break;
            }
            const auto& entry = panels[index];
            const RectF base(panelLeft,top,listScrollContent(viewport,contentHeight).width(),panelRowHeight);
            const auto fitted=uiFitRow(painter,base,36.);
            const auto row=fitted.isValid()?fitted:base;
            textButton(painter, buttons, row, entry.title, entry.toggle, entry.argument, entry.visible, true, true, viewport);
            if (entry.visible) {
                const PointF center(row.right() - 13., row.center().y());
                PainterPath tick;
                tick.moveTo(center.x() - 4., center.y());
                tick.lineTo(center.x() - 1., center.y() + 3.);
                tick.lineTo(center.x() + 4., center.y() - 3.);
                painter.strokePath(tick, Pen(blue, 1.5));
            }
        }
        drawListScrollBar(painter, viewport, contentHeight, panelScroll, &buttons);
        painter.restore();
    }
    painter.fillRect(RectF(panel.left(), footerTop, panel.width(), 1.), rule);
    textButton(painter, buttons, RectF(panel.left() + 11., footerTop + 6., 114., 31.), u"Close score…", Action::WindowScoreClose);
    textButton(painter, buttons, RectF(panel.right() - 90., footerTop + 6., 68., 31.), u"Done", Action::WindowOverviewClose, 0, true);
    return controls;
}
}
