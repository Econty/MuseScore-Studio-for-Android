// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string_view>
#include <charconv>
#include <vector>

#include <android/input.h>
#include <android/keycodes.h>

#include "editor_menus.h"

namespace muse::android {
struct KeyChord {
    int key;
    int modifiers = AMETA_CTRL_ON;
    bool operator==(const KeyChord&) const = default;
};

using KeySequence=std::vector<KeyChord>;

struct EditorShortcut {
    const char16_t* name;
    Action action;
    int argument;
    KeyChord chord;
    std::string_view code{};
    bool managed=false; // default is resolved by context-aware desktop dispatcher
    bool overridden=false;
    bool supported=true;
    int context=0;
    std::vector<KeyChord> aliases{};
    const char16_t* originalContext=nullptr;
    const char16_t* referenceSequence=nullptr;
    bool uiNavigation=false;
    std::vector<KeySequence> sequences{};
};

// Android API 36 adds contiguous F13..F24 KeyEvent codes 326..337.
// Keep the numeric contract private here so the r27d/SDK35 build can parse
// and persist these keys, and the desktop SDL adapter can emit the same codes.
inline constexpr int editorF13=326;
inline constexpr int editorF24=337;
inline constexpr bool isEditorFunctionKey(int key)
{
    return (key>=AKEYCODE_F1&&key<=AKEYCODE_F12)||(key>=editorF13&&key<=editorF24);
}
enum class EditorStandardPlatform { LinuxDesktop, WindowsDesktop, AndroidPortable };
#if defined(MUSE_LINUX_UI) && !defined(_WIN32)
inline constexpr auto editorStandardPlatform=EditorStandardPlatform::LinuxDesktop;
#elif defined(_WIN32)
inline constexpr auto editorStandardPlatform=EditorStandardPlatform::WindowsDesktop;
#else
// Android has no upstream Qt desktop platform. External keyboards may come
// from either desktop platform, so use the conflict-free union on Android.
inline constexpr auto editorStandardPlatform=EditorStandardPlatform::AndroidPortable;
#endif
inline std::vector<KeyChord> standardUndoAliases(EditorStandardPlatform platform)
{
    std::vector<KeyChord> aliases;
    if(platform!=EditorStandardPlatform::WindowsDesktop)aliases.push_back({editorF13+1,0});
    if(platform!=EditorStandardPlatform::LinuxDesktop)aliases.push_back({AKEYCODE_DEL,AMETA_ALT_ON});
    return aliases;
}
inline std::vector<KeyChord> standardRedoAliases(EditorStandardPlatform platform)
{
    std::vector<KeyChord> aliases{{AKEYCODE_Y,AMETA_CTRL_ON}};
    if(platform!=EditorStandardPlatform::LinuxDesktop)aliases.push_back({AKEYCODE_DEL,AMETA_ALT_ON|AMETA_SHIFT_ON});
    return aliases;
}

using EditorShortcuts=std::vector<EditorShortcut>;
inline const EditorShortcuts defaultEditorShortcuts {
    EditorShortcut { u"Undo", Action::Undo, 0, { AKEYCODE_Z }, {},false,false,true,0,standardUndoAliases(editorStandardPlatform) },
    EditorShortcut { u"Redo", Action::Redo, 0, { AKEYCODE_Z, AMETA_CTRL_ON | AMETA_SHIFT_ON }, {},false,false,true,0,standardRedoAliases(editorStandardPlatform) },
    EditorShortcut { u"Cut", Action::Cut, 0, { AKEYCODE_X } },
    EditorShortcut { u"Copy", Action::Copy, 0, { AKEYCODE_C } },
    EditorShortcut { u"Paste", Action::Paste, 0, { AKEYCODE_V } },
    EditorShortcut { u"Paste half duration", Action::Paste, -1, { AKEYCODE_Q, AMETA_CTRL_ON | AMETA_SHIFT_ON } },
    EditorShortcut { u"Paste double duration", Action::Paste, 1, { AKEYCODE_W, AMETA_CTRL_ON | AMETA_SHIFT_ON } },
    EditorShortcut { u"Select All", Action::SelectAll, 0, { AKEYCODE_A } },
    EditorShortcut { u"&Find / Go to", Action::ScoreFind, 0, { AKEYCODE_F },{},false,false,true,0,{},u"action" },
    EditorShortcut { u"Go to Rehearsal Mark", Action::EditPanel, int(EditPanel::Rehearsal), { 0, 0 } },
    EditorShortcut { u"Copy Lyrics", Action::CopyLyrics, 0, { 0, 0 } },
};

inline constexpr int editorModifierMask = AMETA_CTRL_ON | AMETA_SHIFT_ON | AMETA_ALT_ON | AMETA_META_ON;
// Some physical keyboards report only a left/right modifier bit. Android's
// generic modifier bit is not guaranteed on every native KeyEvent/MotionEvent.
inline constexpr int normalizedEditorModifiers(int modifiers)
{
    if (modifiers & (AMETA_CTRL_LEFT_ON | AMETA_CTRL_RIGHT_ON)) modifiers |= AMETA_CTRL_ON;
    if (modifiers & (AMETA_SHIFT_LEFT_ON | AMETA_SHIFT_RIGHT_ON)) modifiers |= AMETA_SHIFT_ON;
    if (modifiers & (AMETA_ALT_LEFT_ON | AMETA_ALT_RIGHT_ON)) modifiers |= AMETA_ALT_ON;
    if (modifiers & (AMETA_META_LEFT_ON | AMETA_META_RIGHT_ON)) modifiers |= AMETA_META_ON;
    // Canonical semantic chord for editor actions. Left/right and lock
    // flags must not make Shift-only or an unmodified click unequal.
    // Text input still receives the raw platform meta state separately.
    return modifiers & editorModifierMask;
}

inline constexpr KeyChord swapClipboardShortcut { AKEYCODE_X, AMETA_CTRL_ON | AMETA_SHIFT_ON };

inline constexpr std::array<std::string_view,11> editorShortcutCodes {
    "action://undo","action://redo","action://cut","action://copy","action://paste",
    "notation-paste-half","notation-paste-double","notation-select-all","find",
    "android-port/go-to-rehearsal-mark","android-port/copy-lyrics"
};
inline constexpr KeyChord unboundEditorChord{0,0};

inline std::string portableKeyName(int key)
{
    if(key>=AKEYCODE_A&&key<=AKEYCODE_Z)return std::string(1,char('A'+key-AKEYCODE_A));
    if(key>=AKEYCODE_0&&key<=AKEYCODE_9)return std::string(1,char('0'+key-AKEYCODE_0));
    if(key>=AKEYCODE_F1&&key<=AKEYCODE_F12)return "F"+std::to_string(key-AKEYCODE_F1+1);
    if(key>=editorF13&&key<=editorF24)return "F"+std::to_string(key-editorF13+13);
    if(key>=AKEYCODE_NUMPAD_0&&key<=AKEYCODE_NUMPAD_9)return "Num+"+std::to_string(key-AKEYCODE_NUMPAD_0);
    switch(key){
    case AKEYCODE_DPAD_LEFT:return "Left";case AKEYCODE_DPAD_RIGHT:return "Right";
    case AKEYCODE_DPAD_UP:return "Up";case AKEYCODE_DPAD_DOWN:return "Down";
    case AKEYCODE_PAGE_UP:return "PgUp";case AKEYCODE_PAGE_DOWN:return "PgDown";
    case AKEYCODE_MOVE_HOME:return "Home";case AKEYCODE_MOVE_END:return "End";
    case AKEYCODE_ESCAPE:return "Esc";case AKEYCODE_FORWARD_DEL:return "Del";case AKEYCODE_DEL:return "Backspace";
    case AKEYCODE_NUMPAD_ADD:return "Num++";case AKEYCODE_NUMPAD_SUBTRACT:return "Num+-";
    case AKEYCODE_NUMPAD_DIVIDE:return "Num+/";case AKEYCODE_NUMPAD_MULTIPLY:return "Num+*";
    case AKEYCODE_NUMPAD_COMMA:return "Num+,";case AKEYCODE_NUMPAD_DOT:return "Num+.";case AKEYCODE_NUMPAD_EQUALS:return "Num+=";
    case AKEYCODE_MENU:return "Menu";case AKEYCODE_INSERT:return "Ins";case AKEYCODE_SPACE:return "Space";
    case AKEYCODE_ENTER:return "Return";case AKEYCODE_NUMPAD_ENTER:return "Enter";
    case AKEYCODE_TAB:return "Tab";case AKEYCODE_GRAVE:return "`";
    case AKEYCODE_MINUS:return "-";case AKEYCODE_PLUS:return "+";case AKEYCODE_EQUALS:return "=";
    case AKEYCODE_COMMA:return ",";case AKEYCODE_PERIOD:return ".";case AKEYCODE_SLASH:return "/";
    case AKEYCODE_BACKSLASH:return "\\";case AKEYCODE_SEMICOLON:return ";";case AKEYCODE_APOSTROPHE:return "'";
    case AKEYCODE_LEFT_BRACKET:return "[";case AKEYCODE_RIGHT_BRACKET:return "]";
    default:return {};
    }
}
inline std::string portableKeyChord(KeyChord chord)
{
    if(chord==unboundEditorChord)return {};
    std::string title;
    if(chord.modifiers&AMETA_CTRL_ON)title+="Ctrl+";
    if(chord.modifiers&AMETA_ALT_ON)title+="Alt+";
    if(chord.modifiers&AMETA_SHIFT_ON)title+="Shift+";
    if(chord.modifiers&AMETA_META_ON)title+="Meta+";
    return title+portableKeyName(chord.key);
}
inline String keyChordLabel(KeyChord chord){return String::fromUtf8(portableKeyChord(chord));}

inline std::optional<KeyChord> parsePortableKeyChord(std::string_view str)
{
    if(str.empty())return unboundEditorChord;
    int modifiers=0;
    for(bool again=true;again;){
        again=false;
        for(const auto& [prefix,bit]:std::array<std::pair<std::string_view,int>,4>{{{"Ctrl+",AMETA_CTRL_ON},{"Alt+",AMETA_ALT_ON},{"Shift+",AMETA_SHIFT_ON},{"Meta+",AMETA_META_ON}}}){
            if(str.starts_with(prefix)){
                if(modifiers&bit)return {};
                modifiers|=bit;str.remove_prefix(prefix.size());again=true;break;
            }
        }
    }
    // Qt portable sequences encode shifted braces as the printable character;
    // Android hardware KeyEvent reports Shift and the bracket key separately.
    if(str=="{"||str=="}")return KeyChord{str=="{"?AKEYCODE_LEFT_BRACKET:AKEYCODE_RIGHT_BRACKET,modifiers|AMETA_SHIFT_ON};
    for(int key=AKEYCODE_0;key<=AKEYCODE_F12;++key)if(!str.empty()&&portableKeyName(key)==str)return KeyChord{key,modifiers};
    for(int key=AKEYCODE_F12+1;key<=AKEYCODE_NUMPAD_RIGHT_PAREN;++key)
        if(!str.empty()&&portableKeyName(key)==str)return KeyChord{key,modifiers};
    for(int key=editorF13;key<=editorF24;++key)
        if(portableKeyName(key)==str)return KeyChord{key,modifiers};
    return {};
}
// QKeySequence::PortableText uses comma+space between strokes: the
// comma key itself (and Num+,) remains an ordinary single key.
inline std::optional<KeySequence> parsePortableKeySequence(std::string_view text)
{
    KeySequence sequence;
    while(!text.empty()){
        const auto split=text.find(", ");
        const auto chord=parsePortableKeyChord(text.substr(0,split));
        if(!chord||*chord==unboundEditorChord||sequence.size()==4)return {};
        sequence.push_back(*chord);
        if(split==std::string_view::npos)break;
        text.remove_prefix(split+2);
        if(text.empty())return {};
    }
    if(sequence.empty())return {};
    return sequence;
}
inline std::string portableKeySequence(const KeySequence& sequence)
{
    std::string result;
    for(auto chord:sequence){if(!result.empty())result+=", ";result+=portableKeyChord(chord);}
    return result;
}
inline bool sequencePrefix(const KeySequence& prefix,const KeySequence& sequence)
{
    return prefix.size()<=sequence.size()&&std::equal(prefix.begin(),prefix.end(),sequence.begin());
}
inline bool validEditorChord(KeyChord chord)
{
    if(chord==unboundEditorChord)return true;
    return !(chord.modifiers&~editorModifierMask)&&!portableKeyName(chord.key).empty();
}
inline bool reservedEditorChord(KeyChord chord)
{
    if(chord==unboundEditorChord)return false;
    // Bare note-entry and navigation bindings are not assignable in this
    // score-global table; they belong to the original context resolver.
    if(!(chord.modifiers&(AMETA_CTRL_ON|AMETA_ALT_ON|AMETA_META_ON))
        &&!isEditorFunctionKey(chord.key))return true;
    // Application-global files and accessibility controls are not in this table.
    if(chord.key==AKEYCODE_F6||chord.key==AKEYCODE_TAB)return true;
    if(chord.modifiers==AMETA_CTRL_ON || chord.modifiers==(AMETA_CTRL_ON|AMETA_SHIFT_ON)){
        switch(chord.key){
        case AKEYCODE_N:case AKEYCODE_O:case AKEYCODE_S:case AKEYCODE_B:case AKEYCODE_I:return true;
        case AKEYCODE_W:return chord.modifiers==AMETA_CTRL_ON;
        default:break;
        }
    }
    return false;
}
inline std::string_view shortcutCode(const EditorShortcut& entry,size_t index)
{ return entry.code.empty()&&index<editorShortcutCodes.size()?editorShortcutCodes[index]:entry.code; }
inline bool shortcutContextsOverlap(int a,int b)
{
    // DesktopKeyboardContext values: Score=0, NotTab=1, Tab=2,
    // NoteInput=3, Normal=4, Range=5, ListSelection=6, Realtime=7.
    if(a==14||b==14)return true; // global navigation activation/tab switch
    if(a==13||b==13)return a==b; // focus-only controls vs score/text input
    if((a<8)!=(b<8))return false;
    if((a==10&&(b==11||b==12))||(b==10&&(a==11||a==12)))return false;
    return !((a==1&&b==2)||(a==2&&b==1)||(a==3&&b==4)||(a==4&&b==3)||(a==5&&b==6)||(a==6&&b==5));
}
inline bool shortcutChordConflicts(const EditorShortcut& row,KeyChord chord)
{
    return row.supported&&(row.chord==chord||std::find(row.aliases.begin(),row.aliases.end(),chord)!=row.aliases.end());
}
inline bool assignEditorShortcut(EditorShortcuts& shortcuts,size_t index,KeyChord chord)
{
    if(index>=shortcuts.size()||!shortcuts[index].supported||!validEditorChord(chord))return false;
    auto& row=shortcuts[index];
    if(!row.managed&&reservedEditorChord(chord))return false;
    if(row.managed&&!row.uiNavigation&&chord!=unboundEditorChord&&(chord.key==AKEYCODE_F6||chord.key==AKEYCODE_TAB))return false;
    if(chord!=unboundEditorChord)
        for(size_t i=0;i<shortcuts.size();++i)
            if(i!=index&&shortcutContextsOverlap(row.context,shortcuts[i].context)&&shortcutChordConflicts(shortcuts[i],chord))return false;
    if(chord!=unboundEditorChord)
        for(size_t i=0;i<shortcuts.size();++i)
            if(i!=index&&shortcuts[i].supported&&shortcutContextsOverlap(row.context,shortcuts[i].context))
                for(const auto& sequence:shortcuts[i].sequences)
                    if(!sequence.empty()&&sequence.front()==chord)return false;
    row.chord=chord;row.aliases.clear();row.sequences.clear();row.overridden=true;return true;
}
inline bool validateEditorShortcuts(const EditorShortcuts& shortcuts);
inline bool addEditorShortcutAlternative(EditorShortcuts& shortcuts,size_t index,KeyChord chord)
{
    if(index>=shortcuts.size()||chord==unboundEditorChord)return false;
    auto& row=shortcuts[index];
    if(row.chord==unboundEditorChord){
        auto candidate=shortcuts;
        if(!assignEditorShortcut(candidate,index,chord))return false;
        candidate[index].sequences=row.sequences;
        if(!validateEditorShortcuts(candidate))return false;
        shortcuts=std::move(candidate);return true;
    }
    if(row.aliases.size()>=32||shortcutChordConflicts(row,chord))return false;
    auto candidate=shortcuts;
    if(!assignEditorShortcut(candidate,index,chord))return false;
    candidate=shortcuts;
    candidate[index].aliases.push_back(chord);candidate[index].overridden=true;
    if(!validateEditorShortcuts(candidate))return false;
    shortcuts=std::move(candidate);return true;
}
inline bool validateEditorShortcuts(const EditorShortcuts& shortcuts)
{
    for(size_t i=0;i<shortcuts.size();++i){
        const auto& row=shortcuts[i];
        if(!row.supported)continue;
        if(!validEditorChord(row.chord))return false;
        for(auto alias:row.aliases)if(!validEditorChord(alias))return false;
        if(!row.overridden)continue;
        if(row.chord==unboundEditorChord&&!row.aliases.empty())return false;
        if(row.sequences.size()+row.aliases.size()+(row.chord!=unboundEditorChord)>33)return false;
        auto copy=shortcuts;if(!assignEditorShortcut(copy,i,row.chord))return false;
        std::vector<KeyChord> seen{row.chord};
        for(auto alias:row.aliases){
            if(alias==unboundEditorChord||std::find(seen.begin(),seen.end(),alias)!=seen.end()
                ||!assignEditorShortcut(copy,i,alias))return false;
            seen.push_back(alias);
        }
        for(size_t si=0;si<row.sequences.size();++si){
            const auto& sequence=row.sequences[si];
            if(sequence.size()<2||sequence.size()>4)return false;
            for(auto stroke:sequence)if(stroke==unboundEditorChord||!validEditorChord(stroke))return false;
            // Ctrl+, remains the portable app's hard-wired preference entry.
            if(sequence.front()==KeyChord{AKEYCODE_COMMA,AMETA_CTRL_ON})return false;
            for(size_t j=0;j<shortcuts.size();++j){
                const auto& other=shortcuts[j];
                if(!other.supported||!shortcutContextsOverlap(row.context,other.context))continue;
                if(shortcutChordConflicts(other,sequence.front()))return false;
                for(size_t sj=0;sj<other.sequences.size();++sj)
                    if((j!=i||sj!=si)&&(sequencePrefix(sequence,other.sequences[sj])||sequencePrefix(other.sequences[sj],sequence)))return false;
            }
        }
    }
    return true;
}
inline bool isDesktopShortcutEnabled(const EditorShortcuts& shortcuts,std::string_view code)
{
    for(size_t i=0;i<shortcuts.size();++i)if(shortcutCode(shortcuts[i],i)==code&&shortcuts[i].supported)
        return shortcuts[i].managed&&!shortcuts[i].overridden;
    return true;
}
inline String shortcutSequenceLabel(const EditorShortcut& row)
{
    if(!row.supported&&row.referenceSequence)return String(row.referenceSequence);
    auto label=keyChordLabel(row.chord);
    for(auto chord:row.aliases){label+=u"; ";label+=keyChordLabel(chord);}
    for(const auto& sequence:row.sequences){if(!label.empty())label+=u"; ";label+=String::fromUtf8(portableKeySequence(sequence));}
    return label;
}

// Stateful multi-stroke dispatch. Only eligible contextual commands enter the
// pending set. An explicit cancel, focus change, mismatch or timeout discards
// the pending strokes; the initial prefix never edits the score.
class EditorSequenceMatcher
{
public:
    struct Match {bool consumed=false;std::optional<size_t> row;};
    void reset(){m_prefix.clear();m_deadline=0.;}
    bool pending(double now) const {return !m_prefix.empty()&&now<m_deadline;}
    template<class Eligible>
    Match press(const EditorShortcuts& rows,KeyChord chord,double now,Eligible eligible)
    {
        if(now>=m_deadline)reset();
        if(chord.key==AKEYCODE_ESCAPE&&!m_prefix.empty()){reset();return {true,{}};}
        if(!validEditorChord(chord)||chord==unboundEditorChord)return {};
        const bool hadPrefix=!m_prefix.empty();
        m_prefix.push_back(chord);
        bool partial=false;
        for(size_t i=0;i<rows.size();++i){
            if(!rows[i].supported||!eligible(rows[i]))continue;
            for(const auto& sequence:rows[i].sequences){
                if(!sequencePrefix(m_prefix,sequence))continue;
                if(sequence.size()==m_prefix.size()){reset();return {true,i};}
                partial=true;
            }
        }
        if(partial){m_deadline=now+1000.;return {true,{}};}
        reset();return {hadPrefix,{}};
    }
private:
    KeySequence m_prefix;
    double m_deadline=0.;
};

inline EditorShortcuts readEditorShortcuts(const std::filesystem::path& path,const EditorShortcuts& defaults=defaultEditorShortcuts)
{
    EditorShortcuts result=defaults;
    std::ifstream input(path);
    int version = 0;
    if (!(input >> version) || (version != 1 && version != 2 && version != 3 && version != 4 && version != 5 && version != 6)) {
        return result;
    }
    EditorShortcuts parsed = result;
    if(version>=3){
        std::string code;int key=0,modifiers=0,overridden=0;
        std::vector<bool> seen(parsed.size());
        while(input>>code){
            if(!(input>>key>>modifiers))return result;
            if(version>=4&&(!(input>>overridden)||(overridden!=0&&overridden!=1)))return result;
            std::vector<KeyChord> aliases;
            if(version>=5){
                int count=0;if(!(input>>count)||count<0||count>32)return result;
                for(int j=0;j<count;++j){KeyChord alias{};if(!(input>>alias.key>>alias.modifiers))return result;aliases.push_back(alias);}
            }
            std::vector<KeySequence> sequences;
            if(version>=6){
                int count=0;if(!(input>>count)||count<0||count>33)return result;
                for(int j=0;j<count;++j){
                    int length=0;if(!(input>>length)||length<2||length>4)return result;
                    KeySequence sequence;
                    for(int k=0;k<length;++k){KeyChord chord{};if(!(input>>chord.key>>chord.modifiers))return result;sequence.push_back(chord);}
                    sequences.push_back(std::move(sequence));
                }
            }
            for(size_t i=0;i<parsed.size();++i){
                if(shortcutCode(parsed[i],i)!=code)continue;
                if(seen[i])return result;
                seen[i]=true;
                if(parsed[i].supported&&(!parsed[i].managed||overridden)){
                    parsed[i].chord={key,modifiers};parsed[i].overridden=version==3||overridden||parsed[i].chord!=defaults[i].chord;
                    if(parsed[i].overridden){parsed[i].aliases=std::move(aliases);parsed[i].sequences=std::move(sequences);}
                }
                break;
            }
        }
    }else for(size_t i=0;i<std::min(parsed.size(),editorShortcutCodes.size());++i)
        if(!(input>>parsed[i].chord.key>>parsed[i].chord.modifiers))return result;
    if(version<3){
        if(parsed[9].chord==KeyChord{AKEYCODE_F,AMETA_CTRL_ON|AMETA_SHIFT_ON})parsed[9].chord=unboundEditorChord;
        if(parsed[10].chord==KeyChord{AKEYCODE_C,AMETA_CTRL_ON|AMETA_SHIFT_ON})parsed[10].chord=unboundEditorChord;
    }
    if(version<3)for(size_t i=0;i<std::min(parsed.size(),editorShortcutCodes.size());++i){
        parsed[i].overridden=parsed[i].chord!=defaults[i].chord;
        if(parsed[i].overridden)parsed[i].aliases.clear();
    }
    if(!validateEditorShortcuts(parsed))return result;
    // Version 1 stored the entire table, including defaults, after any shortcut edit.
    // Migrate only unchanged paste bindings and never displace another command.
    if (version == 1) {
        for (size_t i = 0; i < parsed.size(); ++i) {
            const auto& binding = parsed[i];
            if (binding.action == Action::Paste && binding.argument != 0) {
                const int oldKey = binding.argument < 0 ? AKEYCODE_V : AKEYCODE_D;
                if (binding.chord == KeyChord { oldKey, AMETA_CTRL_ON | AMETA_SHIFT_ON }) {
                    assignEditorShortcut(parsed, i, defaultEditorShortcuts[i].chord);
                }
            }
        }
    }
    return parsed;
}

inline bool saveEditorShortcuts(const std::filesystem::path& path, const EditorShortcuts& shortcuts)
{
    if(!validateEditorShortcuts(shortcuts))return false;
    auto temporary = path;
    temporary += ".tmp";
    std::ofstream output(temporary, std::ios::trunc);
    output << 6 << '\n';
    for(size_t i=0;i<shortcuts.size();++i)
        if(shortcuts[i].supported&&(!shortcuts[i].managed||shortcuts[i].overridden)){
            output<<shortcutCode(shortcuts[i],i)<<' '<<shortcuts[i].chord.key<<' '<<shortcuts[i].chord.modifiers<<' '<<shortcuts[i].overridden<<' '<<shortcuts[i].aliases.size();
            for(auto alias:shortcuts[i].aliases)output<<' '<<alias.key<<' '<<alias.modifiers;
            output<<' '<<shortcuts[i].sequences.size();
            for(const auto& sequence:shortcuts[i].sequences){output<<' '<<sequence.size();for(auto stroke:sequence)output<<' '<<stroke.key<<' '<<stroke.modifiers;}
            output<<'\n';
        }
    output.close();
    std::error_code error;
    if (output) {
        std::filesystem::rename(temporary, path, error);
        if (!error) {
            return true;
        }
    }
    std::filesystem::remove(temporary, error);
    return false;
}
}
