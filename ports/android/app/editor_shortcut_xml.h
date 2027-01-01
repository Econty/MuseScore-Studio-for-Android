// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "editor_shortcuts.h"
#include "global/serialization/xmlstreamreader.h"
namespace muse::android {
inline std::string exportEditorShortcutsXml(const EditorShortcuts& shortcuts)
{
    std::string raw="<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<Shortcuts androidPortSchema=\"6\">\n";
    for(size_t i=0;i<shortcuts.size();++i){
        if(!shortcuts[i].supported)continue;
        raw+="  <SC><key>"+std::string(shortcutCode(shortcuts[i],i))+"</key>";
        const auto sequence=portableKeyChord(shortcuts[i].chord);
        if(!sequence.empty())raw+="<seq>"+sequence+"</seq>";
        for(auto alias:shortcuts[i].aliases)raw+="<seq>"+portableKeyChord(alias)+"</seq>";
        for(const auto& strokes:shortcuts[i].sequences)raw+="<seq>"+portableKeySequence(strokes)+"</seq>";
        raw+="</SC>\n";
    }
    return raw+"</Shortcuts>\n";
}
inline std::optional<EditorShortcuts> importEditorShortcutsXml(const ByteArray& contents,const EditorShortcuts& initial,const EditorShortcuts& defaults=defaultEditorShortcuts)
{
    if(contents.empty()||contents.size()>1024*1024)return {};
    auto draft=initial;
    XmlStreamReader xml(contents);
    bool valid=xml.readNextStartElement()&&xml.name()=="Shortcuts";
    const bool portExport=valid&&(xml.attribute("androidPortSchema")==u"5"||xml.attribute("androidPortSchema")==u"6");
    size_t imported=0;
    std::vector<bool> seen(draft.size());
    while(valid&&xml.readNextStartElement()){
        if(xml.name()!="SC"){xml.skipCurrentElement();continue;}
        std::string code;std::vector<std::string> sequences;bool standard=false;
        while(xml.readNextStartElement()){
            if(xml.name()=="key")code=xml.readText().toStdString();
            else if(xml.name()=="seq")sequences.push_back(xml.readText().toStdString());
            else if(xml.name()=="std"){standard=true;xml.skipCurrentElement();}
            else xml.skipCurrentElement();
        }
        size_t i=0;for(;i<draft.size();++i)if(shortcutCode(draft[i],i)==code)break;
        if(i==draft.size()||!draft[i].supported)continue;
        if(seen[i]||i>=defaults.size()){valid=false;break;}
        seen[i]=true;
        if(sequences.empty()&&standard){draft[i]=defaults[i];++imported;continue;}
        // The official desktop XML's exact built-in sequences identify its
        // default action, not a user override. Preserve equivalent platform
        // aliases (for example Android keypad variants) and contexts.
        if(!portExport&&defaults[i].referenceSequence&&!sequences.empty()){
            std::string supplied;
            for(const auto& sequence:sequences){if(!supplied.empty())supplied+="; ";supplied+=sequence;}
            if(supplied==String(defaults[i].referenceSequence).toStdString()){
                draft[i]=defaults[i];++imported;continue;
            }
        }
        if(sequences.size()>33){valid=false;break;}
        std::vector<KeyChord> chords;
        std::vector<KeySequence> ordered;
        for(const auto& sequence:sequences){
            auto parsed=parsePortableKeySequence(sequence);
            if(!parsed){valid=false;break;}
            if(parsed->size()==1)chords.push_back(parsed->front());
            else ordered.push_back(std::move(*parsed));
        }
        if(!valid)break;
        const auto primary=chords.empty()?unboundEditorChord:chords.front();
        std::vector<KeyChord> aliases;
        if(chords.size()>1)aliases.assign(chords.begin()+1,chords.end());
        if(primary==defaults[i].chord&&aliases==defaults[i].aliases&&ordered==defaults[i].sequences)draft[i]=defaults[i];
        else{draft[i].chord=primary;draft[i].aliases=std::move(aliases);draft[i].sequences=std::move(ordered);draft[i].overridden=true;}
        ++imported;
    }
    if(!valid||!imported||xml.isError()||!validateEditorShortcuts(draft))return {};
    return draft;
}
}
