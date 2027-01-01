// SPDX-License-Identifier: GPL-3.0-only
#include "../app/startup_language_offer.h"
#include <cassert>
#include <iostream>
int main() {
    using namespace muse::android;
    std::string directory="/tmp/muse-startup-language-XXXXXX";assert(mkdtemp(directory.data()));
    auto file=std::filesystem::path(directory)/"dismissed-language-offer";
    assert(startupLanguageOfferNeeded("ru",readStartupLanguageDismissal(file)));
    assert(saveStartupLanguageDismissal(file,"ru"));
    assert(!startupLanguageOfferNeeded("ru",readStartupLanguageDismissal(file)));
    assert(startupLanguageOfferNeeded("fr",readStartupLanguageDismissal(file)));
    assert(saveStartupLanguageDismissal(file,"zh_CN"));
    assert(!startupLanguageOfferNeeded("zh_CN",readStartupLanguageDismissal(file)));
    assert(!saveStartupLanguageDismissal(file,"../unsafe"));
    assert(readStartupLanguageDismissal(file)=="zh_CN");
    clearStartupLanguageDismissal(file);
    assert(startupLanguageOfferNeeded("zh_CN",readStartupLanguageDismissal(file)));
    std::filesystem::remove(directory);
    std::cout<<"Startup language dismissal PASS\n";
}
