// SPDX-License-Identifier: GPL-3.0-only
#include "score_session.h"
#include "score_image_hash.h"
#ifdef MUSE_ANDROID_PACK_FONTS
#include "font_asset_codec.h"
#endif

#include <algorithm>
#include <cmath>
#include <limits>
#include <mutex>
#include <sstream>
#include <string_view>
#include <unordered_map>
#include <unordered_set>

#include "draw/drawmodule.h"
#include "draw/internal/ifontsdatabase.h"
#include "draw/painter.h"
#include "engraving/compat/midi/compatmidirender.h"
#include "engraving/compat/mscxcompat.h"
#include "engraving/compat/engravingcompat.h"
#include "engraving/types/constants.h"
#include "midi_import.h"
#include "engraving/compat/scoreaccess.h"
#include "engraving/dom/instrument.h"
#include "engraving/dom/excerpt.h"
#include "engraving/dom/instrtemplate.h"
#include "engraving/dom/masterscore.h"
#include "engraving/dom/measure.h"
#include "engraving/dom/sig.h"
#include "engraving/dom/mscore.h"
#include "engraving/dom/page.h"
#include "engraving/dom/repeatlist.h"
#include "engraving/dom/part.h"
#include "engraving/engravingmodule.h"
#include "engraving/engravingerrors.h"
#include "engraving/infrastructure/localfileinfoprovider.h"
#include "engraving/infrastructure/mscreader.h"
#include "engraving/editing/editdata.h"
#include "engraving/editing/undo.h"
#include "engraving/rw/mscsaver.h"
#include "engraving/rw/write/writecontext.h"
#include "engraving/rendering/iscorerenderer.h"
#include "global/io/buffer.h"
#include "global/defer.h"
#include "global/io/internal/memfilesystem.h"
#include "global/modularity/ioc.h"
#include "global/serialization/xmlstreamreader.h"
#include "global/serialization/zipreader.h"
#include "importexport/guitarpro/internal/guitarproconfiguration.h"
#include "importexport/guitarpro/internal/guitarproreader.h"
#include "importexport/lyricsexport/internal/lrcdata.h"
#include "importexport/mei/internal/meiexporter.h"
#include "importexport/mei/internal/meiimporter.h"
#include "importexport/midi/internal/midiexport/exportmidi.h"
#include "importexport/musicxml/internal/export/exportmusicxml.h"
#include "importexport/tabledit/internal/tableditreader.h"
#include "importexport/musicxml/internal/import/importmusicxml.h"

#include "engraving_configuration.h"
#include "mei_configuration.h"
#include "musicxml_configuration.h"

namespace muse::android {
namespace {
using namespace mu::engraving;
constexpr auto demoPath = ":/examples/Amazing Grace.mscz";

class AndroidApplication final : public IApplication
{
public:
    String name() const override { return u"MuseScore Studio Android"; }
    String title() const override { return name(); }
    bool unstable() const override { return true; }
    Version version() const override { return Version(MUSE_ANDROID_ENGINE_VERSION); }
    Version fullVersion() const override { return version(); }
    String build() const override { return {}; }
    String revision() const override { return String::fromUtf8(MUSE_ANDROID_ENGINE_REVISION); }
    RunMode runMode() const override { return RunMode::GuiApp; }
    bool noGui() const override { return false; }
    void setup() override {}
    void finish() override {}
    void restart() override {}
    modularity::ContextPtr setupNewContext() override { return nullptr; }
    int contextCount() const override { return 1; }
    std::vector<modularity::ContextPtr> contexts() const override { return { nullptr }; }
    const modularity::ContextPtr iocContext() const override { return nullptr; }
    modularity::ModulesIoC* ioc() const override { return modularity::globalIoc(); }
    void processEvents() override {}
};

struct EngravingRuntime {
    draw::DrawModule draw;
    EngravingModule engraving;
    std::shared_ptr<io::MemFileSystem> files;
    std::vector<CatalogEntry> templates;
    std::mutex initMutex;
    bool ready=false;

    ~EngravingRuntime()
    {
        if (files) {
            engraving.onDestroy();
        }
    }
};

EngravingRuntime& runtime()
{
    static EngravingRuntime instance;
    return instance;
}
}

Ret initializeEngraving(const AssetReader& readAsset, const std::string& dataPath, StartupProgress* progress)
{
    auto& engine = runtime();
    std::lock_guard lock(engine.initMutex);
    const auto stage = [&](StartupModule module,uint32_t done=0,uint32_t total=1) {
        if(progress)progress->report(module,done,total);
    };
    if (engine.ready) {
        stage(StartupModule::Instruments,1);
        return make_ok();
    }
    // A failed initialization after publishing IoC services cannot safely
    // register a second copy. Report the error instead of assuming readiness.
    if (engine.files) return make_ret(Ret::Code::UnknownError,"Incomplete engraving initialization; restart MuseScore Studio");
    stage(StartupModule::Index);
    const ByteArray manifest = readAsset("engraving-assets.txt");
    if (manifest.empty()) {
        return make_ret(Ret::Code::UnknownError, "Unable to read the engraving assets index");
    }

    auto files = std::make_shared<io::MemFileSystem>();
    std::istringstream paths(std::string(reinterpret_cast<const char*>(manifest.constData()), manifest.size()));
    std::vector<std::string> assetPaths;
    for (std::string path; std::getline(paths,path);) if(!path.empty())assetPaths.push_back(std::move(path));
    if(assetPaths.empty())return make_ret(Ret::Code::UnknownError,"Empty engraving assets index");
    stage(StartupModule::Assets,0,uint32_t(assetPaths.size()));
    uint32_t completedAssets=0;
#ifdef MUSE_ANDROID_PACK_FONTS
    std::unordered_set<std::string> bundledAssets;
    const ByteArray bundleCount=readAsset("fonts/bundle-count.txt");
    if (!bundleCount.empty()) {
        const auto invalidBundle=[] { return make_ret(Ret::Code::UnknownError,"Invalid packed font bundle"); };
        if (bundleCount.size()>2) return invalidBundle();
        unsigned count=0;
        for (uint8_t c:std::span<const uint8_t>(bundleCount.constData(),bundleCount.size())) {
            if (c<'0' || c>'9') return invalidBundle();
            count=count*10+(c-'0');
        }
        if (!count || count>64) return invalidBundle();
        const std::unordered_set<std::string> expected(assetPaths.begin(),assetPaths.end());
        if (expected.size()!=assetPaths.size()) return invalidBundle();
        for (unsigned number=0;number<count;++number) {
            const ByteArray bundle=readAsset("fonts/bundles/group-"+std::to_string(number)+".brfont");
            if (!unpackFontBundle(std::span<const uint8_t>(bundle.constData(),bundle.size()),
                    [&](const std::string& path) {
                        return expected.contains(path) && !bundledAssets.contains(path) &&
                                readAsset(path).empty() && readAsset(path+".brfont").empty();
                    },
                    [&](const std::string& path,std::span<const uint8_t> bytes) {
                        if (!bundledAssets.insert(path).second) return false;
                        files->writeFile(":/"+path,ByteArray(bytes.data(),bytes.size()));
                        stage(StartupModule::Assets,++completedAssets,uint32_t(assetPaths.size()));
                        return true;
                    })) return invalidBundle();
        }
    }
#endif
    for (size_t i=0;i<assetPaths.size();++i) {
        const auto& path=assetPaths[i];
#ifdef MUSE_ANDROID_PACK_FONTS
        if (bundledAssets.contains(path)) continue;
#endif
        ByteArray contents = readAsset(path);
#ifdef MUSE_ANDROID_PACK_FONTS
        if (contents.empty() && (path.ends_with(".ttf") || path.ends_with(".otf"))) {
            const ByteArray packed = readAsset(path + ".brfont");
            if (!packed.empty()) {
                const auto decoded = unpackFont(std::span<const uint8_t>(packed.constData(), packed.size()));
                if (decoded) contents = ByteArray(decoded->data(), decoded->size());
            }
        }
#endif
        if (contents.empty()) return make_ret(Ret::Code::UnknownError, "Missing engraving asset " + path);
        files->writeFile(":/"+path, contents);
        stage(StartupModule::Assets,++completedAssets,uint32_t(assetPaths.size()));
    }
    stage(StartupModule::Templates);
    const ByteArray catalog = files->readFile(":/templates/catalog.tsv").val;
    std::istringstream templateRows(std::string(catalog.constChar(), catalog.size()));
    for (std::string row; std::getline(templateRows, row);) {
        std::istringstream columns(row);
        std::string group, name, path;
        if (std::getline(columns, group, '\t') && std::getline(columns, name, '\t') && std::getline(columns, path)) {
            engine.templates.push_back({ String::fromStdString(group), String::fromStdString(name), ":/" + path, {} });
        }
    }

    stage(StartupModule::Services);
    auto ioc = modularity::globalIoc();
    ioc->registerExport<IApplication>("android", new AndroidApplication());
    ioc->registerExport<ICryptographicHash>("android", new ScoreImageHash());
    ioc->registerExport<io::IFileSystem>("android", files);
    ioc->registerExport<mu::iex::musicxml::IMusicXmlConfiguration>("android", new MusicXmlConfiguration());
    ioc->registerExport<mu::iex::mei::IMeiConfiguration>("android", new MeiConfiguration());
    ioc->registerExport<mu::iex::guitarpro::IGuitarProConfiguration>("android", new mu::iex::guitarpro::GuitarProConfiguration());
    ioc->registerExport<IEngravingConfiguration>("android", std::make_shared<EngravingConfiguration>(dataPath));
    engine.files = files;
    engine.draw.registerExports();
    engine.engraving.registerExports();
    stage(StartupModule::Fonts);
    engine.draw.onInit(IApplication::RunMode::GuiApp);
    auto fonts = ioc->resolve<draw::IFontsDatabase>("android");
    fonts->addFont(draw::FontDataKey(u"Studio UI"), ":/fonts/NotoSans-Regular.ttf");
    fonts->addFont(draw::FontDataKey(u"Studio UI", true, false), ":/fonts/NotoSans-Bold.ttf");
    fonts->addFont(draw::FontDataKey(u"MusescoreIcon"), ":/fonts/MusescoreIcon.ttf");
    fonts->setDefaultFont(draw::Font::Type::Icon, draw::FontDataKey(u"MusescoreIcon"));
    fonts->addFallbackFont(draw::Font::Type::Text, draw::FontDataKey(u"FreeSerif"));
    fonts->addFallbackFont(draw::Font::Type::Text, draw::FontDataKey(u"FreeSans"));
    stage(StartupModule::Engraving);
    engine.engraving.onInit(IApplication::RunMode::GuiApp);
    stage(StartupModule::Instruments);
    loadInstrumentTemplates(":/engraving/instruments/instruments.xml");
    loadInstrumentTemplates(":/engraving/instruments/orders.xml");
    engine.ready=true;
    stage(StartupModule::Instruments,1);
    return make_ok();
}

ScoreSession::ScoreSession() = default;
ScoreSession::~ScoreSession() = default;

const std::vector<CatalogEntry>& scoreTemplates()
{
    return runtime().templates;
}

Ret ScoreSession::openScore(const std::string& name, const ByteArray& contents)
{
    if (!runtime().files || contents.empty()) {
        return make_ret(Ret::Code::UnknownError, "The score file is empty or unavailable");
    }
    const std::string_view bytes(contents.constChar(), contents.size());
    if (bytes.starts_with("MThd")) {
        const auto xml = MidiImport().convert(contents);
        return xml.empty() ? make_ret(Err::FileBadFormat) : openScore("MIDI.musicxml", xml);
    }
    if (bytes.starts_with("PK")) {
        io::Buffer buffer(ByteArray::fromRawData(contents.constData(), contents.size()));
        if (!buffer.open(io::IODevice::ReadOnly)) {
            return make_ret(Err::FileBadFormat);
        }
        ZipReader archive(&buffer);
        const auto entries = archive.fileInfoList();
        uint64_t budget = 256 * 1024 * 1024;
        if (archive.hasError() || entries.empty() || entries.size() > 16384) {
            return make_ret(Err::FileBadFormat);
        }
        for (const auto& item : entries) {
            if (item.isSymLink || item.size > budget) {
                return make_ret(Err::FileBadFormat);
            }
            budget -= item.size;
        }
    }
    const std::string path = "/scores/" + name;
    runtime().files->writeFile(path, contents);
    const Ret result = open(path);
    runtime().files->remove(path);
    return result;
}

Ret ScoreSession::openExample()
{
    return open(demoPath);
}

Ret ScoreSession::openSharedScore(const ByteArray& contents, const String& fallbackTitle, bool importedFallback)
{
    if (contents.empty()) {
        return make_ret(Err::FileBadFormat);
    }
    const auto openImport = [&](const char* name) {
        const auto result = openScore(name, contents);
        if (result) {
            m_importedTitleFallback = importedFallback || fallbackTitle.empty();
            m_openedTitle = m_importedTitleFallback ? String(u"Imported score") : fallbackTitle;
        }
        return result;
    };
    const std::string_view data(contents.constChar(), contents.size());
    if (data.starts_with("MThd")) {
        return openImport("Imported score.mid");
    }
    if (data.starts_with("ptab")) {
        return openImport("Imported score.ptb");
    }
    if (data.starts_with("BCFZ") || data.starts_with("BCFS")) {
        return openImport("Imported score.gpx");
    }
    if (data.size() >= 31 && (data.substr(1).starts_with("FICHIER GUITAR PRO ")
                              || data.substr(1).starts_with("FICHIER GUITARE PRO "))) {
        return openImport("Imported score.gtp");
    }
    if (data.size() >= 0xce && contents[0] == 0x10 && contents[1] == 0 && data.substr(0x38, 4) == "debt"
        && contents[0xcd] == 10) {
        return openImport("Imported score.tef");
    }
    if (contents.size() >= 4 && contents[0] == 'P' && contents[1] == 'K') {
        io::Buffer buffer(ByteArray::fromRawData(contents.constData(), contents.size()));
        if (!buffer.open(io::IODevice::ReadOnly)) {
            return make_ret(Err::FileBadFormat);
        }
        ZipReader archive(&buffer);
        const auto files = archive.fileInfoList();
        if (std::any_of(files.begin(), files.end(), [](const auto& file) {
            return file.filePath == "Content/score.gpif";
        })) {
            return openImport("Imported score.gp");
        }
        const auto container = std::find_if(files.begin(), files.end(), [](const auto& file) {
            return file.filePath == "META-INF/container.xml";
        });
        const bool isMxl = container != files.end() && std::none_of(files.begin(), files.end(), [](const auto& file) {
            return io::suffix(file.filePath) == "mscx";
        });
        return openImport(isMxl ? "Imported score.mxl" : "Imported score.mscz");
    }
    XmlStreamReader xml(contents);
    if (xml.readNextStartElement()) {
        const auto tag = xml.name();
        if (tag == "mei") {
            return openImport("Imported score.mei");
        }
        if (tag == "score-partwise" || tag == "score-timewise") {
            return openImport("Imported score.musicxml");
        }
        if (tag == "museScore") {
            return openImport("Imported score.mscx");
        }
    }
    return make_ret(Err::FileBadFormat);
}

Ret ScoreSession::newScore(ScoreTemplate scoreTemplate)
{
    return openTemplate(scoreTemplate == ScoreTemplate::Piano ? ":/templates/04-Solo/04-Piano/04-Piano.mscz"
                        : ":/templates/01-General/01-Treble_Clef/01-Treble_Clef.mscz");
}

Ret ScoreSession::newScoreFromTemplate(size_t index, const ScoreMetadata& metadata, const NewScoreSettings* settings)
{
    if (index >= scoreTemplates().size()) {
        return make_ret(Ret::Code::UnknownError, "Choose a score template");
    }
    if (settings && !validNewScoreSettings(*settings)) {
        return make_ret(Ret::Code::UnknownError, "Choose valid template settings");
    }
    const Ret opened = openTemplate(scoreTemplates()[index].identifier);
    if (opened) {
        if (settings) {
            applyNewScoreSettings(*settings);
            markSaved();
        }
        applyNewScoreMetadata(metadata);
    }
    return opened;
}

Ret ScoreSession::openTemplate(const std::string& path)
{
    const Ret result = open(path);
    if (result) {
        m_score->setMetaTag(u"workTitle", u"Untitled score");
        m_untitledTitleFallback = true;
        markSaved();
    }
    return result;
}

Ret ScoreSession::open(const std::string& path)
{
    if (!runtime().files) {
        return make_ret(Ret::Code::UnknownError, "Engraving has not been initialized");
    }
    std::unique_ptr<MasterScore> score(compat::ScoreAccess::createMasterScoreWithBaseStyle(nullptr));
    const auto suffix = io::suffix(path);
    Ret result;
    if (suffix == "gp" || suffix == "gpx" || suffix == "gtp" || suffix == "gp3" || suffix == "gp4"
        || suffix == "gp5" || suffix == "ptb" || suffix == "tef") {
        score->setFileInfoProvider(std::make_shared<LocalFileInfoProvider>(path));
        score->checkChordList();
        if (suffix == "tef") {
            mu::iex::tabledit::TablEditReader reader;
            result = reader.read(score.get(), path);
        } else {
            mu::iex::guitarpro::GuitarProReader reader(nullptr);
            result = reader.read(score.get(), path);
        }
        if (result && (!score->firstMeasure() || !score->nstaves())) {
            return make_ret(Err::FileBadFormat, io::path_t(path));
        }
        if (result) {
            score->setUpTempoMap();
            score->connectTies();
            score->undoRemoveStaleTieJumpPoints(false);
            for (Part* part : score->parts()) {
                part->updateHarmonyChannels(false);
            }
        }
    } else if (suffix == "mei") {
        score->setFileInfoProvider(std::make_shared<LocalFileInfoProvider>(path));
        mu::iex::mei::MeiImporter importer(score.get());
        if (!importer.read(path) || !score->firstMeasure()) {
            return make_ret(Err::FileBadFormat, io::path_t(path));
        }
        score->setUpTempoMap();
        score->connectTies();
        result = make_ok();
    } else if (suffix == "musicxml" || suffix == "xml" || suffix == "mxl") {
        score->setFileInfoProvider(std::make_shared<LocalFileInfoProvider>(path));
        const String file = String::fromStdString(path);
        const Err status = suffix == "mxl" ? mu::iex::musicxml::importCompressedMusicXml(score.get(), file, false)
                           : mu::iex::musicxml::importMusicXml(score.get(), file, false);
        result = make_ret(status, io::path_t(path));
    } else {
        result = compat::loadMsczOrMscx(score.get(), path);
    }
    if (!result) {
        return result;
    }
    const bool native = suffix == "mscz" || suffix == "mscx";
    if (!score->firstMeasure() || !score->nstaves() || score->parts().empty()) {
        return make_ret(Err::FileCorrupted, io::path_t(path));
    }
    if (native) {
        compat::EngravingCompat::doPreLayoutCompatIfNeeded(score.get());
        const auto checked = score->sanityCheck();
        if (!checked) {
            return make_ret(Err::FileCorrupted, io::path_t(path));
        }
    }
    replaceScore(std::move(score));
    if (native) {
        compat::EngravingCompat::doPostLayoutCompatIfNeeded(m_masterScore.get());
    }
    markSaved(suffix == "mscz" ? runtime().files->readFile(path).val : ByteArray());
    m_legacySource = (suffix == "mscx" || suffix == "mscz") && m_masterScore->mscVersion() < Constants::MSC_VERSION;
    return make_ok();
}

void ScoreSession::replaceScore(std::unique_ptr<MasterScore> score)
{
    finishSelectionDrag(false);
    finishScoreText(false);
    m_openedTitle.clear();
    m_importedTitleFallback = m_untitledTitleFallback = false;
    m_closedPartTabs.clear();
    for (Score* part : score->scoreList()) {
        part->doLayout();
    }
    score->setPlaylistDirty();
    m_score = score.get();
    m_masterScore = std::move(score);
    m_masterScore->setExpandRepeats(m_playbackRepeats);
    m_playbackEvents.reset();
    ++m_paintRevision;
}

// Keep the clipboard and playback preferences at application scope.
void ScoreSession::swapDocument(ScoreSession& other)
{
    finishSelectionDrag(false);
    finishScoreText(true);
    other.finishSelectionDrag(false);
    other.finishScoreText(true);
    using std::swap;
    swap(m_masterScore, other.m_masterScore);
    swap(m_score, other.m_score);
    swap(m_closedPartTabs, other.m_closedPartTabs);
    swap(m_openedTitle, other.m_openedTitle);
    swap(m_importedTitleFallback, other.m_importedTitleFallback);
    swap(m_untitledTitleFallback, other.m_untitledTitleFallback);
    swap(m_savedArchive, other.m_savedArchive);
    swap(m_legacySource, other.m_legacySource);
    for (auto* session : { this, &other }) {
        if (session->m_masterScore) {
            session->m_masterScore->setExpandRepeats(session->m_playbackRepeats);
        }
        session->m_playbackEvents.reset();
        ++session->m_paintRevision;
    }
}

void ScoreSession::closeScore()
{
    finishSelectionDrag(false);
    finishScoreText(false);
    m_openedTitle.clear();
    m_importedTitleFallback = m_untitledTitleFallback = false;
    m_closedPartTabs.clear();
    m_score = nullptr;
    m_masterScore.reset();
    m_savedArchive.clear();
    m_legacySource = false;
    m_playbackEvents.reset();
    ++m_paintRevision;
}

size_t ScoreSession::pageCount() const
{
    return m_score ? m_score->pages().size() : 0;
}

SizeF ScoreSession::pageSize(size_t index) const
{
    return index < pageCount() ? m_score->pages().at(index)->ldata()->bbox().size() : SizeF();
}

RectF ScoreSession::pageCanvasBounds(size_t index) const
{
    if (index >= pageCount()) {
        return {};
    }
    const auto* page = m_score->pages().at(index);
    return page->ldata()->bbox().translated(page->pos());
}

SizeF ScoreSession::paperSize() const
{
    if (!m_score) {
        return {};
    }
    const auto& style = m_score->style();
    return SizeF(style.styleD(Sid::pageWidth) * DPI, style.styleD(Sid::pageHeight) * DPI);
}

LayoutMode ScoreSession::layoutMode() const
{
    return m_score ? m_score->layoutMode() : LayoutMode::PAGE;
}

bool ScoreSession::setLayoutMode(LayoutMode mode)
{
    if (!m_score || m_score->layoutMode() == mode) {
        return false;
    }
    m_score->setLayoutMode(mode);
    m_score->doLayout();
    ++m_paintRevision;
    return true;
}

String ScoreSession::title() const
{
    if (!m_masterScore) {
        return {};
    }
    const String title = m_masterScore->metaTag(u"workTitle");
    return !title.empty() ? title : m_openedTitle.empty() ? m_masterScore->fileInfo()->displayName() : m_openedTitle;
}

const char16_t* ScoreSession::generatedTitleKey() const
{
    if (!m_masterScore) return nullptr;
    const String name = m_masterScore->metaTag(u"workTitle");
    if (name.empty() && m_importedTitleFallback) return u"Imported score";
    if (m_untitledTitleFallback && name == u"Untitled score") return u"Untitled score";
    return nullptr;
}

String ScoreSession::composer() const
{
    return m_score ? m_score->metaTag(u"composer") : String();
}

void ScoreSession::paintPage(draw::Painter& painter, size_t index, const RectF& visible, const ScorePaper& paper) const
{
    if (index >= pageCount()) {
        return;
    }
    using Renderer = rendering::IScoreRenderer;
    auto renderer = modularity::globalIoc()->resolve<Renderer>("android");
    Renderer::ScorePaintOptions options;
    options.isSetViewport = false;
    // NotationPainting::paintPageSheet. Keep tiling anchored at the page
    // origin when the viewport cache or the magnifier paints only a crop.
    const RectF sheet(PointF(), pageSize(index));
    const RectF area = visible.isValid() ? sheet.intersected(visible) : sheet;
    painter.fillRect(area, paper.color);
    if (paper.printPreview) {
        paintPrintedPage(painter, index, visible);
        return;
    }
    if (paper.wallpaper) {
        painter.drawTiledPixmap(area, *paper.wallpaper, area.topLeft());
    }
    options.printPageBackground = false;
    options.invertColors = paper.invert;
    options.fromPage = static_cast<int>(index);
    options.toPage = options.fromPage;
    if (visible.isValid()) {
        options.frameRect = visible.translated(m_score->pages().at(index)->pos());
    }
    renderer->paintScore(&painter, m_score, options);
    if (m_score->showPageborders() && m_score->layoutMode() == LayoutMode::PAGE) {
        const auto* page = m_score->pages().at(index);
        const auto margins = page->ldata()->bbox().adjusted(page->lm(), page->tm(), -page->rm(), -page->bm());
        painter.save();
        painter.setPen(draw::Pen(draw::Color(paper.invert ? "#454545" : "#D4D6DE"), 0.));
        painter.setBrush(draw::BrushStyle::NoBrush);
        painter.drawRect(margins);
        if (!page->isOdd()) {
            painter.drawLine(PointF(margins.right(), 0.), margins.bottomRight());
        }
        painter.restore();
    }
}

void ScoreSession::paintPrintedPage(draw::Painter& painter, size_t index, const RectF& visible) const
{
    if (index >= pageCount()) {
        return;
    }
    using Renderer = rendering::IScoreRenderer;
    auto renderer = modularity::globalIoc()->resolve<Renderer>("android");
    Renderer::ScorePaintOptions options;
    options.isSetViewport = false;
    options.isPrinting = true;
    options.printPageBackground = false;
    options.fromPage = static_cast<int>(index);
    options.toPage = options.fromPage;
    if (visible.isValid()) {
        options.frameRect = visible.translated(m_score->pages().at(index)->pos());
    }
    const bool pdfPrinting = MScore::pdfPrinting;
    renderer->paintScore(&painter, m_score, options);
    MScore::pdfPrinting = pdfPrinting;
}

std::vector<NoteEvent> ScoreSession::noteEvents() const
{
    std::vector<NoteEvent> notes;
    if (const auto playback = playbackEvents()) {
        for (const auto& event : playback->events) {
            if (event.type == PlaybackEvent::Type::Note) {
                notes.push_back({ event.seconds, event.channel, event.dataA, event.dataB });
            }
        }
    }
    return notes;
}

std::shared_ptr<const ScorePlayback> ScoreSession::playbackEvents() const
{
    if (!m_playbackEvents && m_score) {
        m_playbackEvents = buildPlayback(m_playbackRepeats, m_playbackTempo, m_playbackChordSymbols);
    }
    return m_playbackEvents;
}

std::shared_ptr<const ScorePlayback> ScoreSession::mixerOverview() const
{
    if (!m_score) return {};
    if (m_playbackEvents) return m_playbackEvents;
    // Mixer controls only need part IDs, names and channel defaults.
    // Never produce and sort every note/controller event just to paint it.
    return buildPlayback(m_playbackRepeats, m_playbackTempo, m_playbackChordSymbols, false);
}

std::shared_ptr<const ScorePlayback> ScoreSession::playbackEventsForAudioExport() const
{
    if (!m_score || (m_playbackRepeats && m_playbackTempo == 100 && m_playbackChordSymbols)) {
        return playbackEvents();
    }
    DEFER { m_masterScore->setExpandRepeats(m_playbackRepeats); };
    return buildPlayback(true, 100, true);
}

std::shared_ptr<const ScorePlayback> ScoreSession::buildPlayback(bool expandRepeats, int percent, bool chordSymbols, bool renderEvents) const
{
    m_masterScore->rebuildMidiMapping();
    EventsHolder musicalEvents;
    if (renderEvents) {
        CompatMidiRendererInternal::Context context;
        if (!chordSymbols) {
            context.harmonyChannelSetting = CompatMidiRendererInternal::DISABLED;
        }
        CompatMidiRender::renderScore(m_score, musicalEvents, context, expandRepeats);
    }
    const double secondsScale = 100. / percent;

    auto playback = std::make_shared<ScorePlayback>();
    const auto& midiMapping = m_masterScore->midiMapping();
    std::vector<size_t> channelMap(std::max(musicalEvents.size(), midiMapping.size()), muse::nidx);
    const auto currentPart = activePart();
    const auto* excerpt = currentPart ? m_masterScore->excerpts()[*currentPart] : nullptr;
    std::unordered_map<const Part*, size_t> tracks;
    for (size_t channel = 0; channel < channelMap.size(); ++channel) {
        const Part* part = nullptr;
        PlaybackChannel settings;
        if (channel < midiMapping.size()) {
            const auto& mapping = midiMapping[channel];
            part = mapping.part();
            if (const auto* instrument = mapping.articulation()) {
                settings = { instrument->bank(), instrument->program(), instrument->volume(),
                                                instrument->pan(), instrument->reverb(), instrument->chorus() };
            }
        }
        if (excerpt && (!part || !excerpt->containsPart(part))) {
            continue;
        }
        const auto [track, inserted] = tracks.try_emplace(part, playback->trackNames.size());
        if (inserted) {
            const String name = part ? part->partName() : String();
            playback->trackNames.push_back(name.empty() ? "Instrument" : name.toStdString());
            playback->trackIds.push_back(part ? part->id().toUint64() : 0);
        }
        settings.track = track->second;
        channelMap[channel] = playback->channels.size();
        playback->channels.push_back(settings);
    }

    if (!renderEvents) return playback;

    using Type = PlaybackEvent::Type;
    for (size_t source = 0; source < musicalEvents.size(); ++source) {
        const size_t channel = channelMap[source];
        if (channel == muse::nidx) {
            continue;
        }
        for (const auto& [tick, event] : musicalEvents[source]) {
            if (event.discard() || event.isMuted()) {
                continue;
            }
            const double seconds = m_score->utick2utime(tick) * secondsScale;
            if (!std::isfinite(seconds) || seconds < 0.) {
                continue;
            }
            switch (event.type()) {
            case ME_NOTEON:
            case ME_NOTEOFF:
                playback->events.push_back({
                    seconds, channel, Type::Note, event.pitch(), event.type() == ME_NOTEOFF ? 0 : event.velo(), event.tuning()
                });
                break;
            case ME_CONTROLLER:
                if (event.controller() == CTRL_PROGRAM) {
                    playback->events.push_back({ seconds, channel, Type::Program, event.value() });
                } else if (event.controller() < 128) {
                    playback->events.push_back({ seconds, channel, Type::Control, event.controller(), event.value() });
                }
                break;
            case ME_PITCHBEND:
                playback->events.push_back({ seconds, channel, Type::PitchBend, event.dataA() | (event.dataB() << 7) });
                break;
            default:
                break;
            }
        }
    }
    std::stable_sort(playback->events.begin(), playback->events.end(), [](const auto& lhs, const auto& rhs) {
        return lhs.seconds < rhs.seconds;
    });
    const auto& repeats = m_score->repeatList();
    // Follow the unfolded repeat order and the same tempo map as the notes.
    for (const auto* segment : repeats) {
        const int offset = segment->utick - segment->tick;
        for (auto* measure = segment->firstMeasure(); measure && measure->tick().ticks() < segment->endTick();
             measure = measure->nextMeasure()) {
            const TimeSigFrac meter(measure->timesig());
            if (meter.denominator() <= 0 || meter.beatTicks() <= 0 || meter.beatsPerMeasure() <= 0) {
                continue;
            }
            const int step = meter.beatTicks();
            const int start = measure->tick().ticks();
            const int end = std::min(measure->endTick().ticks(), segment->endTick());
            const int missing = std::max(0, meter.ticksPerMeasure() - measure->ticks().ticks());
            for (int tick = start + (step - missing % step) % step; tick < end; tick += step) {
                if (tick < segment->tick) {
                    continue;
                }
                const double time = repeats.utick2utime(tick + offset) * secondsScale;
                const double length = repeats.utick2utime(std::min(end, tick + step) + offset) * secondsScale - time;
                if (time >= 0. && std::isfinite(time) && length > 0. && std::isfinite(length)) {
                    playback->beats.push_back({ time, length, (tick - start + missing) / step, meter.beatsPerMeasure() });
                }
            }
        }
    }
    const double duration = repeats.utick2utime(repeats.ticks()) * secondsScale;
    if (std::isfinite(duration) && duration >= 0.) {
        playback->durationSeconds = duration;
    }
    if (!playback->events.empty()) {
        playback->durationSeconds = std::max(playback->durationSeconds, playback->events.back().seconds);
    }
    return playback;
}

void ScoreSession::setPlaybackRepeats(bool enabled)
{
    if (m_playbackRepeats == enabled) {
        return;
    }
    m_playbackRepeats = enabled;
    m_playbackEvents.reset();
    if (m_masterScore) {
        m_masterScore->setExpandRepeats(enabled);
    }
}

void ScoreSession::setPlaybackChordSymbols(bool enabled)
{
    if (m_playbackChordSymbols != enabled) {
        m_playbackChordSymbols = enabled;
        m_playbackEvents.reset();
    }
}

bool ScoreSession::setPlaybackTempo(int percent)
{
    if (percent < 25 || percent > 200) {
        return false;
    }
    if (percent != m_playbackTempo) {
        m_playbackTempo = percent;
        m_playbackEvents.reset();
    }
    return true;
}

bool ScoreSession::hasSelectedNote() const
{
    return m_score && !m_score->selection().uniqueNotes().empty();
}

void ScoreSession::transposeSelectedNote(bool up)
{
    transposeSelectedNote(up, false);
}

void ScoreSession::transposeSelectedNote(bool up, bool octave)
{
    if (hasSelectedNote() && !m_score->readOnly()) {
        m_score->startCmd(TranslatableString::untranslatable("Change note pitch"));
        m_score->upDown(up, octave ? UpDownMode::OCTAVE : UpDownMode::CHROMATIC);
        m_score->endCmd();
        ++m_paintRevision;
        m_playbackEvents.reset();
    }
}

void ScoreSession::undoRedo(bool undo)
{
    if (m_score && (undo ? m_score->undoStack()->canUndo() : m_score->undoStack()->canRedo())) {
        EditData edit;
        m_score->undoRedo(undo, &edit);
        const auto& parts = m_masterScore->excerpts();
        std::erase_if(m_closedPartTabs, [&parts](const Excerpt* excerpt) {
            return std::find(parts.begin(), parts.end(), excerpt) == parts.end();
        });
        if (m_score != m_masterScore.get() && !activePart()) {
            m_score = m_masterScore.get();
        }
        ++m_paintRevision;
        m_playbackEvents.reset();
    }
}

ByteArray ScoreSession::saveUnrolledScore(bool createThumbnail) const
{
    if (!m_masterScore || !m_masterScore->firstMeasure()) {
        return {};
    }
    const bool expandRepeats = m_masterScore->expandRepeats();
    std::unique_ptr<MasterScore> expanded(m_masterScore->unrollRepeats());
    m_masterScore->setExpandRepeats(expandRepeats);
    if (!expanded) {
        return {};
    }
    ByteArray bytes;
    io::Buffer output(&bytes);
    MscWriter::Params params;
    params.device = &output;
    params.mainFileName = u"score.mscx";
    MscWriter writer(params);
    if (!writer.open() || !MscSaver(nullptr).writeMscz(expanded.get(), writer, createThumbnail)) {
        return {};
    }
    writer.close();
    return writer.hasError() ? ByteArray() : bytes;
}

ByteArray ScoreSession::savedMixer() const
{
    if (m_savedArchive.empty()) {
        return {};
    }
    ByteArray bytes = m_savedArchive;
    io::Buffer input(&bytes);
    MscReader::Params params;
    params.device = &input;
    MscReader reader(params);
    return reader.open() ? reader.readAudioSettingsJsonFile("Android/") : ByteArray();
}

ByteArray ScoreSession::saveScore(bool createThumbnail, const ByteArray& mixer) const
{
    if (!m_score) {
        return {};
    }
    if (!m_legacySource && mixer.empty() && !m_savedArchive.empty() && !hasUnsavedChanges()) {
        return m_savedArchive;
    }
    ByteArray bytes;
    io::Buffer output(&bytes);
    MscWriter::Params params;
    params.device = &output;
    params.mainFileName = u"score.mscx";
    MscWriter writer(params);
    if (!writer.open() || !MscSaver(nullptr).writeMscz(m_masterScore.get(), writer, createThumbnail)) {
        return {};
    }
    if (!m_savedArchive.empty()) {
        ByteArray previousArchive = m_savedArchive;
        io::Buffer original(&previousArchive);
        MscReader::Params previous;
        previous.device = &original;
        MscReader reader(previous);
        if (reader.open()) {
            auto copySettings = [&](const io::path_t& prefix) {
                const auto audio = reader.readAudioSettingsJsonFile(prefix);
                if (!audio.empty()) {
                    writer.writeAudioSettingsJsonFile(audio, prefix);
                }
                const auto view = reader.readViewSettingsJsonFile(prefix);
                if (!view.empty()) {
                    writer.writeViewSettingsJsonFile(view, prefix);
                }
            };
            copySettings("");
            if (mixer.empty()) {
                const auto stored = reader.readAudioSettingsJsonFile("Android/");
                if (!stored.empty()) {
                    writer.writeAudioSettingsJsonFile(stored, "Android/");
                }
            }
            for (const String& part : reader.excerptFileNames()) {
                copySettings(u"Excerpts/" + part + u"/");
            }
        }
    }
    if (!mixer.empty()) {
        writer.writeAudioSettingsJsonFile(mixer, "Android/");
    }
    writer.close();
    return writer.hasError() ? ByteArray() : bytes;
}

namespace {
// MusicXML and MEI contain page and system layout data.
class ScopedPageLayout
{
public:
    explicit ScopedPageLayout(Score& score) : m_score(score), m_mode(score.layoutMode())
    {
        if (m_mode != LayoutMode::PAGE) {
            m_score.setLayoutMode(LayoutMode::PAGE);
            m_score.doLayout();
        }
    }

    ~ScopedPageLayout()
    {
        if (m_mode != LayoutMode::PAGE) {
            m_score.setLayoutMode(m_mode);
            m_score.doLayout();
        }
    }

private:
    Score& m_score;
    LayoutMode m_mode;
};

}

ByteArray ScoreSession::exportMusicXml(bool compressed, MusicXmlExportLayout layout) const
{
    ByteArray bytes;
    io::Buffer output(&bytes);
    if (!m_score || !output.open(io::IODevice::WriteOnly)) {
        return {};
    }
    const auto config = modularity::globalIoc()->resolve<mu::iex::musicxml::IMusicXmlConfiguration>("android");
    using Breaks = mu::iex::musicxml::IMusicXmlConfiguration::MusicXmlExportBreaksType;
    const bool previousLayout = config->exportLayout();
    const auto previousBreaks = config->exportBreaksType();
    DEFER { config->setExportLayout(previousLayout); config->setExportBreaksType(previousBreaks); };
    config->setExportLayout(layout == MusicXmlExportLayout::AllLayout);
    config->setExportBreaksType(layout == MusicXmlExportLayout::ManualBreaks ? Breaks::Manual
                                : layout == MusicXmlExportLayout::None ? Breaks::No : Breaks::All);
    const ScopedPageLayout pageLayout(*m_score);
    // The MusicXML writer looks up each part's MIDI port/channel even
    // when the score was just imported and never played back.
    m_masterScore->rebuildMidiMapping();
    const bool saved = compressed ? mu::iex::musicxml::saveMxl(m_score, &output) : mu::iex::musicxml::saveXml(m_score, &output);
    if (!saved) {
        return {};
    }
    output.close();
    return bytes;
}

ByteArray ScoreSession::exportMei(bool includeBreaks, bool useMuseScoreIds) const
{
    if (!m_score) {
        return {};
    }
    const auto config = modularity::globalIoc()->resolve<mu::iex::mei::IMeiConfiguration>("android");
    const auto previousLayout = config->meiExportLayout(), previousIds = config->meiUseMuseScoreIds();
    DEFER { config->setMeiExportLayout(previousLayout); config->setMeiUseMuseScoreIds(previousIds); };
    config->setMeiExportLayout(includeBreaks);
    config->setMeiUseMuseScoreIds(useMuseScoreIds);
    const ScopedPageLayout pageLayout(*m_score);
    mu::iex::mei::MeiExporter exporter(m_score);
    std::string data;
    return exporter.write(data) ? ByteArray(reinterpret_cast<const uint8_t*>(data.data()), data.size()) : ByteArray();
}

ByteArray ScoreSession::exportPart(bool createThumbnail) const
{
    if (!activePart()) {
        return {};
    }
    ByteArray bytes;
    io::Buffer output(&bytes);
    MscWriter::Params params;
    params.device = &output;
    params.mainFileName = u"score.mscx";
    MscWriter writer(params);
    if (!writer.open() || !MscSaver(nullptr).exportPart(m_score, writer, createThumbnail)) {
        return {};
    }
    writer.close();
    return writer.hasError() ? ByteArray() : bytes;
}

ByteArray ScoreSession::saveSelection() const
{
    if (!hasRangeSelection()) {
        return {};
    }
    const auto& selection = m_score->selection();
    Measure* first = nullptr;
    Measure* last = nullptr;
    if (!selection.startSegment() || !selection.measureRange(&first, &last) || !first || !last) {
        return {};
    }
    if (first->isMMRest()) {
        first = first->mmRestFirst();
    }
    if (last->isMMRest()) {
        last = last->mmRestLast();
    }
    if (!first || !last || first->tick() > last->tick() || selection.staffStart() >= selection.staffEnd()
        || selection.staffEnd() > m_score->nstaves()) {
        return {};
    }

    write::WriteContext context(m_score);
    context.setRange({ first, last->next(), selection.staffStart(), selection.staffEnd() });
    context.setFilter(m_score->selectionFilter());
    ByteArray bytes;
    io::Buffer output(&bytes);
    MscWriter::Params params;
    params.device = &output;
    params.mainFileName = u"score.mscx";
    MscWriter writer(params);
    if (!writer.open()) {
        return {};
    }
    MscSaver saver(nullptr);
    const bool saved = activePart() ? saver.exportPart(m_score, writer, false, &context)
                                    : saver.writeMscz(m_masterScore.get(), writer, false, &context);
    writer.close();
    return saved && !writer.hasError() ? bytes : ByteArray();
}

ByteArray ScoreSession::exportLyrics(bool enhanced) const
{
    if (!m_score) {
        return {};
    }
    const bool previousExpandRepeats = m_masterScore->expandRepeats();
    DEFER { m_masterScore->setExpandRepeats(previousExpandRepeats); };
    m_masterScore->setExpandRepeats(true);
    const auto lyrics = mu::iex::lrcexport::lrcLyrics(*m_score, enhanced);
    return lyrics.empty() ? ByteArray() : (mu::iex::lrcexport::lrcMetadata(*m_score) + lyrics).toUtf8();
}

ByteArray ScoreSession::exportMidi(bool expandRepeats, bool exportRpns) const
{
    ByteArray bytes;
    io::Buffer output(&bytes);
    if (!m_score || !m_score->firstMeasure() || !output.open(io::IODevice::WriteOnly)) {
        return {};
    }
    const bool previousExpandRepeats = m_masterScore->expandRepeats();
    m_masterScore->rebuildMidiMapping();
    mu::iex::midi::ExportMidi exporter(m_score);
    const bool saved = exporter.write(output, expandRepeats, exportRpns, m_score->synthesizerState());
    m_masterScore->setExpandRepeats(previousExpandRepeats);
    output.close();
    return saved ? bytes : ByteArray();
}

}
