// SPDX-License-Identifier: GPL-3.0-only
#include "ui_text_fit.h"
#include "list_scrollbar.h"
#include "home_screen.h"
#include "window_theme.h"
#include "form_controls.h"
#include "draw/types/fontstypes.h"
#include "interface_preferences.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <utility>
#include "gles_image_provider.h"
#include "gles_painter.h"
#include "sound_download.h"
#include "learning_grid.h"
#include "home_gallery_layout.h"
#include "ui_cutout_controls.h"

namespace muse::android {
using namespace draw;

namespace {
String librarySortKey(String title)
{
    // The Qt-free framework case helpers narrow UTF-16 characters.
    for (size_t i = 0; i < title.size(); ++i) {
        auto& character = title[i];
        if ((character >= u'A' && character <= u'Z') || (character >= u'А' && character <= u'Я')) {
            character += 32;
        } else if (character == u'Ё') {
            character = u'ё';
        }
    }
    return title;
}

void scorePaper(Painter& painter,const RectF& bounds)
{
    if(auto* provider=dynamic_cast<GlesPainter*>(painter.provider().get())){
        // Score paper is artwork rather than themed chrome. Batch its white
        // rounded surface under Light, then restore the exact UI palette.
        ScopedLiteralColors literal(provider);
        windowTheme::fill(painter,bounds,Color::WHITE,windowTheme::Shape::Window);
    }else windowTheme::fill(painter,bounds,Color::WHITE,windowTheme::Shape::Window);
}

void scoreRow(Painter& painter, std::vector<EditorButton>& buttons, const RecentScores::Entry& entry,
              const RectF& row, const RectF& viewport, Action action, size_t index, bool enabled, bool selected)
{
    windowTheme::fill(painter,row,selected?windowTheme::selected:windowTheme::fieldColor,windowTheme::Shape::Window);
    constexpr double pad=5.;
    const RectF cover(row.left()+pad,row.top()+pad,29.,row.height()-2.*pad);
    if (entry.preview.isNull()) {
        windowTheme::fill(painter, cover.adjusted(5., 0., -5., 0.), windowTheme::secondary, windowTheme::Shape::Compact);
        label(painter, cover, u"♪", 14, windowTheme::muted, AlignCenter);
    } else {
        scorePaper(painter,cover);
        const auto& preview = entry.preview;
        const auto scale = std::min(cover.width() / preview.width(), cover.height() / preview.height());
        if(auto* provider=dynamic_cast<GlesPainter*>(painter.provider().get())){
            const SizeF size(preview.width()*scale,preview.height()*scale);
            const RectF image(cover.center()-PointF(size.width()/2.,size.height()/2.),size);
            provider->drawRoundedPixmap(image,preview,windowTheme::radius(image,windowTheme::Shape::Window));
        }else{
            painter.save();
            painter.translate(cover.center()-PointF(preview.width(),preview.height())*(scale/2.));
            painter.scale(scale,scale);painter.drawPixmap(PointF(),preview);painter.restore();
        }
    }
    const RectF title = row.adjusted(41., 0., -7., 0.);
    painter.save();
    painter.setClipRect(title);
    label(painter, title, entry.title, 13, enabled ? windowTheme::title : windowTheme::disabled, AlignVCenter);
    painter.restore();
    if (enabled) {
        buttons.push_back({row.intersected(viewport),action,static_cast<int>(index),entry.title,selected});
    }
}

struct Video {
    const char16_t* title;
    const char16_t* author;
    const char* id;
    int seconds;
};
constexpr Video videos[] {
#include "learn_videos.inc"
};

void heading(Painter& painter, const RectF& r, const String& value, int size)
{
    Font font(u"Studio UI", Font::Type::Text);
    font.setBold(true);
    font.setPointSizeF(size * 72. / draw::DPI);
    painter.setFont(font);
    painter.setPen(Pen(windowTheme::title));
    drawFittedUiText(painter,r,AlignVCenter,value,font);
}

void coverImage(Painter& painter, const RectF& bounds, const Pixmap& pixmap, bool rounded=false)
{
    if (pixmap.isNull()) {
        return;
    }
    const double scale = std::min(bounds.width() / pixmap.width(), bounds.height() / pixmap.height());
    if(rounded)if(auto* provider=dynamic_cast<GlesPainter*>(painter.provider().get())){
        const SizeF size(pixmap.width()*scale,pixmap.height()*scale);
        const RectF image(bounds.center()-PointF(size.width()/2.,size.height()/2.),size);
        provider->drawRoundedPixmap(image,pixmap,windowTheme::radius(image,windowTheme::Shape::Window));
        return;
    }
    painter.save();
    painter.translate(bounds.center() - PointF(pixmap.width(), pixmap.height()) * (scale / 2.));
    painter.scale(scale, scale);
    painter.drawPixmap(PointF(), pixmap);
    painter.restore();
}

std::vector<String> wrap(std::u16string text, size_t count, size_t limit = 0)
{
    std::vector<String> lines;
    while (!text.empty()) {
        size_t end = std::min(text.size(), count);
        const auto newline = text.find(u'\n');
        if (newline <= end) {
            end = newline;
        } else if (end < text.size()) {
            if (limit && lines.size() + 1 == limit) {
                lines.emplace_back((text.substr(0, end - 1) + u"…").c_str());
                break;
            }
            const auto space = text.rfind(u' ', end);
            if (space != std::u16string::npos && space > 0) {
                end = space;
            }
        }
        lines.emplace_back(text.substr(0, end).c_str());
        text.erase(0, end + (end < text.size() && (text[end] == u' ' || text[end] == u'\n')));
    }
    return lines;
}

String dateLabel(std::filesystem::file_time_type date)
{
    const auto instant = std::chrono::system_clock::now()
                         + std::chrono::duration_cast<std::chrono::system_clock::duration>(date - decltype(date)::clock::now());
    const auto time = std::chrono::system_clock::to_time_t(instant);
    std::tm local {};
    localtime_r(&time, &local);
    const auto now = std::time(nullptr);
    std::tm today {};
    localtime_r(&now, &today);
    for (int i = 0; i < 2; ++i) {
        if (local.tm_year == today.tm_year && local.tm_yday == today.tm_yday) {
            return uiText(i ? u"Yesterday" : u"Today");
        }
        --today.tm_mday;
        today.tm_isdst = -1;
        std::mktime(&today);
    }
    char buffer[24];
    std::strftime(buffer, sizeof(buffer), "%d.%m.%Y", &local);
    return String::fromUtf8(buffer);
}
}

size_t HomeScreen::lessonVideoCount() { return std::size(videos); }

std::string HomeScreen::videoUrl(int index)
{
    if (index < 0 || size_t(index) >= std::size(videos)) {
        return {};
    }
    return std::string("https://www.youtube.com/watch?v=") + videos[index].id;
}

bool HomeScreen::prepareLessonCovers(JavaVM* vm, int frameFd, const std::filesystem::path& cache, bool learnVisible)
{
    const auto now=std::chrono::steady_clock::now();
    // At most one retry, only when the user actually opens Learn and
    // after a cooldown. No repeated background networking while offline.
    if (m_download && m_download->finished() && learnVisible && m_coverAttempts<2
        && m_covers.size()<std::size(videos) && now-m_coverAttemptAt>=std::chrono::seconds(30)) {
        // Drain the finished worker before replacing it below.
        for (const auto& [index,bytes]:m_download->take()) {
            ByteArray data(bytes.data(),bytes.size()); const auto size=rasterImageSize(data);
            if(size.width()>0&&size.height()>0&&size.width()<=640&&size.height()<=360) m_covers[index]=Pixmap(data,size);
        }
        if(m_covers.size()<std::size(videos))m_download.reset();
    }
    if (!m_download) {
        std::vector<std::string> ids;
        for (const auto& video : videos) {
            ids.emplace_back(video.id);
        }
        m_download = LessonCovers::start(vm, std::move(ids), frameFd, cache);
        ++m_coverAttempts; m_coverAttemptAt=now;
    }
    for (const auto& [index, bytes] : m_download->take()) {
        const ByteArray data(bytes.data(), bytes.size());
        const auto size = rasterImageSize(data);
        if (size.width() > 0 && size.height() > 0 && size.width() <= 640 && size.height() <= 360) {
            m_covers[index] = Pixmap(data, size);
        }
    }
    return !m_download->finished();
}

void HomeScreen::show(Tab tab)
{
    if (m_tab != tab) {
        // A user returning to Learn after recovering connectivity can make
        // another bounded attempt; do not start endless background retries.
        if (tab==Tab::Help && m_coverAttempts>=2 && m_covers.size()<std::size(videos)
            && std::chrono::steady_clock::now()-m_coverAttemptAt>=std::chrono::seconds(30)) {
            m_coverAttempts=1;
        }
        clearSelection();
        m_orderMode=Order::Automatic;
        m_tab = tab;
        m_libraryQuery.clear();
        m_offset = 0.;
    }
}

void HomeScreen::setLibraryQuery(const String& query)
{
    clearSelection();
    m_libraryQuery = query;
    m_offset = 0.;
}

void HomeScreen::toggleLibraryOrder()
{
    const auto mode=m_orderMode==Order::Automatic?(m_hasManualOrder?Order::Custom:Order::Recent):m_orderMode;
    m_orderMode=mode==Order::Recent?Order::Title:mode==Order::Title&&m_hasManualOrder?Order::Custom:Order::Recent;
    m_offset=0.;m_cardAnimations.clear();m_previousSlots.clear();
}

void HomeScreen::selectAllVisible()
{
    const bool all=!m_visibleIds.empty()&&std::all_of(m_visibleIds.begin(),m_visibleIds.end(),[&](const auto& id){return m_selection.has(id);});
    for(const auto& id:m_visibleIds)if(all||!m_selection.has(id))m_selection.toggle(id);
}

void HomeScreen::clearSelection()
{
    m_selection.clear();m_reorderBase.clear();m_reorderPreview.clear();clearLift();
    m_cardAnimations.clear();m_previousSlots.clear();m_reorderChanged=false;
}

bool HomeScreen::previewSelectionSweep(const PointF& point)
{
    if(!m_selection.sweeping()||!m_viewport.contains(point))return false;
    const auto hit=std::find_if(m_cardSlots.begin(),m_cardSlots.end(),[&](const auto& card){return card.second.contains(point);});
    return hit!=m_cardSlots.end()&&m_selection.sweepTo(m_visibleIds,hit->first);
}
bool HomeScreen::selectionEdgeScroll(const PointF& point)
{
    if(!m_selection.sweeping()||!m_viewport.contains(point))return false;
    const double distance=std::min(point.y()-m_viewport.top(),m_viewport.bottom()-point.y());
    return distance<25.&&scroll(point,point.y()<m_viewport.center().y()?-10.:10.);
}
void HomeScreen::clearLift()
{
    m_liftedCards.clear();m_liftAnchor.clear();m_liftSettling=false;m_compactDeck=false;
}

void HomeScreen::advanceCompactChain(Clock::time_point now,bool reducedMotion)
{
    if(!m_compactDeck||m_liftSettling)return;
    const double elapsed=std::chrono::duration<double,std::milli>(now-m_chainUpdated).count();
    galleryAdvanceChain(m_chain,{m_liftPointer.x(),m_liftPointer.y()},elapsed,reducedMotion);
    m_chainUpdated=now;
}

bool HomeScreen::beginReorder(const std::string& anchor,const PointF& point,bool reducedMotion)
{
    if(!galleryTab()||!m_selection.has(anchor)||m_order.empty())return false;
    if(!m_previousSlots.count(anchor))return false;
    const auto now=Clock::now();
    struct Resume { RectF shown; double lift,compact,tilt; };
    std::map<std::string,Resume> resumed;
    if(m_liftSettling&&!reducedMotion){
        for(const auto& id:m_selection.ids()){
            const auto from=m_previousSlots.find(id);
            if(from!=m_previousSlots.end()&&m_liftedCards.count(id)){
                double amount=0.,compactness=0.,tilt=0.;const auto pose=liftedCard(id,from->second,amount,compactness,tilt,false,now);
                resumed[id]={pose,amount,compactness,tilt};
            }
        }
    }
    clearLift();m_reorderBase=m_order;m_reorderPreview=m_order;
    m_liftOrigin=point;m_liftPointer=point;m_liftStart=now;m_liftReduced=reducedMotion;m_liftAnchor=anchor;
    m_compactDeck=m_grid&&m_selection.ids().size()>1;
    m_chain.reset({point.x(),point.y()});m_chainUpdated=now;
    // Ordered by stable gallery order, not click order. Only cards visible at
    // the start need art; all selected IDs remain in logical reorder state.
    const auto add=[&](const std::string& id,unsigned rank){
        auto from=m_previousSlots.find(id);
        if(from==m_previousSlots.end()||!m_cardSlots.count(id))return false;
        const auto pose=resumed.find(id);
        const auto shown=pose!=resumed.end()?pose->second.shown:animatedCard(id,from->second,reducedMotion);
        const double lift=pose!=resumed.end()?pose->second.lift:0.;
        const double compactness=pose!=resumed.end()?pose->second.compact:0.;
        const double tilt=pose!=resumed.end()?pose->second.tilt:0.;
        m_liftedCards[id]={shown,shown,from->second,point,now,rank,lift,lift,compactness,compactness,tilt,tilt};
        return true;
    };
    if(!add(anchor,0)){clearLift();m_reorderBase.clear();m_reorderPreview.clear();return false;}
    unsigned rank=1;
    for(const auto& id:m_order)if(id!=anchor&&m_selection.has(id)&&add(id,rank))++rank;
    return true;
}

RectF HomeScreen::liftedCard(const std::string& id,const RectF& target,double& lift,double& compactness,double& tilt,bool reducedMotion,Clock::time_point now)
{
    lift=0.;compactness=0.;tilt=0.;const auto it=m_liftedCards.find(id);
    if(it==m_liftedCards.end())return target;
    auto& card=it->second;
    const auto ms=[](auto delta){return std::chrono::duration<double,std::milli>(delta).count();};
    const auto geometry=[](const RectF& r){return GalleryMotionRect{r.x(),r.y(),r.width(),r.height()};};
    if(m_liftSettling){
        const double t=galleryFanAmount(ms(now-m_settleStart),card.rank,reducedMotion);
        lift=card.shownLift*(1.-t);compactness=card.shownCompact*(1.-t);tilt=card.shownTilt*(1.-t);
        const auto r=gallerySettledBounds(geometry(card.shown),geometry(target),t);
        return RectF(r.x,r.y,r.w,r.h);
    }
    const double elapsed=ms(now-m_liftStart);
    const double progress=galleryGatherAmount(elapsed,card.rank,reducedMotion);
    compactness=galleryCompactAmount(card.startCompact,progress,m_compactDeck);
    lift=reducedMotion?0.:card.startLift+(1.-card.startLift)*progress;
    const auto& anchor=m_liftedCards.at(m_liftAnchor);
    const double anchorLift=reducedMotion?0.:anchor.startLift+(1.-anchor.startLift)*galleryLiftAmount(elapsed,false);
    const double relativeLift=(galleryLiftScale(anchorLift)/galleryLiftScale(anchor.startLift)-1.)/.045;
    const double dt=ms(now-card.updated);
    card.follow=PointF(galleryDeckFollow(card.follow.x(),m_liftPointer.x(),dt,card.rank,reducedMotion),
                       galleryDeckFollow(card.follow.y(),m_liftPointer.y(),dt,card.rank,reducedMotion));
    card.updated=now;
    GalleryMotionRect r;
    if(m_compactDeck){
        const auto shape=scoreGalleryCard(card.normal.width(),card.normal.height());
        const auto rank=galleryDeckDepth(card.rank);
        const auto follow=m_chain.position[rank];
        const auto compactAnchor=galleryCompactAnchor(geometry(card.normal),shape.padding+shape.pageHeight/2.,follow.x,follow.y);
        // Regrab can start with a tilted backing card. Ease from its actual
        // previous angle; the new leader always converges to upright.
        tilt=reducedMotion?0.:card.startTilt+(m_chain.angle[rank]-card.startTilt)*progress;
        if(card.rank){
            auto destination=galleryDeckTarget(compactAnchor,card.rank);
            // Keep trailing papers inside the visible gallery when possible.
            // The leader stays exactly under the finger; logical slots and
            // the simulated chain are never clamped or moved by painting.
            const double radians=std::abs(tilt)*3.141592653589793/180.;
            const double extraX=std::sin(radians)*shape.pageHeight/2.+2.;
            const double extraY=std::sin(radians)*shape.pageWidth/2.+2.;
            const double minX=m_viewport.left()-shape.padding+extraX;
            const double maxX=m_viewport.right()-shape.padding-shape.pageWidth-extraX;
            const double minY=m_viewport.top()-shape.padding+extraY;
            const double maxY=m_viewport.bottom()-shape.padding-shape.pageHeight-extraY;
            if(minX<=maxX)destination.x=std::clamp(destination.x,minX,maxX);
            if(minY<=maxY)destination.y=std::clamp(destination.y,minY,maxY);
            r=gallerySettledBounds(geometry(card.start),destination,progress);
        }else{
            // Move the actual full-size card toward its finger-centered
            // paper; only backdrop/caption opacity changes during this morph.
            const auto moving=galleryLiftedBounds(geometry(card.start),m_liftOrigin.x(),m_liftOrigin.y(),follow.x,follow.y,0.);
            r=gallerySettledBounds(moving,compactAnchor,progress);
        }
    }else{
        tilt=reducedMotion?0.:card.startTilt*(1.-progress);
        const auto anchorPose=galleryLiftedBounds(geometry(anchor.start),m_liftOrigin.x(),m_liftOrigin.y(),card.follow.x(),card.follow.y(),relativeLift);
        r=card.rank?gallerySettledBounds(geometry(card.start),galleryDeckTarget(anchorPose,card.rank),progress):anchorPose;
    }
    card.shown=RectF(r.x,r.y,r.w,r.h);card.shownLift=lift;card.shownCompact=compactness;card.shownTilt=tilt;
    return card.shown;
}

bool HomeScreen::previewReorder(const PointF& point)
{
    if(m_reorderPreview.empty())return false;
    // Integrate the OLD pointer sample up to the event time, then move only
    // the leader to the fresh position. Followers must not anticipate a
    // pointer jump over the elapsed time *before* that event arrived.
    if(m_compactDeck&&!m_liftSettling){
        const auto now=Clock::now();
        advanceCompactChain(now,m_liftReduced);
        m_liftPointer=point;
        galleryAdvanceChain(m_chain,{point.x(),point.y()},0.,m_liftReduced);
        m_chainUpdated=now;
    }else m_liftPointer=point;
    if(!m_viewport.contains(point))return false;
    const auto target=std::find_if(m_cardSlots.begin(),m_cardSlots.end(),[&](const auto& card){
        return !m_selection.has(card.first)&&card.second.contains(point);
    });
    if(target==m_cardSlots.end())return false;
    const bool after=m_grid?point.x()>=target->second.center().x():point.y()>=target->second.center().y();
    auto reordered=moveGallerySelection(m_reorderPreview,m_selection.ids(),target->first,after);
    if(reordered==m_reorderPreview)return false;
    m_reorderPreview=std::move(reordered);m_reorderChanged=true;return true;
}

GalleryIds HomeScreen::finishReorder(bool commit)
{
    GalleryIds result;
    if(commit&&!m_reorderPreview.empty()&&m_reorderPreview!=m_reorderBase){
        result=m_reorderPreview;m_orderMode=Order::Custom;
    }else if(m_reorderPreview!=m_reorderBase)m_reorderChanged=true;
    if(!m_reorderPreview.empty()&&!m_liftedCards.empty()&&!m_liftReduced){
        // Capture the last actual position before changing the baseline used
        // by active lift interpolation, including the final pointer update.
        const auto now=Clock::now();advanceCompactChain(now,false);
        for(auto& [id,card]:m_liftedCards){double amount,compactness,tilt;liftedCard(id,card.start,amount,compactness,tilt,false,now);}
        m_liftSettling=true;m_settleStart=now;
    }else clearLift();
    m_reorderBase.clear();m_reorderPreview.clear();
    return result;
}

bool HomeScreen::reorderEdgeScrollAvailable(const PointF& point) const
{
    if(m_reorderPreview.empty()||!m_viewport.contains(point))return false;
    return galleryEdgeScrollDirection(m_viewport.top(),m_viewport.bottom(),point.y(),m_offset,m_maxOffset)!=0;
}

bool HomeScreen::reorderEdgeScroll(const PointF& point)
{
    return reorderEdgeScrollAvailable(point)&&scroll(point,point.y()<m_viewport.center().y()?-10.:10.);
}

bool HomeScreen::animating() const
{
    const auto now=std::chrono::steady_clock::now();
    return (!m_liftedCards.empty()&&(!m_liftSettling?now-m_liftStart<std::chrono::milliseconds(int(galleryGatherDuration)):now-m_settleStart<std::chrono::milliseconds(int(galleryFanDuration))))||std::any_of(m_cardAnimations.begin(),m_cardAnimations.end(),[&](const auto& a){return now-a.second.start<std::chrono::milliseconds(180);});
}

RectF HomeScreen::animatedCard(const std::string& id,const RectF& target,bool reducedMotion)
{
    const auto now=std::chrono::steady_clock::now();
    const auto previous=m_previousSlots.find(id);
    if(reducedMotion)m_cardAnimations.erase(id);
    else if(m_reorderChanged&&previous!=m_previousSlots.end()&&previous->second!=target){
        RectF from=previous->second;
        if(const auto ongoing=m_cardAnimations.find(id);ongoing!=m_cardAnimations.end()){
            const auto& a=ongoing->second;
            const double t=galleryNeighborAmount(std::chrono::duration<double,std::milli>(now-a.start).count(),false);
            const auto delta=(a.from.topLeft()-a.to.topLeft())*(1.-t);
            from=a.to.translated(delta.x(),delta.y());
        }
        m_cardAnimations[id]={from,target,now};
    }
    m_previousSlots[id]=target;
    const auto anim=m_cardAnimations.find(id);
    if(anim==m_cardAnimations.end())return target;
    const double t=std::clamp(std::chrono::duration<double,std::milli>(now-anim->second.start).count()/180.,0.,1.);
    if(t>=1.||anim->second.to!=target){m_cardAnimations.erase(anim);return target;}
    const double ease=galleryNeighborAmount(t*180.,false);
    const auto delta=(anim->second.from.topLeft()-target.topLeft())*(1.-ease);
    return target.translated(delta.x(),delta.y());
}

bool HomeScreen::scroll(const PointF& start, double delta)
{
    if (!m_viewport.contains(start)) {
        return false;
    }
    const double offset = std::clamp(m_offset + delta, 0., m_maxOffset);
    if (offset == m_offset) {
        return false;
    }
    m_offset = offset;
    return true;
}

void HomeScreen::paint(Painter& painter, std::vector<EditorButton>& buttons, const RectF& screen,
                       const std::vector<RecentScores::Entry>& recent, const std::vector<RecentScores::Entry>& library,
                       bool scoreOperationsAvailable, bool scoreAvailable, const String& notice, bool manualOrder, bool reducedMotion)
{
    if (!screen.isValid()) {
        m_viewport = {};
        return;
    }

    m_cardSlots.clear();m_visibleIds.clear();
    m_hasManualOrder=manualOrder;
    if(reducedMotion){m_cardAnimations.clear();if(m_liftSettling)clearLift();}
    if(m_liftSettling&&Clock::now()-m_settleStart>=std::chrono::milliseconds(int(galleryFanDuration)))clearLift();
    using Icon = ui::IconCode::Code;
    const Color text(windowTheme::title), secondary(windowTheme::muted), track(windowTheme::track), accent(windowTheme::accent);
    const bool learn = m_tab == Tab::Help;
    const bool recentTab = m_tab == Tab::Recent;
    const bool cloud = m_tab == Tab::Cloud;
    const auto cloudTitle = uiText(u"Cloud scores");
    const bool compact = screen.width() < 660. || screen.height() < 520.;
    const double rail = compact ? 43. : 76.;
    const double left = screen.left() + rail + 10.;
    const double width = std::max(1., screen.right() - left - 10.);
    const double top = screen.top() + (compact ? 5. : 7.);
    const double right = left + width;
    painter.fillRect(screen, windowTheme::secondary);
    painter.fillRect(RectF(screen.left(), screen.top(), rail, screen.height()), windowTheme::background);
    double railNext=top;
    std::array<RectF,2> railCells;
    for(int row=0;row<2;++row){
        const double preferredY=std::max(top+row*44.,railNext);
        for(double y=preferredY;y+44.<=screen.bottom();y+=8.) {
            auto area=uiFitControl(painter,RectF(screen.left(),y,rail,44.),std::min(32.,rail),32.);
            if(area.isValid()){railCells[row]=area;railNext=y+44.;break;}
        }
    }
    drawSelectionGroup(painter,railCells,learn?1:0,controlMotionKey(Action::HomeRecent,0,100),false,true,SelectionGroupStyle::Sidebar);
    const auto navigation = [&](int row, Icon icon, Action action, const char16_t* title, bool selected) {
        const auto area=railCells[row];if(!area.isValid())return;
        drawEditorIcon(painter, area, icon, true);
        buttons.push_back({ area, action, 0, uiText(title), selected });
    };
    navigation(0, Icon::MUSIC_NOTES, Action::HomeRecent, u"Scores", !learn);
    navigation(1, Icon::LEARN, Action::HomeHelp, u"Learn", learn);
    const double searchWidth = cloud ? 0. : std::clamp(width * .42, 35., 220.);
    RectF search(right - searchWidth, top + 3., searchWidth, 31.);
    const auto titleText=uiText(learn?u"Learn":u"Scores");
    const int titleSize=width<300.?17:24;
    Font titleFont(u"Studio UI",Font::Type::Text);
    titleFont.setBold(true);titleFont.setPointSizeF(titleSize*72./draw::DPI);
    const double learnTabWidth=std::min(120.,width/2.);
    const auto learnHeader=learningHeader(width,uiTextRequiredWidth(FontMetrics(titleFont),titleText),searchWidth,learnTabWidth);
    const double toolsWidth=learn||cloud?0.:98.;
    Font tabFont(u"Studio UI",Font::Type::Text);
    tabFont.setPointSizeF(14.*72./draw::DPI);
    const FontMetrics tabMetrics(tabFont);
    const double scoreTabWidth=std::clamp(std::max({tabMetrics.width(uiText(u"New & recent")),
        tabMetrics.width(cloudTitle),tabMetrics.width(uiText(u"Library"))})+22.,110.,210.);
    const auto scoresHeader=homeGalleryHeader(width,uiTextRequiredWidth(FontMetrics(titleFont),titleText),searchWidth,3,scoreTabWidth,toolsWidth);
    if(!learn&&!cloud)search=RectF(left+scoresHeader.searchX,top+3.,scoresHeader.searchWidth,31.);
    const RectF headingPreferred(left,top,learn?learnHeader.titleWidth:scoresHeader.titleWidth,36.);
    // A fully obstructed fixed header cell may wrap downward within its
    // own x interval. Following tabs/content reserve the wrapped height.
    double wrappedHeaderBottom=top;
    const auto fitHeaderCell=[&](const RectF& preferred,double minimum) {
        if(!preferred.isValid())return RectF();
        auto fit=uiFitControl(painter,preferred,std::min(minimum,preferred.width()),24.);
        if(fit.isValid())return fit;
        for(double y=preferred.top()+8.;y+preferred.height()+36.<screen.bottom();y+=8.) {
            fit=uiFitControl(painter,RectF(preferred.left(),y,preferred.width(),preferred.height()),std::min(minimum,preferred.width()),24.);
            if(fit.isValid()){wrappedHeaderBottom=std::max(wrappedHeaderBottom,y+preferred.height());return fit;}
        }
        return RectF();
    };
    const RectF headingRect=fitHeaderCell(headingPreferred,40.);
    // Learn may place tabs between the title and search on this same row.
    // Keep their reserved slots; never move search over an adjacent tab.
    if(!cloud)search=fitHeaderCell(search,35.);
    if(headingRect.isValid()) {
        painter.save();painter.setClipRect(headingRect);
        heading(painter,headingRect,titleText,titleSize);painter.restore();
    }
    if (!cloud && search.isValid()) {
        drawFormSearch(painter,search,m_libraryQuery.empty()?uiText(u"Search"):m_libraryQuery,m_libraryQuery.empty());
        buttons.push_back({ search, Action::LibrarySearch, 0, uiText(u"Search") });
    }

    double tabs = top+(learn?learnHeader.tabsY:scoresHeader.tabsY);
    const bool headerWrapped=wrappedHeaderBottom>top;
    if(headerWrapped)tabs=std::max(tabs,wrappedHeaderBottom+4.);
    const int tabCount=learn?2:3;
    const double tabWidth=learn?learnTabWidth:scoresHeader.tabWidth;
    const double tabLeft=left+(learn?(headerWrapped?0.:learnHeader.tabsX):scoresHeader.tabsX);
    std::vector<RectF> tabSlots;
    for (double y=tabs;y+32.<=screen.bottom();y+=8.) {
        std::vector<RectF> preferred;
        for(int i=0;i<tabCount;++i)preferred.emplace_back(tabLeft+i*tabWidth,y,tabWidth-3.,32.);
        auto fitted=uiFitControls(painter,preferred,RectF(tabLeft,y,tabCount*tabWidth,32.),44.);
        if(y==tabs)tabSlots=fitted;
        if(std::all_of(fitted.begin(),fitted.end(),[](const RectF& r){return r.isValid();})){
            tabSlots=std::move(fitted);tabs=y;break;
        }
    }
    drawSegmentedGroup(painter,tabSlots,learn?int(m_advanced):recentTab?0:cloud?1:2,controlMotionKey(learn?Action::LearnTab:Action::HomeRecent,0,83));
    for (int i = 0; i < tabCount; ++i) {
        if(size_t(i)>=tabSlots.size()||!tabSlots[i].isValid())continue;
        const bool shortTab = tabWidth < std::min(120.,scoreTabWidth);
        const String title = learn ? uiText(i ? u"Classes" : u"Get started")
                             : i == 0 ? (shortTab ? uiText(u"Recent") : uiText(u"New & recent"))
                             : i == 1 ? (shortTab ? uiText(u"Cloud") : cloudTitle)
                             : uiText(u"Library");
        const bool selected = learn ? m_advanced == bool(i)
                              : i == 0 ? recentTab : i == 1 ? cloud : m_tab == Tab::Library;
        const RectF tab=tabSlots[i];
        painter.save();
        painter.setClipRect(tab);

        const double measured=tabMetrics.width(title);
        const int fontSize=std::clamp(int(std::floor(14.*(tab.width()-8.)/std::max(1.,measured))),10,14);
        label(painter, tab.adjusted(4., 0., -4., 0.), title, fontSize, selected ? text : secondary, AlignCenter);
        painter.restore();
        const auto action = learn ? Action::LearnTab : i == 0 ? Action::HomeRecent : i == 1 ? Action::HomeCloud : Action::HomeLibrary;
        buttons.push_back({ tab, action, i, title, selected });
    }
    if (cloud) {
        const double start = tabs + 40.;
        m_viewport = RectF(left, start, width, screen.bottom() - 7. - start);
        if (!m_viewport.isValid()) {
            return;
        }
        const auto lines = [&](const char16_t* key) {
            return wrap(uiText(key).toStdU16String(), size_t(std::max(12., (width - 28.) / 7.6)));
        };
        const auto account = lines(u"Sign in or manage your MuseScore.com account in your browser. The port never reads your password, account cookies or tokens.");
        const auto transfers = lines(u"Download your own MSCZ or MSCX from My scores, then open it below. Changes are local; upload the revised file through MuseScore.com to update the online score.");
#ifdef MUSE_LINUX_UI
        const auto providers = lines(u"Use your file manager to open or save a copy in a synced folder, if configured. The sync client manages upload and conflicts.");
#else
        const auto providers = lines(u"Choose a cloud storage provider in the Android file picker, if installed. Its document provider manages uploads and synchronization.");
#endif
        const auto limitation = lines(u"Native MuseScore.com sign-in and automatic score synchronization are not available in this community port.");
        const auto status = notice.empty() ? std::vector<String>{} : wrap(uiMessage(notice).toStdU16String(), size_t(std::max(12., (width - 28.) / 7.6)));
        const double contentHeight = 256. + 20. * (account.size() + transfers.size() + providers.size() + limitation.size() + status.size());
        m_maxOffset = std::max(0., contentHeight - m_viewport.height());
        m_offset = std::clamp(m_offset, 0., m_maxOffset);
        const double x = left + 12.;
        const double available = std::max(1., width - 24.);
        double y = start - m_offset + 12.;
        painter.save();
        painter.setClipRect(m_viewport);
        painter.fillRect(RectF(left, start - m_offset, width, contentHeight), windowTheme::background);
        const auto section = [&](const char16_t* title) {
            const auto bounds=uiFitRow(painter,RectF(x,y,available,26.),40.);
            if(bounds.isValid()){painter.save();painter.setClipRect(bounds);heading(painter,bounds,uiText(title),16);painter.restore();}
            y += 30.;
        };
        const auto paragraph = [&](const std::vector<String>& values) {
            for (const auto& line : values) {
                const auto bounds=uiFitRow(painter,RectF(x,y,available,20.),24.);
                if(bounds.isValid()){painter.save();painter.setClipRect(bounds);label(painter,bounds,line,13,secondary);painter.restore();}
                y += 20.;
            }
            y += 8.;
        };
        const auto button = [&](const char16_t* title, Action action, bool enabled) {
            const RectF bounds=uiFitControl(painter,RectF(x,y,std::min(available,300.),36.),44.,26.);
            if (bounds.intersects(m_viewport)) {
                windowTheme::field(painter, bounds, enabled ? windowTheme::stroke : track,
                                   action == Action::CloudAccountWebsite ? windowTheme::selected : windowTheme::fieldColor);
            }
            if(bounds.isValid())textButton(painter, buttons, bounds, title, action, 0, false, enabled, false, m_viewport);
            y += 44.;
        };
        section(u"MuseScore.com account");
        paragraph(account);
        button(u"Sign in / My scores", Action::CloudAccountWebsite, true);
        paragraph(transfers);
        button(u"Open a score file…", Action::OpenScore, scoreOperationsAvailable);
        section(u"Cloud storage providers");
        paragraph(providers);
        button(u"Save a copy…", Action::SaveCopy, scoreOperationsAvailable && scoreAvailable);
        paragraph(limitation);
        paragraph(status);
        painter.restore();
        drawListScrollBar(painter, m_viewport, contentHeight, m_offset, &buttons);
        return;
    }
    double toolbar=top+scoresHeader.toolsY;
    if(!learn&&scoresHeader.toolsY>=scoresHeader.tabsY)
        toolbar=std::max(toolbar,tabs+scoresHeader.toolsY-scoresHeader.tabsY);
    if (!learn) {
        const double toolsLeft=left+scoresHeader.toolsX;
        std::vector<RectF> slots;
        for(double y=toolbar;y+30.<=screen.bottom();y+=8.) {
            const std::vector<RectF> requested=selecting()
                ?std::vector<RectF>{RectF(toolsLeft+2.,y,62.,30.),RectF(toolsLeft+66.,y,30.,30.)}
                :std::vector<RectF>{RectF(toolsLeft+2.,y,30.,30.),RectF(toolsLeft+34.,y,30.,30.),RectF(toolsLeft+66.,y,30.,30.)};
            auto fitted=uiFitControls(painter,requested,RectF(toolsLeft,y,98.,30.),24.);
            if(y==toolbar)slots=fitted;
            if(std::all_of(fitted.begin(),fitted.end(),[](const RectF& r){return r.isValid();})){slots=std::move(fitted);toolbar=y;break;}
        }
        if(selecting()){
            if(slots.size()==2&&slots[0].isValid())textButton(painter,buttons,slots[0],u"Cancel",Action::HomeSelectionDone);
            if(slots.size()==2&&slots[1].isValid())iconButton(painter,buttons,slots[1],Icon::DELETE_TANK,Action::HomeRemoveSelected,0,false,true,{},uiText(u"Remove"));
        }else{
            const auto mode=m_orderMode==Order::Automatic?(m_hasManualOrder?Order::Custom:Order::Recent):m_orderMode;
            if(slots.size()==3&&slots[0].isValid())iconButton(painter,buttons,slots[0],Icon::ARROW_DOWN,Action::LibrarySort,0,mode!=Order::Recent,true,{},
                uiText(mode==Order::Title?u"Order: A–Z":mode==Order::Custom?u"Order: Custom":u"Order: Recent"));
            if(slots.size()==3&&slots[1].isValid())iconButton(painter,buttons,slots[1],Icon::GRID,Action::HomeGrid,0,m_grid,true,{},uiText(u"Grid view"));
            if(slots.size()==3&&slots[2].isValid())iconButton(painter,buttons,slots[2],Icon::LIST,Action::HomeList,0,!m_grid,true,{},uiText(u"List view"));
        }
    }
    double bottom = screen.bottom() - 7.;
    const double buttonWidth = std::min(width / (learn ? 1. : 3.) - 4., 144.);
    auto footer = [&](const RectF& rect, const char16_t* title, Action action, bool primary) {
        if(!rect.isValid())return;
        windowTheme::fill(painter, rect, primary ? windowTheme::active : track);
        textButton(painter, buttons, rect, title, action, 0, false, !selecting() && (action == Action::SoundLibrary || learn || scoreOperationsAvailable));
    };
    if (!learn) {
        std::vector<RectF> slots;
        for(double y=bottom-31.;y>=std::max(toolbar+30.,tabs+32.);y-=8.) {
            auto fitted=uiFitControls(painter,{RectF(left,y,buttonWidth,31.),RectF(right-2.*buttonWidth-5.,y,buttonWidth,31.),RectF(right-buttonWidth,y,buttonWidth,31.)},RectF(left,y,width,31.),44.);
            if(y==bottom-31.)slots=fitted;
            if(std::all_of(fitted.begin(),fitted.end(),[](const RectF& r){return r.isValid();})){slots=std::move(fitted);bottom=y+31.;break;}
        }
        if(slots.size()==3){
            footer(slots[0],u"Components",Action::SoundLibrary,false);
            footer(slots[1],u"New score",Action::NewScore,true);
            footer(slots[2],u"Open other…",Action::OpenScore,false);
        }
    }
    if (learn) {
        navigation(2, Icon::QUESTION_MARK, Action::Handbook, u"Handbook", false);
    }
    const auto statusText=selecting()?uiText(u"Selected")+u": "+String::number(int(selectedIds().size())):uiMessage(notice);
    const double status=statusText.empty()||learn?0.:24.;
    if(const auto statusRect=uiFitRow(painter,RectF(left,bottom-31.-status-4.,width,status));statusRect.isValid())label(painter,statusRect,statusText,13,secondary);
    const double start = learn ? std::max(top+learnHeader.contentY,tabs+36.) : std::max({top+scoresHeader.contentY,tabs+36.,toolbar+36.});
    m_viewport = RectF(left, start, width, (learn ? screen.bottom() - 6. : bottom - 39. - status) - start);
    if (!m_viewport.isValid()) {
        return;
    }
    const auto& entries = recentTab ? recent : library;
    const auto query = librarySortKey(m_libraryQuery);
    std::vector<int> matches;
    std::vector<String> course;
    if (learn && m_advanced) {
        const auto description = uiText(u"Welcome to Mastering MuseScore – the most comprehensive resource for learning the world’s most popular music notation software! My name is Marc Sabatella, and I have been helping develop, support, and promote MuseScore since its initial release over ten years ago.\n\nWhether you are just getting started with music notation software, or are a power user eager to explore advanced engraving and playback techniques, my flagship online course Mastering MuseScore covers everything you need to know to get the most out of MuseScore.\n\nIn addition, Mastering MuseScore features a supportive community of musicians, with discussion spaces, live streams, and other related courses and services to help you create your best music. Take advantage of this opportunity to learn MuseScore from one of its most recognized experts!\n\n(Note: Mastering MuseScore is available in English only)").toStdU16String();
        if (query.empty() || librarySortKey(String(description.c_str()) + u" Marc Sabatella " + uiText(u"Marc Sabatella")).contains(query)) {
            course = wrap(description, size_t(std::max(12., (width - 52.) / 7.6)));
        }
    } else if (learn) {
        for (size_t i = 0; i < std::size(videos); ++i) {
            if (query.empty() || librarySortKey(String(videos[i].title) + u" " + uiText(videos[i].title) + u" " + videos[i].author).contains(query)) {
                matches.push_back(int(i));
            }
        }
    } else {
        std::vector<int> ordered;
        for(size_t i=0;i<entries.size();++i)ordered.push_back(int(i));
        const auto mode=m_orderMode==Order::Automatic?(m_hasManualOrder?Order::Custom:Order::Recent):m_orderMode;
        if(!m_reorderPreview.empty()){
            std::stable_sort(ordered.begin(),ordered.end(),[&](int a,int b){return std::find(m_reorderPreview.begin(),m_reorderPreview.end(),entries[a].id)<std::find(m_reorderPreview.begin(),m_reorderPreview.end(),entries[b].id);});
        }else if(mode==Order::Title){
            std::stable_sort(ordered.begin(),ordered.end(),[&](int a,int b){return librarySortKey(entries[a].title)<librarySortKey(entries[b].title);});
        }else if(mode==Order::Recent){
            std::stable_sort(ordered.begin(),ordered.end(),[&](int a,int b){return entries[a].modified!=entries[b].modified?entries[a].modified>entries[b].modified:entries[a].id>entries[b].id;});
        }
        m_order.clear();
        for(int i:ordered){
            m_order.push_back(entries[i].id);
            if(query.empty()||librarySortKey(entries[i].title).contains(query)){matches.push_back(i);m_visibleIds.push_back(entries[i].id);}
        }
        m_selection.retain(m_order);
    }
    const bool grid=m_grid||learn;
    const bool addTile=!learn&&m_grid&&recentTab&&query.empty();
    if(addTile)matches.insert(matches.begin(),-1); // fixed slot; never in selection/order IDs
    const bool thumbnailGrid=grid&&!(learn&&m_advanced);
    auto spacing=thumbnailGrid?(learn?gallerySpacing(compact):scoreGallerySpacing(compact)):galleryListSpacing(compact);
    if(learn&&m_advanced)spacing.inset=0.;
    const double inset=spacing.inset;
    // The scrollbar stays at the viewport edge, inside the symmetric empty
    // margin. Never subtract a second right-only gutter from thumbnails.
    // The rail may touch the invisible selection pad, never the paper or text.
    static_assert(scoreGallerySpacing(true).inset+scoreGalleryPaperPadding>scrollRailInset);
    const double available=galleryContentWidth(width,spacing,thumbnailGrid?0.:scrollRailInset);
    const auto lessonGrid = learningGrid(available, compact);
    const auto scoreGrid=scoreGalleryGrid(available,compact);
    const double gap=learn?lessonGrid.gap:scoreGrid.gap;
    const int columns=learn?lessonGrid.columns:grid?scoreGrid.columns:1;
    const double tile=learn?lessonGrid.tile:scoreGrid.tile;
    const double cover=tile*(learn?9./16.:scoreGalleryPaperAspect);
    const double cardHeight=learn?cover+learningCaptionHeight:grid?scoreGalleryCardHeight(tile):44.;
    const double rowGap=spacing.rowGap;
    const double rowHeight=cardHeight+rowGap;
    const auto rows=(matches.size()+columns-1)/columns;
    const double contentHeight=course.empty() ? GallerySpacing{inset,gap,rowGap}.contentHeight(rows,cardHeight)
                                               : 225.+20.*course.size();
    m_maxOffset = std::max(0., contentHeight - m_viewport.height());
    m_offset = std::clamp(m_offset, 0., m_maxOffset);
    const double body = start - m_offset+inset;
    if(!learn||!m_advanced)windowTheme::fill(painter,m_viewport,interfaceLearningViewport,windowTheme::Shape::Window);
    painter.save();
    painter.setClipRect(m_viewport);
    if (!course.empty()) {
        painter.fillRect(RectF(left, body, available, contentHeight), windowTheme::background);
        const double portrait = compact ? 60. : 110.;
        if(const auto r=uiFitControl(painter,RectF(left+16.,body+16.,portrait,portrait),32.,32.);r.isValid())coverImage(painter,r,instructor);
        const double x = left + portrait + 32.;
        if(const auto r=uiFitRow(painter,RectF(x,body+21.,right-x,19.));r.isValid())label(painter,r,u"Instructor",12,secondary);
        if(const auto r=uiFitRow(painter,RectF(x,body+42.,right-x,32.));r.isValid()){painter.save();painter.setClipRect(r);heading(painter,r,uiText(u"Marc Sabatella"),compact?16:22);painter.restore();}
        if(const auto r=uiFitRow(painter,RectF(x,body+76.,right-x,22.));r.isValid())label(painter,r,u"Creator, Mastering MuseScore",14,text);
        double y = body + 140.;
        for (const auto& line : course) {
            if(const auto r=uiFitRow(painter,RectF(left+20.,y,available-40.,20.));r.isValid()){painter.save();painter.setClipRect(r);label(painter,r,line,14,text);painter.restore();}
            y += 20.;
        }
        const auto courseButton=uiFitControl(painter,RectF(left+16.,y+20.,std::min(260.,available-32.),34.),44.,26.);
        if(courseButton.isValid())textButton(painter, buttons, courseButton,
                   u"Mastering MuseScore", Action::LearnCourse, 0, true, true, false, m_viewport);
    } else if (matches.empty()) {
        const auto emptyRow=uiFitRow(painter,RectF(m_viewport.left(),m_viewport.center().y()-16.,m_viewport.width(),32.));
        if(emptyRow.isValid())label(painter, emptyRow, learn ? u"No results found" : query.empty() && !recentTab
              ? u"Use File → Save to Library from an open score." : u"No scores match this search.", 14, secondary, AlignCenter);
    }
    struct OverlayCard { int index; RectF slot,visual; double lift,compactness,tilt; unsigned rank; bool detailed; };
    std::vector<OverlayCard> overlays;
    const auto now=Clock::now();advanceCompactChain(now,reducedMotion);
    const auto motionElapsed=std::chrono::duration<double,std::milli>(now-(m_liftSettling?m_settleStart:m_liftStart)).count();
    const auto scoreAction=recentTab?Action::RecentScore:Action::LibraryScore;
    const auto paintScoreCard=[&](int index,const RectF& card,bool overlay){
        const bool selectedCard=m_selection.has(entries[index].id);
        if(!grid){
            scoreRow(painter,buttons,entries[index],card,m_viewport,scoreAction,index,!overlay&&scoreOperationsAvailable,selectedCard);
            return;
        }
        const auto shape=scoreGalleryCard(card.width(),card.height());
        const RectF paper(card.left()+shape.padding,card.top()+shape.padding,shape.pageWidth,shape.pageHeight);
        const auto title=entries[index].title;
        if(selectedCard)windowTheme::fill(painter,card,windowTheme::selected,windowTheme::Shape::Window);
        scorePaper(painter,paper);
        coverImage(painter,paper.adjusted(3.,3.,-3.,-3.),entries[index].preview,true);
        painter.save();painter.setClipRect(card);
        label(painter,RectF(paper.left(),card.top()+shape.titleY,paper.width(),22.),title,14,text,AlignCenter);
        label(painter,RectF(paper.left(),card.top()+shape.dateY,paper.width(),18.),dateLabel(entries[index].modified),12,secondary,AlignCenter);
        painter.restore();
        if(!overlay&&scoreOperationsAvailable)buttons.push_back({card.intersected(m_viewport),scoreAction,index,title,selectedCard});
    };
    std::vector<RectF> gridSlots;
    bool useGridSlots=false;
    for (size_t i = 0; i < matches.size(); ++i) {
        const int index = matches[i];
        const double nominalX=left+inset+(i%columns)*(tile+gap);
        const double nominalY=body+(i/columns)*rowHeight;
        const RectF preferred(nominalX,nominalY,grid?tile:available,cardHeight);
        if(grid&&i%columns==0){
            std::vector<RectF> row;
            for(size_t col=0;col<size_t(columns)&&i+col<matches.size();++col)
                row.emplace_back(left+inset+col*(tile+gap),nominalY,tile,cardHeight);
            gridSlots=uiFitControls(painter,row,RectF(left+inset,nominalY,available,cardHeight),72.);
            useGridSlots=std::all_of(gridSlots.begin(),gridSlots.end(),[](const RectF& r){return r.isValid();});
        }
        const bool lifted=!learn&&index>=0&&m_liftedCards.count(entries[index].id);
        if(!preferred.intersects(m_viewport)&&!lifted)continue;
        // The common row allocator reserves unaffected cards; only blocked
        // siblings may move. When the row cannot hold all cards, fall back
        // to bounds inside each original cell (including vertical fitting)
        // without dropping or reordering any underlying scroll item.
        auto card=lifted&&!preferred.intersects(m_viewport)?preferred:grid&&useGridSlots?gridSlots[i%columns]:
            uiFitControl(painter,preferred,std::min(preferred.width(),grid?72.:55.),std::min(preferred.height(),grid?92.:32.));
        if (!card.isValid() || (!card.intersects(m_viewport)&&!lifted)) {
            continue;
        }
        const bool isAdd=!learn&&index<0;
        if(!learn&&grid){
            const auto shape=scoreGalleryCard(card.width(),card.height());
            if(shape.pageWidth<=0.)continue;
            // Refit the whole card as one rectangle; preserve equal padding.
            card=RectF(card.left()+(card.width()-shape.width)/2.,card.top(),shape.width,shape.height);
        }
        if(!learn&&!isAdd){
            const auto& id=entries[index].id;
            if(card.intersects(m_viewport))m_cardSlots[id]=card.intersected(m_viewport);
            if(m_liftedCards.count(id)){
                // Lifted cards leave layout holes; hit-tests stay at logical slots.
                m_previousSlots[id]=card;m_cardAnimations.erase(id);
                double lift=0.,compactness=0.,tilt=0.;const auto visual=liftedCard(id,card,lift,compactness,tilt,reducedMotion,now);
                const unsigned rank=m_liftedCards.at(id).rank;
                const double gather=galleryGatherAmount(motionElapsed,rank,reducedMotion);
                const double fan=galleryFanAmount(motionElapsed,rank,reducedMotion);
                if(galleryDeckPaintCard(rank,gather,m_liftSettling))
                    overlays.push_back({index,card,visual,lift,compactness,tilt,rank,galleryDeckDetailedCard(rank,m_liftSettling,fan)});
                // Released overlays remain interactive during the staggered
                // settle. Active drags still have no duplicate hit buttons.
                if(m_liftSettling&&scoreOperationsAvailable&&card.intersects(m_viewport))
                    buttons.push_back({card.intersected(m_viewport),scoreAction,index,entries[index].title,m_selection.has(id)});
                continue;
            }
            card=animatedCard(id,card,reducedMotion);
            paintScoreCard(index,card,false);continue;
        }
        const double x=card.left(),y=card.top(),tileWidth=card.width();
        const double coverHeight=std::min({cover,tileWidth*9./16.,std::max(1.,card.height()-learningCaptionHeight)});
        const RectF page(x,y,tileWidth,coverHeight);
        if (learn) {
            const auto& video = videos[index];
            const auto coverIt = m_covers.find(index);
            if (coverIt != m_covers.end()) {
                coverImage(painter,page,coverIt->second,true);
            } else {
                windowTheme::fill(painter,page,windowTheme::raised,windowTheme::Shape::Window);
                drawEditorIcon(painter, page, Icon::PLAY_FILL, true);
            }
            painter.save();painter.setClipRect(card.intersected(m_viewport));
            // A genuine video caption may occupy two lines. Use real glyph
            // metrics and word boundaries rather than estimated characters.
            Font captionFont(u"Studio UI",Font::Type::Text);
            captionFont.setBold(true);captionFont.setPointSizeF(14.*72./draw::DPI);
            painter.setPen(Pen(windowTheme::title));
            drawFittedUiText(painter,RectF(x,page.bottom()+5.,tileWidth,36.),AlignLeft|AlignTop,
                uiText(video.title),captionFont,UiTextFlow::Paragraph);
            char duration[20];
            std::snprintf(duration,sizeof(duration),"%d:%02d",video.seconds/60,video.seconds%60);
            const auto time=String::fromUtf8(duration);
            label(painter,RectF(x,page.bottom()+43.,std::max(0.,tileWidth-48.),20.),String(video.author),12,secondary);
            label(painter,RectF(x+std::max(0.,tileWidth-48.),page.bottom()+43.,std::min(48.,tileWidth),20.),time,12,secondary,AlignRight|AlignVCenter);
            painter.restore();
            buttons.push_back({ card.intersected(m_viewport), Action::LearnVideo, index, uiText(video.title) });
        } else { // The fixed New score tile is never dragged or reordered.
            const auto shape=scoreGalleryCard(card.width(),card.height());
            const RectF paper(card.left()+shape.padding,card.top()+shape.padding,shape.pageWidth,shape.pageHeight);
            const auto title=uiText(u"New score");
            windowTheme::fill(painter,paper,windowTheme::background,windowTheme::Shape::Window);
            label(painter,paper,u"+",64,selecting()?secondary:text,AlignCenter);
            painter.save();painter.setClipRect(card.intersected(m_viewport));
            label(painter,RectF(paper.left(),card.top()+shape.titleY,paper.width(),22.),title,14,text,AlignCenter);
            painter.restore();
            if(scoreOperationsAvailable&&!selecting())buttons.push_back({card.intersected(m_viewport),Action::NewScore,0,title,false});
        }
    }
    // Back-to-front deck order remains stable as cards gather and fan out.
    // Hide the fully gathered excess depth; all IDs still reorder together.
    std::stable_sort(overlays.begin(),overlays.end(),[](const auto& a,const auto& b){return a.rank>b.rank;});
    for(const auto& item:overlays){
        const auto& rect=item.visual;
        if(!rect.isValid()||!rect.intersects(m_viewport))continue;
        const RectF local(0.,0.,item.slot.width(),item.slot.height());
        const auto shape=scoreGalleryCard(local.width(),local.height());
        const RectF paper(shape.padding,shape.padding,shape.pageWidth,shape.pageHeight);
        const auto compact=galleryCompactSurface({0.,0.,local.width(),local.height()},
            {paper.x(),paper.y(),paper.width(),paper.height()},item.compactness);
        const RectF localSurface=grid?RectF(compact.x,compact.y,compact.w,compact.h):local;
        const double sx=rect.width()/item.slot.width(),sy=rect.height()/item.slot.height();
        const double scale=std::min(sx,sy);
        const auto origin=grid?rect.center()-PointF(local.width()*scale/2.,local.height()*scale/2.):rect.topLeft();
        const RectF surface=grid?RectF(origin.x()+localSurface.x()*scale,origin.y()+localSurface.y()*scale,
            localSurface.width()*scale,localSurface.height()*scale):rect;
        // Rotate the visible sheet and its shadow together around the same
        // local center. Logical hitboxes and reorder slots do not rotate.
        painter.save();
        if(std::abs(item.tilt)>.01){painter.translate(surface.center());painter.rotate(item.tilt);painter.translate(PointF(-surface.center().x(),-surface.center().y()));}
        if(item.lift>0.&&item.rank<=galleryDeckMaxDepth){
            const auto radius=windowTheme::radius(surface,windowTheme::Shape::Window);
            const int layers=item.compactness>0.&&item.rank>0?3:6;
            const double shadowStrength=1.-item.compactness*(item.rank>0?.55:.15);
            for(int depth=layers;depth>0;--depth){
                const double spread=depth*1.5*item.lift;
                auto shade=windowTheme::shadow(int(std::round(7.*item.lift*shadowStrength)));
                windowTheme::fillRadius(painter,surface.padded(spread).translated(0.,4.*item.lift),shade,radius+spread);
            }
        }
        painter.save();painter.translate(origin);
        // Uniform scaling keeps the paper A4 even if cutout fitting changes
        // the target slot during the transition. No background under labels
        // remains when the compact deck has gathered.
        painter.scale(grid?scale:sx,grid?scale:sy);
        if(grid&&item.compactness>0.){
            windowTheme::fill(painter,localSurface,windowTheme::selected,windowTheme::Shape::Window);
            scorePaper(painter,paper);
            if(item.detailed)coverImage(painter,paper.adjusted(3.,3.,-3.,-3.),entries[item.index].preview,true);
            const double caption=galleryCaptionOpacity(item.compactness);
            if(caption>0.&&item.detailed){
                auto ink=text,sub=secondary;ink.setAlpha(int(std::round(255.*caption)));sub.setAlpha(int(std::round(255.*caption)));
                painter.save();painter.setClipRect(local);
                label(painter,RectF(paper.left(),shape.titleY,paper.width(),22.),entries[item.index].title,14,ink,AlignCenter);
                label(painter,RectF(paper.left(),shape.dateY,paper.width(),18.),dateLabel(entries[item.index].modified),12,sub,AlignCenter);
                painter.restore();
            }
        }else if(item.detailed)paintScoreCard(item.index,local,true);
        else{
            windowTheme::fill(painter,local,windowTheme::selected,windowTheme::Shape::Window);
            if(grid)scorePaper(painter,paper);
        }
        painter.restore();painter.restore();
        if(grid&&item.rank==0&&item.compactness>0.&&m_selection.ids().size()>1){
            // One small count badge, not a check mark. Position and font use
            // screen units so the count remains legible on a compact deck.
            const auto count=String::number(int(m_selection.ids().size()));
            const double badgeW=m_selection.ids().size()>99?28.:m_selection.ids().size()>9?24.:19.;
            const RectF badge(surface.right()-badgeW*.64,surface.top()-7.,badgeW,19.);
            auto fill=windowTheme::raised,ink=windowTheme::title;
            const int alpha=int(std::round(255.*item.compactness));fill.setAlpha(alpha);ink.setAlpha(alpha);
            windowTheme::fillRadius(painter,badge,fill,9.5);
            label(painter,badge,count,11,ink,AlignCenter);
        }
    }
    painter.restore();
    drawListScrollBar(painter, m_viewport, contentHeight, m_offset, &buttons);
    m_reorderChanged=false;
}
}
