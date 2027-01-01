// SPDX-License-Identifier: GPL-3.0-only
#include "../app/editor_shortcut_xml.h"
#include "../app/desktop_shortcut_registry.h"
#include <cassert>
#include <iostream>
#include <cstdlib>
using namespace muse::android;
int main(int argc,char** argv){
    const auto full=expandedDefaultEditorShortcuts();
    assert(full.size()==276);size_t supported=0;
    for(const auto& row:full)supported+=row.supported;
    assert(supported>=220&&supported<full.size());
    for(const auto& row:full)if(row.managed&&row.supported&&!row.uiNavigation){
        assert(std::any_of(std::begin(desktopScoreBindings),std::end(desktopScoreBindings),[&](const auto& b){return row.code==b.code;}));
    }
    // Source-verified CTX_ANY project actions share Home and score settings.
    const auto projectNew=std::find_if(full.begin(),full.end(),[](const auto& row){return row.code=="file-new";});
    assert(projectNew!=full.end()&&projectNew->context==14);
    assert(resolveDesktopProjectShortcut(full,{AKEYCODE_N,AMETA_CTRL_ON},false,true)==&*projectNew);
    assert(!resolveDesktopProjectShortcut(full,{AKEYCODE_S,AMETA_CTRL_ON},false,true));
    assert(resolveDesktopProjectShortcut(full,{AKEYCODE_S,AMETA_CTRL_ON},true,false));
    auto projectDraft=full;
    const size_t projectIndex=size_t(projectNew-full.begin());
    assert(!assignEditorShortcut(projectDraft,projectIndex,{AKEYCODE_B,AMETA_CTRL_ON}));
    assert(assignEditorShortcut(projectDraft,projectIndex,{editorF24,0}));
    assert(!resolveDesktopProjectShortcut(projectDraft,{AKEYCODE_N,AMETA_CTRL_ON},false,true));
    assert(resolveDesktopProjectShortcut(projectDraft,{editorF24,0},false,true));
    assert(assignEditorShortcut(projectDraft,projectIndex,unboundEditorChord));
    assert(!resolveDesktopProjectShortcut(projectDraft,{editorF24,0},false,true));
    assert(validateEditorShortcuts(full));
    assert(standardUndoAliases(EditorStandardPlatform::LinuxDesktop)==std::vector<KeyChord>({{327,0}}));
    assert(standardUndoAliases(EditorStandardPlatform::WindowsDesktop)==std::vector<KeyChord>({{AKEYCODE_DEL,AMETA_ALT_ON}}));
    assert(standardUndoAliases(EditorStandardPlatform::AndroidPortable)==std::vector<KeyChord>({{327,0},{AKEYCODE_DEL,AMETA_ALT_ON}}));
    assert(standardRedoAliases(EditorStandardPlatform::WindowsDesktop)==std::vector<KeyChord>({{AKEYCODE_Y,AMETA_CTRL_ON},{AKEYCODE_DEL,AMETA_ALT_ON|AMETA_SHIFT_ON}}));
    assert(standardRedoAliases(EditorStandardPlatform::AndroidPortable)==standardRedoAliases(EditorStandardPlatform::WindowsDesktop));
    assert(defaultEditorShortcuts[0].aliases==standardUndoAliases(editorStandardPlatform));
    assert(defaultEditorShortcuts[1].aliases==standardRedoAliases(editorStandardPlatform));
    for(int key=editorF13;key<=editorF24;++key){
        const auto name="F"+std::to_string(key-editorF13+13);
        assert(portableKeyName(key)==name&&isEditorFunctionKey(key));
        assert(parsePortableKeyChord(name)==KeyChord({key,0}));
        assert(parsePortableKeyChord("Ctrl+Shift+"+name)==KeyChord({key,AMETA_CTRL_ON|AMETA_SHIFT_ON}));
        assert(!reservedEditorChord({key,0}));
    }
    assert(!parsePortableKeyChord("F25"));
    assert(parsePortableKeyChord("Alt+Backspace")==KeyChord({AKEYCODE_DEL,AMETA_ALT_ON}));
    assert(parsePortableKeyChord("Alt+Shift+Backspace")==KeyChord({AKEYCODE_DEL,AMETA_ALT_ON|AMETA_SHIFT_ON}));
    // Every original UI-resolver action is exercised in both score and focus
    // context; each can be remapped and cleared independently.
    size_t navChecks=0;
    for(const auto& binding:desktopUiBindings){
        auto draft=full;
        auto row=std::find_if(draft.begin(),draft.end(),[&](const auto& entry){return entry.code==binding.code;});
        assert(row!=draft.end()&&row->uiNavigation);
        std::vector<KeyChord> chords{row->chord};chords.insert(chords.end(),row->aliases.begin(),row->aliases.end());
        for(auto chord:chords){
            assert(resolveDesktopUiNavigation(draft,chord,true)==binding.action);
            auto inactive=resolveDesktopUiNavigation(draft,chord,false);
            if(binding.focusOnly)assert(!inactive);else assert(inactive==binding.action);
            navChecks+=2;
        }
        const size_t i=size_t(row-draft.begin());
        const KeyChord replacement{editorF24,AMETA_CTRL_ON|AMETA_ALT_ON};
        assert(assignEditorShortcut(draft,i,replacement));
        for(auto chord:chords)assert(resolveDesktopUiNavigation(draft,chord,true)!=binding.action);
        assert(resolveDesktopUiNavigation(draft,replacement,true)==binding.action);
        assert(bool(resolveDesktopUiNavigation(draft,replacement,false))==!binding.focusOnly);
        assert(assignEditorShortcut(draft,i,unboundEditorChord));
        assert(!resolveDesktopUiNavigation(draft,replacement,true));
    }
    std::cout<<"Exhaustive UI shortcut context/alias/remap/clear PASS "<<std::size(desktopUiBindings)<<" IDs, "<<navChecks<<" default context checks\n";

    using Nav=DesktopUiNavigation;
    assert(resolveDesktopUiNavigation(full,{AKEYCODE_F6,0},false)==Nav::NextSection);
    assert(resolveDesktopUiNavigation(full,{AKEYCODE_F6,AMETA_SHIFT_ON},false)==Nav::PrevSection);
    assert(resolveDesktopUiNavigation(full,{AKEYCODE_TAB,AMETA_SHIFT_ON},false)==Nav::PrevPanel);
    assert(!resolveDesktopUiNavigation(full,{AKEYCODE_DPAD_RIGHT,0},false));
    assert(resolveDesktopUiNavigation(full,{AKEYCODE_DPAD_RIGHT,0},true)==Nav::Right);
    assert(resolveDesktopUiNavigation(full,{AKEYCODE_MOVE_END,0},true)==Nav::Last);
    assert(resolveDesktopUiNavigation(full,{AKEYCODE_SPACE,0},true)==Nav::Trigger);
    assert(resolveDesktopUiNavigation(full,{AKEYCODE_ESCAPE,0},false)==Nav::Cancel);
    assert(resolveDesktopUiNavigation(full,{AKEYCODE_Q,AMETA_CTRL_ON},false)==Nav::Quit);
#ifdef MUSE_LINUX_UI
    assert(resolveDesktopUiNavigation(full,{AKEYCODE_F11,0},false)==Nav::FullScreen);
#endif
    auto navDraft=full;
    const auto navRow=std::find_if(navDraft.begin(),navDraft.end(),[](const auto& row){return row.code=="nav-next-section";});
    assert(navRow!=navDraft.end()&&navRow->uiNavigation);
    assert(assignEditorShortcut(navDraft,size_t(navRow-navDraft.begin()),{AKEYCODE_F4,0}));
    assert(!resolveDesktopUiNavigation(navDraft,{AKEYCODE_F6,0},false));
    assert(resolveDesktopUiNavigation(navDraft,{AKEYCODE_F4,0},false)==Nav::NextSection);
    auto shortcuts=defaultEditorShortcuts;
    assert(validateEditorShortcuts(shortcuts));
    assert(!assignEditorShortcut(shortcuts,0,shortcuts[1].chord));
    assert(!assignEditorShortcut(shortcuts,0,{AKEYCODE_S,AMETA_CTRL_ON}));
    assert(assignEditorShortcut(shortcuts,0,{AKEYCODE_F7,AMETA_CTRL_ON|AMETA_ALT_ON}));
    assert(assignEditorShortcut(shortcuts,1,unboundEditorChord));
    assert(assignEditorShortcut(shortcuts,2,unboundEditorChord));
    for(const auto& binding:shortcuts)assert(parsePortableKeyChord(portableKeyChord(binding.chord))==binding.chord);
    assert(parsePortableKeyChord("Ctrl++")==KeyChord({AKEYCODE_PLUS,AMETA_CTRL_ON}));
    assert(!parsePortableKeyChord("Ctrl+Ctrl+A"));
    assert(!parsePortableKeyChord("Ctrl+NotAKey"));
    assert(parsePortableKeyChord("{")==KeyChord({AKEYCODE_LEFT_BRACKET,AMETA_SHIFT_ON}));
    assert(parsePortableKeyChord("}")==KeyChord({AKEYCODE_RIGHT_BRACKET,AMETA_SHIFT_ON}));
    auto asBytes=[](std::string_view s){return muse::ByteArray(reinterpret_cast<const uint8_t*>(s.data()),s.size());};
    auto imported=importEditorShortcutsXml(asBytes(exportEditorShortcutsXml(shortcuts)),defaultEditorShortcuts);
    assert(imported);for(size_t i=0;i<shortcuts.size();++i)assert((*imported)[i].chord==shortcuts[i].chord);
    assert(!importEditorShortcutsXml(asBytes("<Shortcuts><SC><key>action://undo</key><seq>Ctrl+C</seq></SC></Shortcuts>"),defaultEditorShortcuts));
    assert(!importEditorShortcutsXml(asBytes("<NotShortcuts/>"),defaultEditorShortcuts));
    const auto multi=importEditorShortcutsXml(asBytes("<Shortcuts><SC><key>action://undo</key><seq>Ctrl+J</seq><seq>Ctrl+K</seq></SC></Shortcuts>"),defaultEditorShortcuts);
    assert(multi&&(*multi)[0].aliases==std::vector<KeyChord>({{AKEYCODE_K,AMETA_CTRL_ON}}));
    assert(shortcutChordConflicts((*multi)[0],{AKEYCODE_K,AMETA_CTRL_ON}));
    auto added=*multi;
    assert(addEditorShortcutAlternative(added,0,{AKEYCODE_M,AMETA_CTRL_ON}));
    assert(!addEditorShortcutAlternative(added,0,{AKEYCODE_C,AMETA_CTRL_ON}));
    assert(!addEditorShortcutAlternative(added,0,{AKEYCODE_M,AMETA_CTRL_ON}));
    assert(added[0].aliases.size()==2);
    assert(!importEditorShortcutsXml(asBytes("<Shortcuts><SC><key>action://undo</key><seq>Ctrl+J</seq><seq>Ctrl+C</seq></SC></Shortcuts>"),defaultEditorShortcuts));
    auto multiStroke=importEditorShortcutsXml(asBytes("<Shortcuts><SC><key>action://undo</key><seq>Ctrl+J, Ctrl+K</seq></SC></Shortcuts>"),defaultEditorShortcuts);
    assert(multiStroke&&(*multiStroke)[0].sequences.size()==1&&(*multiStroke)[0].chord==unboundEditorChord);
    assert(shortcutSequenceLabel((*multiStroke)[0])==u"Ctrl+J, Ctrl+K");
    EditorSequenceMatcher matcher;
    const auto eligible=[](const EditorShortcut&){return true;};
    const auto prefix=KeyChord{AKEYCODE_J,AMETA_CTRL_ON},suffix=KeyChord{AKEYCODE_K,AMETA_CTRL_ON};
    assert(matcher.press(*multiStroke,prefix,1.,eligible).consumed);
    assert(matcher.press(*multiStroke,suffix,100.,eligible).row==0);
    assert(matcher.press(*multiStroke,prefix,200.,eligible).consumed);
    assert(!matcher.press(*multiStroke,suffix,1201.,eligible).row);
    assert(matcher.press(*multiStroke,prefix,1300.,eligible).consumed);
    assert(matcher.press(*multiStroke,{AKEYCODE_ESCAPE,0},1310.,eligible).consumed);
    assert(!matcher.press(*multiStroke,suffix,1320.,eligible).row);
    auto standard=importEditorShortcutsXml(asBytes("<Shortcuts><SC><key>action://undo</key><std>11</std></SC><SC><key>unimplemented</key><seq>A</seq></SC></Shortcuts>"),shortcuts);
    assert(standard&&(*standard)[0].chord==defaultEditorShortcuts[0].chord);
    std::string dir="/tmp/muse-shortcuts-test-XXXXXX";assert(mkdtemp(dir.data()));
    auto path=std::filesystem::path(dir)/"shortcuts.cfg";
    assert(saveEditorShortcuts(path,*multi));
    auto multiRestored=readEditorShortcuts(path);
    assert(multiRestored[0].chord==(*multi)[0].chord&&multiRestored[0].aliases==(*multi)[0].aliases);
    auto multiRound=importEditorShortcutsXml(asBytes(exportEditorShortcutsXml(*multi)),defaultEditorShortcuts);
    assert(multiRound&&(*multiRound)[0].aliases==(*multi)[0].aliases);
    assert(assignEditorShortcut(multiRestored,0,unboundEditorChord)&&multiRestored[0].aliases.empty());
    auto extended=defaultEditorShortcuts;
    assert(assignEditorShortcut(extended,0,{editorF24,0}));
    assert(saveEditorShortcuts(path,extended));
    assert(readEditorShortcuts(path)[0].chord==KeyChord({editorF24,0}));
    auto extendedXml=importEditorShortcutsXml(asBytes(exportEditorShortcutsXml(extended)),defaultEditorShortcuts);
    assert(extendedXml&&(*extendedXml)[0].chord==KeyChord({editorF24,0}));
    assert(saveEditorShortcuts(path,shortcuts));
    auto restored=readEditorShortcuts(path);
    for(size_t i=0;i<shortcuts.size();++i)assert(restored[i].chord==shortcuts[i].chord);
    // The old numeric formats still load in the original order; old default
    // Ctrl+Shift+C/F are migrated to allow original insert-c/insert-f.
    std::ofstream old(path,std::ios::trunc);old<<2<<'\n';
    for(size_t i=0;i<defaultEditorShortcuts.size();++i){
        auto chord=defaultEditorShortcuts[i].chord;
        if(i==0)chord={AKEYCODE_Q,AMETA_CTRL_ON};
        if(i==9)chord={AKEYCODE_F,AMETA_CTRL_ON|AMETA_SHIFT_ON};
        if(i==10)chord={AKEYCODE_C,AMETA_CTRL_ON|AMETA_SHIFT_ON};
        old<<chord.key<<' '<<chord.modifiers<<'\n';
    }
    old.close();restored=readEditorShortcuts(path);
    assert(restored[0].chord==KeyChord({AKEYCODE_Q,AMETA_CTRL_ON}));
    assert(restored[9].chord==unboundEditorChord&&restored[10].chord==unboundEditorChord);
    auto orig=full;
    const auto withPlatformAliases=std::find_if(orig.begin(),orig.end(),[](const auto& row){
        return row.managed&&row.supported&&row.referenceSequence&&*row.referenceSequence&&!row.aliases.empty()
          &&muse::String(row.referenceSequence).toStdString()==portableKeyChord(row.chord);});
    if(withPlatformAliases!=orig.end()){
        const size_t i=size_t(withPlatformAliases-orig.begin());
        assert(assignEditorShortcut(orig,i,orig[i].chord));
        const auto import=importEditorShortcutsXml(asBytes(exportEditorShortcutsXml(orig)),full,full);
        assert(import&&(*import)[i].overridden&&(*import)[i].aliases.empty());
    }
    auto expanded=full;
    const auto target=std::find_if(expanded.begin(),expanded.end(),[](const auto& e){return e.managed&&e.supported&&e.code=="toggle-mixer";});
    assert(target!=expanded.end());const size_t index=size_t(target-expanded.begin());
    assert(isDesktopShortcutEnabled(expanded,target->code));
    assert(assignEditorShortcut(expanded,index,unboundEditorChord));
    assert(!isDesktopShortcutEnabled(expanded,target->code));
    assert(saveEditorShortcuts(path,expanded));
    auto round=readEditorShortcuts(path,full);
    assert(round[index].overridden&&round[index].chord==unboundEditorChord);
    auto importedFull=importEditorShortcutsXml(asBytes(exportEditorShortcutsXml(expanded)),full,full);
    assert(importedFull&&(*importedFull)[index].chord==unboundEditorChord&&(*importedFull)[index].overridden);
    if(argc>1){
        std::ifstream upstream(argv[1],std::ios::binary);
        std::string text((std::istreambuf_iterator<char>(upstream)),{});
        auto importedUpstream=importEditorShortcutsXml(asBytes(text),full,full);
        std::cerr<<"Official upstream XML import: "<<bool(importedUpstream)<<"\n";
        assert(importedUpstream);
    }
    std::filesystem::remove(path);std::filesystem::remove(dir);
    std::cout<<"Shortcut persistence v1–v6 migration, multi-alias and multistroke XML, clear/conflict and portable key roundtrip PASS\n";
}
