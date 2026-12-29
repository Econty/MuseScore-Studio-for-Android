// SPDX-License-Identifier: GPL-3.0-only
#include "../app/language_pack.h"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <iterator>
using namespace muse::android;
using namespace muse::android::localization;

std::vector<uint8_t> readBytes(const std::filesystem::path& path)
{
    std::ifstream file(path,std::ios::binary);
    return {std::istreambuf_iterator<char>(file),std::istreambuf_iterator<char>()};
}
void printHex(std::u16string_view text)
{
    for(char16_t c:text) std::cout<<std::hex<<std::setw(4)<<std::setfill('0')<<unsigned(c);
}

int main(int argc,char** argv)
{
    assert(argc>=2);
    const std::filesystem::path folder=argv[1];
    size_t tested=0;
    for(size_t i=2;i<locales.size();++i) {
        const auto& locale=locales[i];
        if(locale.code=="ru")continue;
        auto bytes=readBytes(folder/(std::string(locale.code)+".mlp"));
        assert(!bytes.empty());
        auto pack=LanguagePack::decode(bytes,locale.code);
        assert(pack&&pack->code()==locale.code);
        ++tested;
        assert(!LanguagePack::decode(bytes,"invalid"));
        auto damaged=bytes;damaged.back()^=1;
        assert(!LanguagePack::decode(damaged,locale.code));
        assert(!LanguagePack::decode(std::span(bytes).first(bytes.size()-1),locale.code));
        if(locale.code=="fr" || locale.code=="de" || locale.code=="es" || locale.code=="tr" ||
           locale.code=="nl" || locale.code=="da" || locale.code=="sv" || locale.code=="sv_SE" ||
           locale.code=="fi" || locale.code=="zh_CN" || locale.code=="zh_HK" || locale.code=="zh_TW" || locale.code=="ja" ||
           locale.code=="cs" || locale.code=="pl" || locale.code=="ko" || locale.code=="sl" ||
           locale.code=="pt" || locale.code=="pt_BR" || locale.code=="ca" || locale.code=="ca@valencia" || locale.code=="it" || locale.code=="ro" || locale.code=="nb" || locale.code=="ast" || locale.code=="fo" || locale.code=="hu" || locale.code=="af") {
            for(size_t group=0;group<2;++group)
                for(auto id:packOrders[group]) assert(!pack->value(group,id).empty());
        }
        if(locale.code=="es" || locale.code=="tr") {
            for(auto id:packUpstreamIds) assert(!pack->value(2,id).empty());
            for(auto id:packPluralIds) {
                const auto forms=pack->pluralForms(id);
                assert(!forms.empty());
                for(auto form:forms) assert(!form.empty());
            }
            assert(pack->text(u"Reading mode",TranslationDomain::Interface)==
                (locale.code=="es" ? u"Modo lectura" : u"Okuma modu"));
        }
        if(locale.code=="nl" || locale.code=="da" || locale.code=="fi" ||
           locale.code=="sv" || locale.code=="sv_SE" || locale.code=="zh_CN" || locale.code=="ja") {
            for(auto id:packUpstreamIds) assert(!pack->value(2,id).empty());
            for(auto id:packPluralIds) {
                const auto forms=pack->pluralForms(id);
                assert(!forms.empty());
                for(auto form:forms) assert(!form.empty());
            }
        }
        if(locale.code=="cs" || locale.code=="pl" || locale.code=="ko" || locale.code=="sl") {
            for(auto id:packUpstreamIds) assert(!pack->value(2,id).empty());
            for(auto id:packPluralIds) {
                const auto forms=pack->pluralForms(id);
                assert(forms.size()==(locale.code=="ko" ? 1 : 4));
                for(auto form:forms) assert(!form.empty());
            }
            const auto reading = pack->text(u"Reading mode",TranslationDomain::Interface);
            assert(reading==(locale.code=="cs" ? u"Režim čtení" :
                locale.code=="pl" ? u"Tryb czytania" :
                locale.code=="sl" ? u"Način branja" : u"읽기 모드"));
        }
        if(locale.code=="pt" || locale.code=="pt_BR") {
            for(auto id:packUpstreamIds) assert(!pack->value(2,id).empty());
            for(auto id:packPluralIds) {
                const auto forms=pack->pluralForms(id);
                assert(forms.size()==3);
                for(auto form:forms) assert(!form.empty());
            }
            assert(pack->text(u"Reading mode",TranslationDomain::Interface)==u"Modo de leitura");
            assert(pack->text(u"Download all sounds",TranslationDomain::Interface)==
                (locale.code=="pt" ? u"Transferir todos os sons" : u"Baixar todos os timbres"));
            assert(pack->text(u"Save As…",TranslationDomain::Interface)==
                (locale.code=="pt" ? u"Guardar como..." : u"Salvar como…"));
        }
        if(locale.code=="zh_HK" || locale.code=="zh_TW") {
            for(auto id:packUpstreamIds) assert(!pack->value(2,id).empty());
            for(auto id:packPluralIds) {
                const auto forms=pack->pluralForms(id);
                assert(forms.size()==1 && !forms[0].empty());
            }
            assert(pack->text(u"Reading mode",TranslationDomain::Interface)==u"閱讀模式");
            assert(pack->text(u"Download all sounds",TranslationDomain::Interface)==u"下載所有音色");
            assert(pack->text(u"Save to Library",TranslationDomain::Interface)==
                (locale.code=="zh_HK" ? u"保存到樂譜庫" : u"儲存到樂譜庫"));
            assert(pack->text(u"Voice",TranslationDomain::Interface)==u"聲部");
            assert(pack->text(u"Open",TranslationDomain::Interface)==
                (locale.code=="zh_HK" ? u"開啓" : u"開啟"));
            assert(pack->text(u"My palette",TranslationDomain::Interface)==
                (locale.code=="zh_HK" ? u"我的符號面板" : u"我的記號面板"));
        }
        if(locale.code=="af") {
            for(auto id:packUpstreamIds) assert(!pack->value(2,id).empty());
            assert(pack->text(u"Reading mode",TranslationDomain::Interface)==u"Leesmodus");
            assert(pack->text(u"Download all sounds",TranslationDomain::Interface)==u"Laai alle klanke af");
            assert(pack->text(u"Language pack unavailable",TranslationDomain::Interface)==u"Taalpakket nie beskikbaar nie");
            for(auto id:packPluralIds) {
                const auto forms=pack->pluralForms(id);
                assert(forms.size()==2);
                for(auto form:forms) assert(!form.empty());
            }
        }
        if(locale.code=="hu") {
            for(auto id:packUpstreamIds) assert(!pack->value(2,id).empty());
            assert(pack->text(u"Reading mode",TranslationDomain::Interface)==u"Olvasási mód");
            assert(pack->text(u"Download all sounds",TranslationDomain::Interface)==u"Minden hang letöltése");
            assert(pack->text(u"Language pack unavailable",TranslationDomain::Interface)==u"A nyelvi csomag nem érhető el");
            for(auto id:packPluralIds) {
                const auto forms=pack->pluralForms(id);
                assert(forms.size()==2);
                for(auto form:forms) assert(!form.empty());
            }
        }
        if(locale.code=="fo") {
            for(auto id:packUpstreamIds) assert(!pack->value(2,id).empty());
            assert(pack->text(u"Reading mode",TranslationDomain::Interface)==u"Lesiháttur");
            assert(pack->text(u"Download all sounds",TranslationDomain::Interface)==u"Tak øll ljóð niður");
            assert(pack->text(u"Language pack unavailable",TranslationDomain::Interface)==u"Málpakkin er ikki tøkur");
            for(auto id:packPluralIds) {
                const auto forms=pack->pluralForms(id);
                assert(forms.size()==2);
                for(auto form:forms) assert(!form.empty());
            }
        }
        if(locale.code=="ast") {
            for(auto id:packUpstreamIds) assert(!pack->value(2,id).empty());
            for(auto id:packPluralIds) {
                const auto forms=pack->pluralForms(id);
                assert(forms.size()==2);
                for(auto form:forms) assert(!form.empty());
            }
            assert(pack->text(u"Reading mode",TranslationDomain::Interface)==u"Mou de llectura");
            assert(pack->text(u"Download all sounds",TranslationDomain::Interface)==u"Baxar tolos soníos");
            assert(pack->text(u"Language pack unavailable",TranslationDomain::Interface)==u"Paquete de llingua non disponible");
        }
        if(locale.code=="nb") {
            for(auto id:packUpstreamIds) assert(!pack->value(2,id).empty());
            for(auto id:packPluralIds) {
                const auto forms=pack->pluralForms(id);
                assert(forms.size()==2);
                for(auto form:forms) assert(!form.empty());
            }
            assert(pack->text(u"Reading mode",TranslationDomain::Interface)==u"Lesemodus");
            assert(pack->text(u"Download all sounds",TranslationDomain::Interface)==u"Last ned alle lyder");
            assert(pack->text(u"Language pack unavailable",TranslationDomain::Interface)==u"Språkpakken er utilgjengelig");
        }
        if(locale.code=="ro") {
            for(auto id:packUpstreamIds) assert(!pack->value(2,id).empty());
            for(auto id:packPluralIds) {
                const auto forms=pack->pluralForms(id);
                assert(forms.size()==3);
                for(auto form:forms) assert(!form.empty());
            }
            assert(pack->text(u"Reading mode",TranslationDomain::Interface)==u"Mod de lectură");
            assert(pack->text(u"Download all sounds",TranslationDomain::Interface)==u"Descarcă toate sunetele");
        }
        if(locale.code=="it") {
            for(auto id:packUpstreamIds) assert(!pack->value(2,id).empty());
            for(auto id:packPluralIds) {
                const auto forms=pack->pluralForms(id);
                assert(forms.size()==3);
                for(auto form:forms) assert(!form.empty());
            }
            assert(pack->text(u"Reading mode",TranslationDomain::Interface)==u"Modalità lettura");
            assert(pack->text(u"Download all sounds",TranslationDomain::Interface)==u"Scarica tutti i suoni");
        }
        if(locale.code=="ca" || locale.code=="ca@valencia") {
            for(auto id:packUpstreamIds) assert(!pack->value(2,id).empty());
            for(auto id:packPluralIds) {
                const auto forms=pack->pluralForms(id);
                assert(forms.size()==2);
                for(auto form:forms) assert(!form.empty());
            }
            assert(pack->text(u"Add instruments",TranslationDomain::Interface)==
                (locale.code=="ca" ? u"Afegeix instruments" : u"Afig instruments"));
            assert(pack->text(u"Reading mode",TranslationDomain::Interface)==u"Mode de lectura");
            assert(pack->text(u"Download all sounds",TranslationDomain::Interface)==
                (locale.code=="ca" ? u"Baixa tots els sons" : u"Descarrega tots els sons"));
        }
        if(locale.code=="ja") {
            assert(pack->text(u"Accordion",TranslationDomain::Instrument)==u"アコーディオン");
            assert(pack->text(u"Guitar",TranslationDomain::Instrument)==u"ギター");
        }
        if(locale.code=="de") {
            for(auto id:packUpstreamIds) assert(!pack->value(2,id).empty());
            for(auto id:packPluralIds) {
                const auto forms=pack->pluralForms(id);
                assert(!forms.empty());
                for(auto form:forms)assert(!form.empty());
            }
            assert(pack->text(u"Reading mode",TranslationDomain::Interface)==u"Lesemodus");
            assert(pack->plural(u"musescore",u"project/export",u"%n space(s)",u"",2)==u"%n Leerzeichen");
        }
        if(locale.code=="fr") {
            // The two bass-clef variants share a picker label but have distinct
            // identity, default marker and trait. Preserve original metadata.
            constexpr auto name = u"Bass Clarinet (bass clef)";
            constexpr auto context = u"engraving/instruments";
            const auto bb = originalId(u"instruments", context, name, u"bb-bass-clarinet-bass-clef trackName");
            const auto a = originalId(u"instruments", context, name, u"a-bass-clarinet-bass-clef) trackName");
            assert(bb != a && !pack->value(2,bb).empty() && !pack->value(2,a).empty());
            assert(pack->original(u"instruments", context, u"*(B♭)", u"bb-bass-clarinet-bass-clef traitName") == u"*(Si♭)");
            assert(pack->original(u"instruments", context, u"A", u"a-bass-clarinet-bass-clef) traitName") == u"La");
            constexpr auto source = u"%n dot(s) on fret(s) %1";
            const auto forms = pack->pluralForms(originalId(u"musescore", u"engraving", source));
            assert(forms.size()==3);
            assert(pack->plural(u"musescore",u"engraving",source,u"",0)==forms[0]);
            assert(pack->plural(u"musescore",u"engraving",source,u"",2)==forms[2]);
            assert(pack->text(u"Cancel",TranslationDomain::Interface)==u"Annuler");
            assert(pack->original(u"instruments",u"engraving/instruments",u"Winds",u"winds trackName")!=u"Winds");
            assert(pack->text(u"Cloud scores",TranslationDomain::Interface)==u"Partitions dans le cloud");
            if(argc>=3&&std::string_view(argv[2])=="--dump-fr") {
                for(auto id:packUpstreamIds) {
                    std::cout<<"T "<<std::hex<<std::setw(16)<<std::setfill('0')<<id<<" ";
                    printHex(pack->value(2,id));std::cout<<"\n";
                }
                for(auto id:packPluralIds) {
                    auto forms=pack->pluralForms(id);
                    std::cout<<"P "<<std::hex<<std::setw(16)<<std::setfill('0')<<id<<" ";
                    for(auto form:forms){printHex(form);std::cout<<":";}std::cout<<"\n";
                }
                for(size_t group=0;group<2;++group) {
                    for(auto id:packOrders[group]) {
                        std::cout<<(group==0?"I ":"N ")<<std::hex<<std::setw(16)<<std::setfill('0')<<id<<" ";
                        printHex(pack->value(group,id));std::cout<<"\n";
                    }
                }
            }
        }
    }
    assert(tested==69);
    assert(resolve(InterfaceLanguage::System,"fr-FR")==InterfaceLanguage::Locale_fr);
    assert(resolve(InterfaceLanguage::System,"zh-CN")==InterfaceLanguage::Locale_zh_CN);
    assert(resolve(InterfaceLanguage::System,"ca@valencia")==InterfaceLanguage::Locale_ca_valencia);
    std::cerr<<"Validated "<<tested<<" packed locales, plus built-in Russian and English.\n";
}
