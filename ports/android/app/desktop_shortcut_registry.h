// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "desktop_score_shortcuts.h"
namespace muse::android {
struct DesktopShortcutInventory {const char* code;const char16_t* context;const char16_t* title;const char16_t* sequence;};
inline constexpr DesktopShortcutInventory desktopShortcutInventory[]{
#include "desktop_shortcut_inventory.inc"
};
enum class DesktopUiNavigation { NextSection, PrevSection, NextPanel, PrevPanel, NextTab, PrevTab, Right, Left, Up, Down, First, Last, NextRow, PrevRow, Trigger, Cancel, FullScreen, Quit };
struct DesktopUiBinding {const char* code;DesktopUiNavigation action;KeyChord chord;KeyChord alias;bool focusOnly;};
inline constexpr DesktopUiBinding desktopUiBindings[]{
    {"nav-next-section",DesktopUiNavigation::NextSection,{AKEYCODE_F6,0},{AKEYCODE_GRAVE,0},false},
    {"nav-prev-section",DesktopUiNavigation::PrevSection,{AKEYCODE_F6,AMETA_SHIFT_ON},{AKEYCODE_GRAVE,AMETA_SHIFT_ON},false},
    {"nav-next-panel",DesktopUiNavigation::NextPanel,{AKEYCODE_TAB,0},unboundEditorChord,false},
    {"nav-prev-panel",DesktopUiNavigation::PrevPanel,{AKEYCODE_TAB,AMETA_SHIFT_ON},unboundEditorChord,false},
    {"nav-next-tab",DesktopUiNavigation::NextTab,{AKEYCODE_TAB,AMETA_CTRL_ON},unboundEditorChord,false},
    {"nav-prev-tab",DesktopUiNavigation::PrevTab,{AKEYCODE_TAB,AMETA_CTRL_ON|AMETA_SHIFT_ON},unboundEditorChord,false},
    {"nav-right",DesktopUiNavigation::Right,{AKEYCODE_DPAD_RIGHT,0},unboundEditorChord,true},
    {"nav-left",DesktopUiNavigation::Left,{AKEYCODE_DPAD_LEFT,0},unboundEditorChord,true},
    {"nav-up",DesktopUiNavigation::Up,{AKEYCODE_DPAD_UP,0},unboundEditorChord,true},
    {"nav-down",DesktopUiNavigation::Down,{AKEYCODE_DPAD_DOWN,0},unboundEditorChord,true},
    {"nav-first-control",DesktopUiNavigation::First,{AKEYCODE_MOVE_HOME,0},unboundEditorChord,true},
    {"nav-last-control",DesktopUiNavigation::Last,{AKEYCODE_MOVE_END,0},unboundEditorChord,true},
    {"nav-nextrow-control",DesktopUiNavigation::NextRow,{AKEYCODE_PAGE_DOWN,0},unboundEditorChord,true},
    {"nav-prevrow-control",DesktopUiNavigation::PrevRow,{AKEYCODE_PAGE_UP,0},unboundEditorChord,true},
    {"nav-trigger-control",DesktopUiNavigation::Trigger,{AKEYCODE_ENTER,0},{AKEYCODE_NUMPAD_ENTER,0},true},
    {"action://cancel",DesktopUiNavigation::Cancel,{AKEYCODE_ESCAPE,0},unboundEditorChord,false},
    {"quit",DesktopUiNavigation::Quit,{AKEYCODE_Q,AMETA_CTRL_ON},unboundEditorChord,false},
#ifdef MUSE_LINUX_UI
    {"fullscreen",DesktopUiNavigation::FullScreen,{AKEYCODE_F11,0},unboundEditorChord,false},
#endif
};
inline std::optional<DesktopUiNavigation> resolveDesktopUiNavigation(const EditorShortcuts& rows,KeyChord chord,bool focusActive)
{
    if(chord==unboundEditorChord)return {};
    for(const auto& row:rows)if(row.uiNavigation&&row.supported&&(focusActive||row.context==14)&&shortcutChordConflicts(row,chord))
        return static_cast<DesktopUiNavigation>(row.argument);
    return {};
}
// The real ProjectUiActions uses CTX_ANY for these six file actions.
// ProjectActionsController permits New/Open before a project is loaded.
inline bool desktopProjectActionCode(std::string_view code)
{
    return code=="file-new"||code=="file-open"||code=="file-save"
        ||code=="file-save-as"||code=="file-close"||code=="print";
}
inline EditorShortcuts expandedDefaultEditorShortcuts()
{
    auto result=defaultEditorShortcuts;
    for(const auto& inventory:desktopShortcutInventory){
        const auto duplicate=std::find(editorShortcutCodes.begin(),editorShortcutCodes.end(),inventory.code);
        if(duplicate!=editorShortcutCodes.end())continue;
        const auto ui=std::find_if(std::begin(desktopUiBindings),std::end(desktopUiBindings),[&](const auto& b){return std::string_view(b.code)==inventory.code;});
        if(ui!=std::end(desktopUiBindings)){
            const Action menuAction=ui->action==DesktopUiNavigation::Quit?Action::Quit
                :ui->action==DesktopUiNavigation::FullScreen?Action::FullScreen:Action::BlockInput;
            EditorShortcut row{inventory.title,menuAction,int(ui->action),ui->chord,inventory.code,true,false,true,ui->focusOnly?13:14,{},inventory.context,inventory.sequence,true};
            if(ui->alias!=unboundEditorChord)row.aliases.push_back(ui->alias);
            if(ui->action==DesktopUiNavigation::Trigger)row.aliases.push_back({AKEYCODE_SPACE,0});
            result.push_back(std::move(row));continue;
        }
        const auto first=std::find_if(std::begin(desktopScoreBindings),std::end(desktopScoreBindings),[&](const auto& b){return std::string_view(b.code)==inventory.code;});
        if(first==std::end(desktopScoreBindings)){
            result.push_back({inventory.title,Action::BlockInput,0,unboundEditorChord,inventory.code,true,false,false,0,{},inventory.context,inventory.sequence});
            continue;
        }
        EditorShortcut row{inventory.title,first->action,first->argument,first->chord,inventory.code,true,false,true,int(first->context),{},inventory.context,inventory.sequence};
        for(const auto& binding:desktopScoreBindings){
            if(std::string_view(binding.code)!=inventory.code)continue;
            if(row.context!=int(binding.context))row.context=0; // conservative conflict overlap across contexts
            if(binding.chord!=unboundEditorChord&&binding.chord!=row.chord
                &&std::find(row.aliases.begin(),row.aliases.end(),binding.chord)==row.aliases.end())
                row.aliases.push_back(binding.chord);
        }
        if(desktopProjectActionCode(row.code))row.context=14; // conflicts with all active contexts
        result.push_back(std::move(row));
    }
    return result;
}
// The portable Home F1 entry is also editable, rather than a hard-wired
// fallback. Notation-only commands do not enter this project route.
inline bool desktopProjectShortcutAllowed(const EditorShortcut& row,bool projectOpened,bool home)
{
    if(!row.supported)return false;
    if(row.code=="file-new"||row.code=="file-open")return true;
    if(row.code=="help")return home;
    return projectOpened&&desktopProjectActionCode(row.code);
}
inline const EditorShortcut* resolveDesktopProjectShortcut(const EditorShortcuts& rows,KeyChord chord,bool projectOpened,bool home)
{
    if(chord==unboundEditorChord)return nullptr;
    for(const auto& row:rows)
        if(desktopProjectShortcutAllowed(row,projectOpened,home)&&shortcutChordConflicts(row,chord))return &row;
    return nullptr;
}
inline bool desktopInlineClipboardAction(Action action)
{
    return action==Action::Copy||action==Action::Cut||action==Action::Paste
        ||action==Action::Undo||action==Action::Redo;
}
inline const EditorShortcut* resolveDesktopInlineClipboardShortcut(const EditorShortcuts& rows,KeyChord chord)
{
    if(chord==unboundEditorChord)return nullptr;
    for(const auto& row:rows)if(!row.managed&&desktopInlineClipboardAction(row.action)&&row.argument==0&&shortcutChordConflicts(row,chord))return &row;
    return nullptr;
}
inline bool customDesktopShortcutAutoRepeat(const EditorShortcut& row,const DesktopScoreKeyState& state)
{
    if(!row.managed)return true;
    for(const auto& binding:desktopScoreBindings)
        if(std::string_view(binding.code)==row.code&&desktopScoreBindingAllowed(binding,state))return binding.autoRepeat;
    return false;
}
inline bool customDesktopShortcutAllowed(const EditorShortcut& row,const DesktopScoreKeyState& state)
{
    if(!row.supported||row.uiNavigation)return false;
    if(!row.managed)return true;
    if(!row.overridden||(row.chord==unboundEditorChord&&row.sequences.empty()))return false;
    for(const auto& binding:desktopScoreBindings)
        if(std::string_view(binding.code)==row.code&&desktopScoreBindingAllowed(binding,state))return true;
    return false;
}
}
