// SPDX-License-Identifier: GPL-3.0-only
#include "../app/package_sort.h"
#include <cassert>
#include <iostream>
using muse::android::packageSortKey;
int main()
{
    assert(packageSortKey(u"Čeština")==u"cestina");
    assert(packageSortKey(u"Deutsch")>packageSortKey(u"Dansk"));
    assert(packageSortKey(u"Deutsch")>packageSortKey(u"Čeština"));
    assert(packageSortKey(u"Ёж")==u"еж");
    assert(packageSortKey(u"Фортепиано")==u"фортепиано");
    assert(packageSortKey(u"日本語")==u"日本語");
    assert(packageSortKey(u"한국어")==u"한국어");
    assert(packageSortKey(u"Español")==u"espanol");
    assert(packageSortKey(u"Norsk bokmål")==u"norsk bokmal");
    std::cout<<"Deterministic Unicode package ordering keys PASS\n";
}
