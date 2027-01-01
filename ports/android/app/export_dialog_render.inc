    // Native counterpart of project/ExportDialog.qml and ExportOptionsView.qml.
    String exportText(std::u16string_view key) const
    {
        return uiOriginal(u"musescore", u"project/export", key);
    }

    bool isAudioExport() const
    {
        return (m_exportFormat >= ExportFormat::Wave && m_exportFormat <= ExportFormat::Ogg)
            ||m_exportFormat==ExportFormat::Aac;
    }

    bool isMusicXmlExport() const
    {
        return m_exportFormat == ExportFormat::MusicXml || m_exportFormat == ExportFormat::CompressedMusicXml
               || m_exportFormat == ExportFormat::LegacyMusicXml;
    }

    void openExportDialog()
    {
        m_exportSelectedScores.clear();
        m_exportSelectedScores.insert(m_score.activePart() ? *m_score.activePart() + 1 : 0);
        m_exportPartScroll = m_exportSettingsScroll = 0.;
        resetExportPicker();
        m_exportPageError.clear();
        m_exportOpen = m_score.pageCount() > 0;
    }

    struct ExportPopupChoice {
        String title;
        Action action;
        int argument;
        bool selected;
        Icon icon=Icon::NONE;
    };

    String mnxIndentText(int indent) const
    {
        return indent<0?exportText(u"No line breaks"):
            uiOriginal(muse::TranslatableString("project/export","%n space(s)",nullptr,indent));
    }

    std::vector<ExportPopupChoice> exportPickerOptions() const
    {
        std::vector<ExportPopupChoice> choices;
        const auto add=[&](const String& title,Action action,int arg,bool selected,Icon glyph=Icon::NONE){
            choices.push_back({title,action,arg,selected,glyph});
        };
        switch(m_exportPicker) {
        case ExportPicker::Format: {
            constexpr std::array formats { ExportFormat::Pdf, ExportFormat::Png, ExportFormat::Svg, ExportFormat::Mp3,
                ExportFormat::Wave, ExportFormat::Ogg, ExportFormat::Flac, ExportFormat::Aac, ExportFormat::Mp4,
                ExportFormat::Midi, ExportFormat::CompressedMusicXml, ExportFormat::Brf, ExportFormat::Mei, ExportFormat::Mnx, ExportFormat::Lrc };
            for(auto format:formats) {
                if(!exportFormatAvailable(format))continue;
                const auto& opt=exportOptions[size_t(format)];
                const bool xml=format==ExportFormat::CompressedMusicXml;
                add(exportText(opt.originalLabel)+(xml?String():String(opt.extension)),Action::ExportFormat,
                    int(format),xml?isMusicXmlExport():format==m_exportFormat,opt.icon);
            }
            break;
        }
        case ExportPicker::MusicXmlType:
            for(auto format:{ExportFormat::CompressedMusicXml,ExportFormat::MusicXml,ExportFormat::LegacyMusicXml}) {
                const auto& opt=exportOptions[size_t(format)];
                const auto key=format==ExportFormat::CompressedMusicXml?u"Compressed":
                    format==ExportFormat::LegacyMusicXml?u"Uncompressed (outdated)":u"Uncompressed";
                add(exportText(key)+String(opt.extension),Action::ExportFormat,int(format),m_exportFormat==format,opt.icon);
            }
            break;
        case ExportPicker::SampleRate:
            for(int i:{32000,44100,48000})add(String::number(i)+uiText(u" Hz"),Action::ExportAudioSetting,i,m_quality.rate==i);
            break;
        case ExportPicker::SampleFormat:
            add(exportText(u"16-bit integer"),Action::ExportAudioSetting,16,m_quality.bits==16);
            add(exportText(u"24-bit integer"),Action::ExportAudioSetting,24,m_quality.bits==24);
            if(m_exportFormat==ExportFormat::Wave)add(exportText(u"32-bit float"),Action::ExportAudioSetting,32,m_quality.bits==32);
            break;
        case ExportPicker::BitRate: {
            const bool mp3OrAac=m_exportFormat==ExportFormat::Mp3||m_exportFormat==ExportFormat::Aac||m_exportFormat==ExportFormat::Mp4;
            const int rate=mp3OrAac?m_quality.mp3:m_quality.opus;
            if(mp3OrAac)for(int i:{32,40,48,56,64,80,96,112,128,160,192,224,256,320})
                add(exportText(u"%1 kBit/s").arg(i),Action::ExportAudioSetting,i,rate==i);
            else for(int i:{96,128,160,192,224,256,320})
                add(String::number(i)+uiText(u" kbps"),Action::ExportAudioSetting,i,rate==i);
            break;
        }
        case ExportPicker::MnxIndent:
            for(int n=-1;n<=8;++n)add(mnxIndentText(n),Action::ExportMnxIndent,n,m_exportMnxIndent==n);
            break;
        case ExportPicker::VideoResolution:
            for(int height:{2160,1440,1080})if(videoHeightAvailable(height))add(String::number(height)+u"p",Action::ExportVideoResolution,height,m_exportVideoHeight==height);
            break;
        case ExportPicker::None:break;
        }
        return choices;
    }

    void resetExportPicker(ExportPicker picker=ExportPicker::None)
    {
        m_exportPicker=picker;
        m_exportPickerViewport={};
        m_exportPickerScroll=0.;
        m_exportPickerFocus.reset();
    }

    double exportSettingsContentHeight(double width) const
    {
        constexpr double field=56., check=36.;
        double h=field; // Above-label format field.
        if(isMusicXmlExport()||m_exportFormat==ExportFormat::Mei||m_exportFormat==ExportFormat::Midi||
           m_exportFormat==ExportFormat::Lrc||m_exportFormat==ExportFormat::Mnx||isAudioExport()||
           m_exportFormat==ExportFormat::Mp4||isPageExport())h+=6.;
        if(isMusicXmlExport())h+=field+4*check;
        else if(m_exportFormat==ExportFormat::Mei||m_exportFormat==ExportFormat::Midi)h+=2*check;
        else if(m_exportFormat==ExportFormat::Lrc)h+=check;
        else if(m_exportFormat==ExportFormat::Mnx)h+=field+2*check;
        else if(isAudioExport()||m_exportFormat==ExportFormat::Mp4){
            const bool two=m_exportFormat==ExportFormat::Wave||m_exportFormat==ExportFormat::Flac||m_exportFormat==ExportFormat::Mp3||m_exportFormat==ExportFormat::Aac||m_exportFormat==ExportFormat::Mp4;
            h+=two&&width<286.?2*field:field;
            if(m_exportFormat==ExportFormat::Mp4)h+=6.+field+2*check;
        }else if(isPageExport()){
            h+=m_exportFormat==ExportFormat::Svg?check:field+2*check;
            // Keep the original PDF output-unit choice in every state and
            // the port's additional page range for a single selected score.
            if(m_exportFormat==ExportFormat::Pdf)h+=6.+2*check;
            if(m_exportSelectedScores.size()<=1)h+=6.+2*check+38.;
        }
#ifdef MUSE_LINUX_UI
        if(canRevealExportFolder())h+=6.+check;
#endif
        return h;
    }

    void renderExportPicker(Painter& painter,const RectF& screen,const RectF& anchor)
    {
        if(m_exportPicker==ExportPicker::None)return;
        const auto choices=exportPickerOptions();
        if(choices.empty()||!anchor.isValid()){resetExportPicker();return;}
        auto popup=exportPopupGeometry(screen,anchor,choices.size());
        if(!popup.isValid()){resetExportPicker();return;}
        // Move the popup within its original allocation only when a whole
        // row would be inaccessible, leaving the ordinary contour-fit rows intact.
        if(uiCutoutsActive(painter)){
            bool blocked=false;
            for(double y=popup.top();y<popup.bottom();y+=exportPopupRowHeight)
                if(!uiFitRow(painter,RectF(popup.left(),y,popup.width(),std::min(exportPopupRowHeight,popup.bottom()-y)),48.).isValid()){blocked=true;break;}
            if(blocked){const auto fitted=uiFitControl(painter,popup,48.,exportPopupRowHeight+2.*exportPopupPadding);if(fitted.isValid())popup=fitted;}
        }
        m_exportPickerViewport=popup;
        if(!m_exportPickerFocus) {
            const auto checked=std::find_if(choices.begin(),choices.end(),[](const auto& c){return c.selected;});
            m_exportPickerFocus=checked==choices.end()?0:size_t(checked-choices.begin());
            m_exportPickerScroll=exportPopupReveal(choices.size(),*m_exportPickerFocus,0.,popup.height());
        }
        m_exportPickerScroll=std::clamp(m_exportPickerScroll,0.,exportPopupMaxScroll(choices.size(),popup.height()));
        // Modal popup: only its controls are currently actionable. The first
        // outside click dismisses, not a simultaneous underlying press.
        m_buttons.clear();
        m_buttons.push_back({screen,Action::ExportPicker,0});
        m_buttons.push_back({popup,Action::BlockInput});
        windowTheme::menuFrame(painter,popup);
        const auto total=exportPopupContentHeight(choices.size());
        const auto list=listScrollContent(popup,total).adjusted(exportPopupPadding,0.,-exportPopupPadding,0.);
        painter.save();painter.setClipRect(popup.adjusted(2.,2.,-2.,-2.));
        for(size_t i=0;i<choices.size();++i) {
            const auto& c=choices[i];
            const auto bounds=uiFitRow(painter,RectF(list.left(),popup.top()+exportPopupPadding+i*exportPopupRowHeight-m_exportPickerScroll,
                               list.width(),exportPopupRowHeight),40.);
            if(!bounds.isValid()||!bounds.intersects(popup))continue;
            if(c.selected||m_exportPickerFocus==i)windowTheme::fill(painter,bounds.adjusted(0.,1.,0.,-1.),windowTheme::selected);
            const double inset=c.icon==Icon::NONE?8.:34.;
            if(c.icon!=Icon::NONE)drawEditorIcon(painter,RectF(bounds.left()+5.,bounds.top(),24.,bounds.height()),c.icon,true);
            drawFormText(painter,bounds.adjusted(inset,0.,-7.,0.),c.title,true,{},AlignLeft|AlignVCenter);
            formHit(m_buttons,bounds,c.action,c.argument,c.title,true,popup,c.selected);
        }
        painter.restore();
        drawListScrollBar(painter,popup,total,m_exportPickerScroll,&m_buttons);
    }

    void renderExportDialog(Painter& painter, const RectF& screen)
    {
        if (!m_exportOpen) return;
        painter.fillRect(screen, Color(17, 17, 50, 85));
        m_buttons.clear();
        m_buttons.push_back({ screen, Action::BlockInput });
        const auto panel = dialogBounds(screen, Action::ExportCancel, { 804., 480. }, { 360., 350. });
        const auto g = exportDialogGeometry(panel);
        windowTheme::frame(painter, panel);
        label(painter, RectF(panel.left() + 12., panel.top() + 6., panel.width() - 24., 33.),
              exportText(u"Export"), 18, windowTheme::title);
        const auto bold = [&](const RectF& rect, const String& title) {
            Font font(u"Studio UI", Font::Type::Text);
            font.setPointSizeF(13. * 72. / draw::DPI);
            font.setBold(true);
            painter.save(); painter.setClipRect(rect); painter.setFont(font); painter.setPen(Pen(windowTheme::title));
            painter.drawText(rect, AlignVCenter, title); painter.restore();
        };
        const auto flat = [&](const RectF& rect, const String& title, Action action, bool active = false, bool enabled = true, int arg = 0) {
            drawToggleSurface(painter,rect,action,arg,active,enabled,windowTheme::selected,windowTheme::secondary);
            drawFormText(painter, rect.adjusted(3., 0., -3., 0.), title, enabled);
            formHit(m_buttons, rect, action, arg, title, enabled, panel, active);
        };
        // The two primary groups have quiet tonal surfaces rather than
        // repeated borders. The footer stays separate and readily reachable.
        windowTheme::fill(painter,g.partsGroup,windowTheme::secondary,windowTheme::Shape::Window);
        windowTheme::fill(painter,g.settingsGroup,windowTheme::secondary,windowTheme::Shape::Window);
        const auto parts = m_score.partNames();
        bold(g.partsHeader, exportText(u"Select parts to export"));
        m_exportPartViewport = g.parts;
        if (g.parts.isValid()) {
            windowTheme::fill(painter,g.parts,windowTheme::background,windowTheme::Shape::Window);
            const auto body = g.parts.adjusted(2., 2., -2., -2.);
            constexpr double h = 32.;
            const double total = h * (parts.size() + 1);
            const auto partContent = listScrollContent(g.parts, total + 4.).adjusted(2.,2.,-4.,-2.);
            m_exportPartScroll = std::clamp(m_exportPartScroll, 0., std::max(0., total - body.height()));
            painter.save(); painter.setClipRect(body);
            for (size_t i = static_cast<size_t>(m_exportPartScroll / h); i <= parts.size(); ++i) {
                const double y=body.top()+h*i-m_exportPartScroll;
                if(y>=body.bottom())break;
                const auto row=uiFitRow(painter,RectF(body.left(),y,partContent.width(),h),48.);
                if(!row.isValid())continue;
                const bool checked = m_exportSelectedScores.contains(i);
                const String title = i == 0 ? exportText(u"Main score") : parts[i - 1];
                const RectF mark(row.left() + 5., row.center().y() - 10., 20., 20.);
                drawCheckbox(painter,mark,checked,false,true,{windowTheme::check,windowTheme::onCheck},controlMotionKey(Action::ExportSelectScore,int(i),3));
                const auto text = row.adjusted(32., 0., -4., 0.);
                if (i == 0) bold(text, title);
                else drawFormText(painter, text, title, true, {}, AlignVCenter);
                formHit(m_buttons, row, Action::ExportSelectScore, int(i), title, true, body, checked);
            }
            painter.restore();
            drawListScrollBar(painter, g.parts, total + 4., m_exportPartScroll, &m_buttons);
        }
        flat(g.selectAll, exportText(u"Select all"), Action::ExportSelectAll, false, true, 1);
        flat(g.clearSelection, exportText(u"Clear selection"), Action::ExportSelectAll, false, !m_exportSelectedScores.empty(), 0);
        bold(g.settingsHeader, exportText(u"Export settings"));
        m_exportSettingsViewport = g.settings;
        RectF pickerAnchor;
        if (g.settings.isValid()) {
            const double total = exportSettingsContentHeight(g.settings.width());
            m_exportSettingsScroll = std::clamp(m_exportSettingsScroll, 0., std::max(0., total - g.settings.height()));
            painter.save(); painter.setClipRect(g.settings);
            double y = g.settings.top() - m_exportSettingsScroll;
            const double width = listScrollContent(g.settings, total).width() - 4.;
            const auto row = [&](double h = 30.) {
                RectF rect(g.settings.left(), y, width, h);
                y += h + 6.;
                return h>0.?uiFitRow(painter,rect,45.):rect;
            };
            const auto groupBreak=[&] {
                const auto separator=row(0.);
                painter.fillRect(RectF(separator.left(),separator.top()+2.,separator.width(),1.),windowTheme::stroke);
            };
            const auto check = [&](const String& title, Action action, bool checked, int arg = 0, bool radio = false, bool enable = true) {
                const auto bounds = row();
                if (!bounds.isValid()||!bounds.intersects(g.settings)) return;
                const RectF mark(bounds.left() + 2., bounds.center().y() - 10., 20., 20.);
                if (radio) drawFormRadio(painter,mark,checked,enable,{},radioMotionKey(action,arg));
                else drawCheckbox(painter,mark,checked,false,enable,{windowTheme::check,windowTheme::onCheck},controlMotionKey(action,arg,3));
                const auto textRect = bounds.adjusted(29., 0., 0., 0.);
                Font font(u"Studio UI", Font::Type::Text);
                font.setPointSizeF(12. * 72. / draw::DPI);
                const FontMetrics metrics(font);
                if (metrics.width(title) > textRect.width() && textRect.height() >= 28.) {
                    auto text = title.toStdU16String();
                    auto split = text.rfind(u' ', text.size() / 2);
                    if (split != text.npos && split != 0) {
                        auto top = textRect.adjusted(0., 0., 0., -textRect.height() / 2.);
                        drawFormText(painter, top, String(text.substr(0, split).c_str()), enable, {}, AlignVCenter);
                        drawFormText(painter, top.translated(0., top.height()), String(text.substr(split + 1).c_str()), enable, {}, AlignVCenter);
                    } else drawFormText(painter, textRect, title, enable, {}, AlignVCenter);
                } else drawFormText(painter, textRect, title, enable, {}, AlignVCenter);
                formHit(m_buttons, bounds, action, arg, title, enable, g.settings, checked);
            };
            const auto fieldAt = [&](const RectF& bounds,const String& title,const String& value,ExportPicker picker,Icon glyph=Icon::NONE) {
                if(!bounds.isValid()||!bounds.intersects(g.settings))return;
                const RectF caption(bounds.left(),bounds.top(),bounds.width(),18.);
                drawFormText(painter,caption,title,true,{},AlignLeft|AlignVCenter);
                const RectF select(bounds.left(),bounds.top()+20.,bounds.width(),30.);
                drawFormField(painter,select,glyph==Icon::NONE?value:String(),true,FormAffordance::Choice,m_exportPicker==picker);
                if(glyph!=Icon::NONE) {
                    drawEditorIcon(painter,RectF(select.left()+5.,select.top(),22.,select.height()),glyph,true);
                    drawFormText(painter,select.adjusted(29.,0.,-25.,0.),value,true,{},AlignLeft|AlignVCenter);
                }
                formHit(m_buttons,select,Action::ExportPicker,int(picker),title+u" "+value,true,g.settings,m_exportPicker==picker);
                if(m_exportPicker==picker)pickerAnchor=select.intersected(g.settings);
            };
            const auto field = [&](const String& title,const String& value,ExportPicker picker,Icon glyph=Icon::NONE) {
                fieldAt(row(50.),title,value,picker,glyph);
            };
            const auto selectedFormat = exportOptions[size_t(m_exportFormat)];
            field(exportText(u"Format:"), isMusicXmlExport() ? exportText(u"MusicXML") : exportText(selectedFormat.originalLabel) + selectedFormat.extension,
                  ExportPicker::Format, selectedFormat.icon);
            if(isMusicXmlExport()||m_exportFormat==ExportFormat::Mei||m_exportFormat==ExportFormat::Midi||
               m_exportFormat==ExportFormat::Lrc||m_exportFormat==ExportFormat::Mnx||isAudioExport()||
               m_exportFormat==ExportFormat::Mp4||isPageExport())groupBreak();
                if (isMusicXmlExport()) {
                    const auto subtype = [&](ExportFormat format) {
                        return exportText(format == ExportFormat::CompressedMusicXml ? u"Compressed"
                                          : format == ExportFormat::LegacyMusicXml ? u"Uncompressed (outdated)" : u"Uncompressed");
                    };
                    field(exportText(u"File type:"), subtype(m_exportFormat)
                          + String(selectedFormat.extension), ExportPicker::MusicXmlType, selectedFormat.icon);
                    constexpr std::array labels { u"All layout", u"System and page breaks", u"Manually added system and page breaks only", u"No system or page breaks" };
                    for (int i = 0; i < int(labels.size()); ++i)
                        check(exportText(labels[i]), Action::ExportMusicXmlLayout, int(m_exportMusicXmlLayout) == i, i, true);
                } else if (m_exportFormat == ExportFormat::Mei) {
                    check(exportText(u"Include page and system breaks"), Action::ExportMeiLayout, m_exportMeiLayout);
                    check(exportText(u"Use MuseScore element IDs"), Action::ExportMeiIds, m_exportMeiIds);
                } else if (m_exportFormat == ExportFormat::Midi) {
                    check(exportText(u"Expand repeats"), Action::ExportRepeats, m_expandMidiRepeats);
                    check(exportText(u"Export RPNs"), Action::ExportMidiRpn, m_exportMidiRpns);
                } else if (m_exportFormat == ExportFormat::Lrc) {
                    check(exportText(u"LRC enhanced format"), Action::ExportLrcEnhanced, m_exportLrcEnhanced);
                } else if(m_exportFormat==ExportFormat::Mnx) {
                    field(exportText(u"JSON indent:"),mnxIndentText(m_exportMnxIndent),ExportPicker::MnxIndent);
                    check(exportText(u"Export beams"),Action::ExportMnxBeams,m_exportMnxBeams);
                    check(exportText(u"Export rest positions"),Action::ExportMnxRestPositions,m_exportMnxRestPositions);
                } else if (isAudioExport()||m_exportFormat==ExportFormat::Mp4) {
                    const bool pcm=m_exportFormat==ExportFormat::Wave||m_exportFormat==ExportFormat::Flac;
                    const bool mp3OrAac=m_exportFormat==ExportFormat::Mp3||m_exportFormat==ExportFormat::Aac||m_exportFormat==ExportFormat::Mp4;
                    const bool two=pcm||mp3OrAac;
                    const bool sideBySide=two&&g.settings.width()>=286.;
                    const auto first=sideBySide?row(50.):RectF();
                    const auto audioField=[&](bool second,const String& title,const String& value,ExportPicker picker) {
                        if(sideBySide) {
                            const double w=(first.width()-8.)/2.;
                            fieldAt(RectF(first.left()+(second?w+8.:0.),first.top(),w,first.height()),title,value,picker);
                        }else field(title,value,picker);
                    };
                    if(two)audioField(false,exportText(u"Sample rate:"),String::number(m_quality.rate)+uiText(u" Hz"),ExportPicker::SampleRate);
                    if(pcm)audioField(true,exportText(u"Sample format:"),exportText(m_quality.bits==32?u"32-bit float":m_quality.bits==24?u"24-bit integer":u"16-bit integer"),ExportPicker::SampleFormat);
                    else audioField(two,exportText(u"Bit rate:"),mp3OrAac?exportText(u"%1 kBit/s").arg(m_quality.mp3):
                        String::number(m_quality.opus)+uiText(u" kbps"),ExportPicker::BitRate);
                    if(m_exportFormat==ExportFormat::Mp4) {
                        groupBreak();
                        field(exportText(u"Video resolution"),String::number(m_exportVideoHeight)+u"p",ExportPicker::VideoResolution);
                        check(exportText(u"Use page layout"),Action::ExportVideoViewMode,m_exportVideoMode==0,0,true);
                        check(exportText(u"Reflow to fit video resolution"),Action::ExportVideoViewMode,m_exportVideoMode==1,1,true);
                        check(uiText(u"Fit page width and follow cursor"),Action::ExportVideoViewMode,m_exportVideoMode==2,2,true);
                    }
                } else if (isPageExport()) {
                    if (m_exportFormat != ExportFormat::Svg) {
                        const auto bounds=row(50.);
                        if(bounds.intersects(g.settings)) {
                            drawFormText(painter,RectF(bounds.left(),bounds.top(),bounds.width(),18.),exportText(u"Resolution:"),true,{},AlignLeft|AlignVCenter);
                            // The shared full-height touch stepper needs two
                            // 30-unit hit targets around its 80-unit input.
                            const RectF controls(bounds.left(),bounds.top()+20.,std::min(144.,bounds.width()),30.);
                            const unsigned dpi=exportDpi();
                            drawFormStepper(painter,m_buttons,controls,String::number(int(dpi))+u" "+uiOriginal(u"musescore",u"global",u"dpi"),Action::ExportDpi,-1,1,true,
                                dpi>exportMinDpi(),dpi<exportMaxDpi(),
                                FormEditBinding{Action::ExportDpi,0,exportText(u"Resolution:")},false,g.settings);
                        }
                    }
                    check(exportText(u"Transparent background"), Action::ExportTransparency, exportTransparency());
                    if (m_exportFormat != ExportFormat::Svg)
                        check(exportText(u"Grayscale"), Action::ExportGrayscale, exportGrayscale());
                    if(m_exportFormat==ExportFormat::Pdf) {
                        groupBreak();
                        check(exportText(u"Each part to a separate file"),Action::ExportPdfCombined,!m_exportPdfCombined,0,true);
                        check(exportText(u"All parts combined in one file"),Action::ExportPdfCombined,m_exportPdfCombined,1,true);
                    }
                    if (m_exportSelectedScores.size() <= 1) {
                        groupBreak();
                        const auto scope = exportPageScope();
                        check(uiText(u"All pages"), Action::ExportPageScope, scope == ExportPageScope::All, int(ExportPageScope::All), true);
                        check(uiText(u"Current page"), Action::ExportPageScope, scope == ExportPageScope::Current, int(ExportPageScope::Current), true);
                        const auto range = row(32.);
                        if (range.intersects(g.settings)) {
                            const auto value = scope == ExportPageScope::Range ? m_exportPageRange : uiText(u"Select pages…");
                            drawFormField(painter, range, value, true, FormAffordance::Edit);
                            formHit(m_buttons, range, Action::ExportPageRange, 0, value, true, g.settings);
                        }
                    }
                }
#ifdef MUSE_LINUX_UI
            if(canRevealExportFolder()) {
                groupBreak();
                check(exportText(u"Open destination folder on export"),Action::ExportRevealFolder,m_exportOpenFolder);
            }
#endif
            const double contentHeight = y + m_exportSettingsScroll - g.settings.top();
            painter.restore();
            m_exportSettingsScroll = std::clamp(m_exportSettingsScroll, 0., std::max(0., contentHeight - g.settings.height()));
            drawListScrollBar(painter, g.settings, contentHeight, m_exportSettingsScroll, &m_buttons);
        }
        if (!m_exportPageError.empty()) label(painter, g.partsHeader, m_exportPageError, 11, Color("#B53232"));
        flat(g.cancel, uiText(u"Cancel"), Action::ExportCancel);
        flat(g.submit, exportText(u"Export…"), Action::ExportSubmit, true, !m_exportSelectedScores.empty());
        renderExportPicker(painter,screen,pickerAnchor);
    }
