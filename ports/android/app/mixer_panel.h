// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <array>
#include <initializer_list>

#include "editor_menus.h"
#include "window_theme.h"
#include "form_controls.h"
#include "openal_playback.h"
#include "project_mixer.h"
#include "mixer_meter.h"
#include "gles_painter.h"
#include "ui_cutout_controls.h"

namespace muse::android {
struct MixerFader {
    RectF bounds;
    size_t track;
    int kind; // 0 gain, 1 balance, 2 and 3 sends
    float initial;
    RectF travel;
};

class MixerView
{
    static bool sourceEnglish()
    {
        const auto locale = activeInterfaceLanguageCode();
        return locale == "en" || locale == "en_US" || locale == "en_GB";
    }
    static String categoryName(const MixerCategory& group)
    {
        if (sourceEnglish()) return String(group.name);
        return group.instrumentAlias ? uiInstrument(String(group.instrumentAlias)) : uiText(group.name);
    }
    static String presetName(const MixerPreset& preset)
    {
        const auto name = String::fromUtf8(preset.name);
        if (sourceEnglish()) return name;
        // Exact instrument aliases for spelling/abbreviation differences.
        // Untranslated SoundFont-defined patch names are intentionally kept;
        // collapsing two distinct patches to a generic name is misleading.
        struct Alias { const char* source; const char16_t* key; };
        static constexpr Alias aliases[] {
            {"Honky-Tonk Piano", u"Honky Tonk Piano"}, {"Cello", u"Violoncello"},
            {"Soprano Sax", u"Soprano Saxophone"}, {"Alto Sax", u"Alto Saxophone"},
            {"Tenor Sax", u"Tenor Saxophone"}, {"Baritone Sax", u"Baritone Saxophone"},
            {"12-String Guitar", u"12-string Guitar"}, {"Fretless Bass", u"Fretless Electric Bass"},
            {"French Horns", u"Horns"}, {"Agogo", u"Agogô Bells"},
            {"Woodblock", u"Wood Blocks"}, {"Taiko Drum", u"Taiko"},
            {"Marching Snare", u"Marching Snare Drum"}, {"Marching Bass", u"Marching Bass Drums"},
            {"Marching Tenor", u"Marching Tenor Drums"}
        };
        for (const auto& alias : aliases) if (std::string_view(preset.name) == alias.source) {
            const auto key = String(alias.key);
            const auto translated = uiInstrument(key);
            return translated == key ? name : translated;
        }
        // A few patch metadata labels match the original instrument context
        // exactly but aren't included in the shorter native picker dictionary.
        if (std::string_view(preset.name) == "Marimba")
            return uiOriginal(u"instruments", u"engraving/instruments", u"Marimba", u"marimba longName");
        return uiInstrument(name);
    }
    enum Section { Sound, Effects, Sends, Pan, Fader, Meters, Name, Aux1, Aux2, Send2, Count };
    static constexpr const char16_t* sections[] {
        u"Sound", u"Audio FX", u"Aux sends", u"Pan", u"Volume", u"Level meters", u"Name",
        u"Reverb", u"Aux 2", u"Aux 2 send"
    };
    // The upper half of the fader covers the fine adjustment range from -12 to +12 dB.
    static double position(double gain)
    {
        if (gain <= .001) {
            return 0.;
        }
        const double db = std::min(12., 20. * std::log10(gain));
        return db < -12. ? (db + 60.) / 96. : .75 + db / 48.;
    }

public:
    std::array<bool, Count> visible { true, true, true, true, true, true, true };
    double scrollX = 0., scrollY = 0.;
    size_t track = 0, slot = 0;

    static float gain(double value)
    {
        const double db = value < .5 ? value * 96. - 60. : (value - .75) * 48.;
        return value <= 0. ? 0.f : std::abs(db) < .35 ? 1.f : float(std::pow(10., std::min(12., db) / 20.));
    }

    std::vector<EditorMenuChoice> choices(EditorMenu menu, const ScorePlayback& score,
                                          const ProjectMixer& project, const std::vector<MixerTrackSettings>& tracks) const
    {
        std::vector<EditorMenuChoice> rows;
        if (menu == EditorMenu::MixerOptions) {
            for (int i = 0; i < Count; ++i) {
                rows.push_back({ sections[i], Action::MixerSection, true, {}, visible[i], i, i == Aux1 });
            }
        } else if (track < tracks.size() && (menu == EditorMenu::MixerFxMenu || menu == EditorMenu::MixerMuse || menu == EditorMenu::MixerNative)) {
            const auto fx = tracks[track].fx[slot];
            if (menu == EditorMenu::MixerMuse) {
                return { { u"Muse Reverb", Action::MixerEffect, true, {}, fx == MixerFx::Reverb || fx == MixerFx::Bypassed, int(MixerFx::Reverb) } };
            }
            if(menu==EditorMenu::MixerNative) {
                for(auto candidate:nativeMixerEffects)
                    rows.push_back({nativeMixerEffectName(candidate),Action::MixerEffect,true,{},
                                    nativeFxKind(fx)==nativeFxKind(candidate),int(candidate)});
                return rows;
            }
            rows = {
                { u"No effect", Action::MixerEffect, true, {}, fx == MixerFx::Empty },
                { u"Settings", Action::MixerReverbOpen, fx != MixerFx::Empty && (!isVst3(fx)||bool(tracks[track].vst3[slot].resolved)) },
                { u"Muse", Action::MenuSubmenu, true, {}, false, int(EditorMenu::MixerMuse) },
                { u"Native effects", Action::MenuSubmenu, true, {}, isNativeFx(fx), int(EditorMenu::MixerNative) },
                { u"Bypass", Action::MixerEffect, fx != MixerFx::Empty, {}, !activeEffect(fx),
                  int(toggleEffect(fx)), true }
            };
        } else if (track < score.trackIds.size()) {
            const auto found = project.presets.find(score.trackIds[track]);
            const int current = found == project.presets.end() ? -1 : found->second;
            if (menu == EditorMenu::MixerSound) {
                return {
                    { u"Automatic", Action::MixerSound, true, {}, current == -1, -1 },
                    { u"MS Basic", Action::MenuSubmenu, true, {}, current != -1, int(EditorMenu::MixerBank) },
                    { u"Components", Action::SoundLibrary, true, {}, false, 0, true }
                };
            }
            if (menu == EditorMenu::MixerBank || mixerCategoryMenu(menu)) {
                const auto group = mixerMenuGroup(menu);
                if (group == MixerSoundGroup::Root) {
                    rows.push_back({ u"Automatic", Action::MixerSound, true, {}, current == -1, -1 });
                }
                for (const auto& category : mixerCategories) {
                    if (category.parent != group) continue;
                    rows.push_back({ u"", Action::MenuSubmenu, true, {}, mixerGroupContains(category.id, current),
                                     int(mixerMenu(category.id)), false, categoryName(category) });
                }
                if (const auto* category = mixerCategory(group)) {
                    for (int code : category->programs) {
                        if (const auto* preset = mixerPreset(code)) {
                            rows.push_back({ u"", Action::MixerSound, true, {}, current == code, code,
                                             false, presetName(*preset) });
                        }
                    }
                }
            }
        }
        return rows;
    }

    void render(draw::Painter& painter, GlesPainter& provider, std::vector<EditorButton>& buttons, const RectF& panel,
                const ScorePlayback& score, const ProjectMixer& project, const std::vector<MixerTrackSettings>& tracks,
                const OpenAlPlayback& audio, std::vector<MixerFader>& controls, const std::optional<MixerFader>& drag)
    {
        using namespace draw;
        const Color text(windowTheme::title), line(windowTheme::stroke), blue(windowTheme::active), bg(windowTheme::background), off(windowTheme::track);
        const size_t n = score.trackNames.size();
        const double gutter = panel.width() > 290. ? 98. : 36.;
        constexpr double width = 109.;
        const double foot = visible[Name] ? 52. : 28.;
        const RectF view = panel.adjusted(gutter, 0., 0., 0.);
        if (!view.isValid() || tracks.size() != n + mixerBusCount) {
            return;
        }
        painter.fillRect(panel, bg);
        size_t slots = 1;
        for (size_t i = 0; i < tracks.size(); ++i) {
            if ((i == n + 1 && !visible[Aux1]) || (i == n + 2 && !visible[Aux2])) {
                continue;
            }
            const auto& strip = tracks[i];
            for (size_t j = 0; j < mixerSlots; ++j) {
                if (strip.fx[j] != MixerFx::Empty) {
                    slots = std::max(slots, std::min(j + 2, mixerSlots));
                }
            }
        }
        const double sound = visible[Sound] ? 34. : 0.;
        const double fx = visible[Effects] ? 32. * slots : 0.;
        const double sends = visible[Sends] ? 33. * (1 + visible[Send2]) : 0.;
        const double pan = visible[Pan] ? 36. : 0.;
        const double header = 8. + sound + fx + sends + pan;
        const double travel = visible[Fader] || visible[Meters] ? std::max(122., panel.height() - header - foot - 26.) : 0.;
        const double total = header + travel + 26. + foot;
        const double span = (n + 2 + visible[Aux1] + visible[Aux2]) * width;
        const auto safeSpans = uiRowIntervals(painter, panel);
        const bool cutout = !(safeSpans.size()==1 && safeSpans.front()==panel);
        double safeWidth=0.;
        for (const auto& safe : safeSpans) safeWidth+=safe.width();
        // A blocked channel can always be scrolled out from behind the camera,
        // including the final strip at the right boundary.
        const double scrollTail = cutout ? std::max(width, panel.width()-safeWidth) : 0.;
        scrollX = std::clamp(scrollX, 0., std::max(0., span - view.width() + scrollTail));
        scrollY = std::clamp(scrollY, 0., std::max(0., total - view.height() + (cutout ? std::min(view.height(), 64.) : 0.)));
        const double top = view.top() - scrollY;
        const double bottom = top + total;
        const double yGain = top + header + 12.;
        painter.save();
        painter.setClipRect(panel);
        RectF options = uiFitControl(painter,RectF(panel.left()+2.,panel.top(),30.,26.),20.,20.);
        if(!options.isValid()) {
            const auto lane=uiFitControl(painter,RectF(panel.left()+2.,panel.top(),gutter-4.,panel.height()),20.,26.);
            if(lane.isValid())options=RectF(lane.left(),lane.top(),std::min(30.,lane.width()),26.);
        }
        if (gutter > 40.) {
            auto row = [&](Section section, double y) {
                if (visible[section]) {
                    const auto bounds=uiFitRow(painter,RectF(panel.left(), y, gutter - 10., 26.),24.);
                    if(bounds.isValid()) {
                        auto labelBounds=bounds;
                        if(cutout&&options.isValid()&&labelBounds.intersected(options).isValid())
                            labelBounds=labelBounds.adjusted(std::max(0.,options.right()-labelBounds.left()+2.),0.,0.,0.);
                        if(labelBounds.isValid()) label(painter,labelBounds,sections[section],12,text,AlignRight|AlignVCenter);
                    }
                }
            };
            row(Sound, top + 8.);
            row(Effects, top + 8. + sound);
            row(Sends, top + 8. + sound + fx);
            row(Pan, top + 8. + sound + fx + sends);
            row(Name, bottom - 26.);
        }
        if(options.isValid())textButton(painter, buttons, options, u"…", Action::MixerOptions,
                   0, false, true, false, panel);
        painter.setClipRect(view);
        double x = view.left() - scrollX;
        for (size_t i = 0; i < tracks.size(); ++i) {
            const bool part = i < n;
            const bool master = i == n + size_t(MixerBus::Master);
            if ((i == n + 1 && !visible[Aux1]) || (i == n + 2 && !visible[Aux2])) {
                continue;
            }
            const double left = x;
            x += width;
            if (x < view.left() || left >= view.right()) {
                continue;
            }
            const auto& strip = tracks[i];
            painter.fillRect(RectF(left, view.top(), 1., view.height()), line);
            auto fit = [&](const RectF& rect,double minW=20.,double minH=20.) {
                return cutout?uiFitControl(painter,rect,std::min(minW,rect.width()),std::min(minH,rect.height())):rect;
            };
            auto row = [&](std::initializer_list<RectF> preferred,double y,double h,double minW=20.) {
                std::array<RectF,2> result{};
                if(cutout) {
                    const auto fitted=uiFitControls(painter,std::vector<RectF>(preferred),RectF(left+2.,y,width-4.,h),minW);
                    std::copy(fitted.begin(),fitted.end(),result.begin());
                } else std::copy(preferred.begin(),preferred.end(),result.begin());
                return result;
            };
            auto key = [&](RectF rect, const String& title, Action action, int arg, bool active) {
                if (!rect.isValid() || !rect.intersected(view).isValid()) {
                    return;
                }
                drawToggleSurface(painter,rect,action,arg,active,true,blue,off);
                textButton(painter, buttons, rect, title, action, arg, false, true, false, view);
            };
            auto knob = [&](const RectF& bounds, int kind, float value) {
                if(!bounds.isValid()||!bounds.intersected(view).isValid())return;
                const auto center=bounds.center();
                const double cx=center.x(),cy=center.y();
                const double radius=std::min({12.,bounds.width()*.5,bounds.height()*.5});
                const double angle = (kind == 1 ? value : 2 * value - 1) * 2.36;
                painter.setBrush(bg);
                painter.setPen(Pen(line, 4.));
                painter.drawEllipse(RectF(cx-radius,cy-radius,2*radius,2*radius));
                painter.setPen(Pen(windowTheme::scrollbar, 1.5));
                painter.drawEllipse(RectF(cx-radius+2.,cy-radius+2.,2*radius-4.,2*radius-4.));
                painter.setPen(Pen(text, 2.));
                painter.drawLine(PointF(cx,cy),PointF(cx+(radius-4.)*std::sin(angle),cy-(radius-4.)*std::cos(angle)));
                controls.push_back({bounds.intersected(view),i,kind,value,{}});
            };
            double y = top + 8.;
            if (visible[Sound] && part) {
                String title(u"MS Basic");
                if (i < score.trackIds.size()) {
                    if (auto it = project.presets.find(score.trackIds[i]); it != project.presets.end()) {
                        if (const auto* preset = mixerPreset(it->second))
                            title = presetName(*preset);
                    }
                }
                const RectF soundField=fit(RectF(left+6.,y,96.,26.),32.);
                drawFormField(painter,soundField,title,true,FormAffordance::Choice);
                formHit(buttons,soundField,Action::MixerSound,-2-int(i),title,true,view);
            }
            y += sound;
            for (size_t j = 0; j < slots && visible[Effects]; ++j) {
                const auto effect = strip.fx[j];
                const bool used = effect != MixerFx::Empty;
                const int index = int(i * mixerSlots + j);
                if (used) {
                    const auto cells=row({RectF(left+6.,y,23.,24.),RectF(left+30.,y,72.,24.)},y,24.);
                    const auto toggle=cells[0],title=cells[1];
                    if(toggle.isValid()) {
                        windowTheme::fill(painter, toggle, off, windowTheme::Shape::Compact);
                        iconButton(painter, buttons, toggle, ui::IconCode::Code::BYPASS, Action::MixerSlot, -1 - index,
                                   activeEffect(effect)&&(!isVst3(effect)||bool(strip.vst3[j].resolved)), true, view, uiText(u"Bypass"));
                    }
                    const auto effectTitle=isVst3(effect)?(strip.vst3[j].name.empty()?String(u"VST3"):String::fromUtf8(strip.vst3[j].name))
                        :isNativeFx(effect)?uiText(nativeMixerEffectName(effect)):uiText(u"Muse Reverb");
                    drawFormField(painter,title,effectTitle,true,FormAffordance::Choice,activeEffect(effect)&&(!isVst3(effect)||bool(strip.vst3[j].resolved)));
                    formHit(buttons,title,Action::MixerSlot,index,effectTitle,true,view);
                } else {
                    const RectF slot=fit(RectF(left+6.,y,96.,24.),32.);
                    drawFormField(painter,slot,String(),true,FormAffordance::Choice);
                    formHit(buttons,slot,Action::MixerSlot,index,uiText(u"Mixer"),true,view);
                }
                y += 32.;
            }
            if (part && visible[Sends]) {
                for (int bus = 0; bus <= int(visible[Send2]); ++bus) {
                    const auto sy=y+33.*bus;
                    const auto cells=row({RectF(left+3.,sy-4.,34.,32.),RectF(left+41.,sy,61.,24.)},sy-4.,32.);
                    knob(cells[0],2+bus,strip.sends[bus]);
                    const auto value = drag && drag->track == i && drag->kind == 2 + bus
                        ? String::number(int(std::lround(strip.sends[bus] * 100))) + u"%" : uiText(bus ? u"Aux 2" : u"Reverb");
                    key(cells[1], value,
                        Action::MixerSend, int(i * 2 + bus), strip.sendActive[bus]);
                }
            }
            y += sends;
            if (visible[Pan]) {
                const auto cells=row({RectF(left+17.,y-4.,34.,32.),RectF(left+58.,y,36.,24.)},y-4.,32.);
                knob(cells[0],1,strip.balance);
                const auto field=cells[1];
                drawFormField(painter,field,String::number(int(std::lround(strip.balance*100))));
                if(field.isValid()&&field.intersected(view).isValid())controls.push_back({ field.intersected(view), i, 1, strip.balance, {} });
            }
            if (travel > 0.) {
                const RectF original(left,yGain-15.,width,travel+30.);
                const auto area=fit(original,visible[Fader]&&visible[Meters]?76.:46.,65.);
                if(area.isValid()) {
                    const double xscale=area.width()/width;
                    const double left=area.left(), yGain=area.top()+15.;
                    const double travel=area.height()-30.;
                    const double base = yGain + travel;
                    const auto X=[&](double x){return left+x*xscale;};
                    const auto W=[&](double w){return w*xscale;};
                    for (int db = 12; db >= -60; db -= 2) {
                        const double yTick = base - position(std::pow(10., db / 20.)) * travel;
                        const bool tick = db % (db < -12 && travel < 173. ? 12 : 6) == 0;
                        painter.fillRect(RectF(X(tick ? 34. : 38.), yTick, W(tick ? 10. : 6.), 1.), windowTheme::scrollbar);
                        if (tick) {
                            const auto number = String::number(db);
                            label(painter, RectF(X(9.), yTick - 6., W(22.), 12.), number, 9, text, AlignRight | AlignVCenter);
                        }
                    }
                    if (visible[Fader]) {
                        const RectF rail(X(27.), yGain, W(34.), travel);
                        painter.fillRect(RectF(X(46.), yGain, 1., travel), text);
                        const RectF thumb(X(39.), base - position(strip.volume) * travel - 15., W(15.), 30.);
                        windowTheme::field(painter, thumb, windowTheme::stroke, windowTheme::fieldColor, windowTheme::Shape::Compact);
                        painter.fillRect(RectF(thumb.left()+W(2.), thumb.center().y(), W(11.), 1.), text);
                        const auto hit=rail.adjusted(0.,-10.,0.,10.).intersected(view);
                        if(hit.isValid())controls.push_back({hit,i,0,strip.volume,rail});
                    }
                    if (visible[Meters]) {
                        // The meter's dBFS ruler is linear, separate from the fader.
                        constexpr double overload = 4.;
                        const double meterHeight = std::max(1.,travel-overload*2.);
                        const double meterBase = base-overload;
                        for (int db = 0; db >= -60; db -= 3) {
                            const double yTick = meterBase - (db+60.)/60.*meterHeight;
                            const bool tick = db % (travel < 173. ? 12 : 6) == 0;
                            painter.fillRect(RectF(X(78.),yTick,W(tick ? 5. : 2.),1.),windowTheme::scrollbar);
                            if (tick) label(painter,RectF(X(84.),yTick-6.,W(23.),12.),String::number(db),9,text);
                        }
                        const auto fill = [&](const RectF& rect, MeterRgb rgb) {
                            provider.fillSemanticRect(rect,Color(rgb.r,rgb.g,rgb.b));
                        };
                        for (int side = 0; side < 2; ++side) {
                            const double xMeter = X(62.+side*8.);
                            const auto level = meterDisplay(audio.peak(i,side));
                            fill(RectF(xMeter,meterBase-meterHeight,W(6.),meterHeight),meterTrack);
                            fill(RectF(xMeter,meterBase-meterHeight-overload,W(6.),overload),
                                 level.clipped ? meterClipActive : meterClipIdle);
                            // Fixed gradient stops; clip each small strip to the actual measured signal.
                            constexpr int bands=60;
                            for (int j=0;j<bands;++j) {
                                const double start=double(j)/bands;
                                if (start>=level.progress) break;
                                const double end=std::min(level.progress,double(j+1)/bands);
                                fill(RectF(xMeter,meterBase-end*meterHeight,W(6.),(end-start)*meterHeight),
                                     meterGradient((start+end)*.5));
                            }
                        }
                    }
                }
            }
            const bool solo = i != n && !master;
            const double muteY=bottom-foot+3.;
            if(solo) {
                const auto cells=row({RectF(left+31.,muteY,21.,21.),RectF(left+57.,muteY,21.,21.)},muteY,21.);
                key(cells[0],u"M",Action::MixerMute,int(i),strip.muted);
                key(cells[1],u"S",Action::MixerSolo,int(i),strip.solo);
            } else key(fit(RectF(left+44.,muteY,21.,21.)),u"M",Action::MixerMute,int(i),strip.muted);
            if (drag && drag->track == i && drag->kind == 0) {
                const RectF readout=fit(RectF(left+25.,yGain-17.,62.,18.),30.,14.);
                windowTheme::fill(painter, readout, blue);
                label(painter, readout, strip.volume > 0.f ? String::number(20. * std::log10(strip.volume), 1) + uiText(u" dB") : String(u"−∞"),
                      12, text, AlignCenter);
            }
            if (visible[Name]) {
                const RectF name=fit(RectF(left+1.,bottom-23.,width-2.,22.),24.);
                windowTheme::fill(painter, name, Color(master ? windowTheme::master : windowTheme::selected));
                const auto title = part ? String::fromStdString(score.trackNames[i])
                    : uiText(master ? u"Master channel" : i == n ? u"Metronome" : i == n + 1 ? u"Reverb" : u"Aux 2");
                label(painter, name, title, 13, text, AlignCenter);
            }
        }
        painter.restore();
    }
};
}
