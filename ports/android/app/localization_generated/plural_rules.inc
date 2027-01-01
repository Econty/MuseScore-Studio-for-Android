// Generated from Babel 2.17 / Unicode CLDR cardinal rules; integer n only.
if (locale == "af" || locale == "bg" || locale == "el" || locale == "eo" || locale == "eu" || locale == "fo" || locale == "hu" || locale == "ka" || locale == "ml" || locale == "mn_MN" || locale == "nb" || locale == "nn" || locale == "tr") {
    if (count != 2) return -1;
    if (((n == 1))) return 0;
    return 1;
}
if (locale == "ar" || locale == "ar_DZ" || locale == "ar_EG" || locale == "ar_SD") {
    if (count != 6) return -1;
    if ((((n % 100) >= 3 && (n % 100) <= 10))) return 3;
    if ((((n % 100) >= 11 && (n % 100) <= 99))) return 4;
    if (((n == 1))) return 1;
    if (((n == 2))) return 2;
    if (((n == 0))) return 0;
    return 5;
}
if (locale == "ast" || locale == "de" || locale == "en" || locale == "en_GB" || locale == "en_US" || locale == "et" || locale == "fi" || locale == "gl" || locale == "nl" || locale == "sv" || locale == "sv_SE") {
    if (count != 2) return -1;
    if ((((n == 1)) && ((0 == 0)))) return 0;
    return 1;
}
if (locale == "be") {
    if (count != 4) return -1;
    if (((((n % 10) >= 2 && (n % 10) <= 4)) && (!(((n % 100) >= 12 && (n % 100) <= 14))))) return 1;
    if ((((((n % 10) == 0)) || (((n % 10) >= 5 && (n % 10) <= 9))) || (((n % 100) >= 11 && (n % 100) <= 14)))) return 2;
    if (((((n % 10) == 1)) && (!(((n % 100) == 11))))) return 0;
    return 3;
}
if (locale == "br") {
    if (count != 5) return -1;
    if (((((n % 10) >= 3 && (n % 10) <= 4) || ((n % 10) == 9)) && (!(((n % 100) >= 10 && (n % 100) <= 19) || ((n % 100) >= 70 && (n % 100) <= 79) || ((n % 100) >= 90 && (n % 100) <= 99))))) return 2;
    if (((!((n == 0))) && (((n % 1000000) == 0)))) return 3;
    if (((((n % 10) == 1)) && (!(((n % 100) == 11) || ((n % 100) == 71) || ((n % 100) == 91))))) return 0;
    if (((((n % 10) == 2)) && (!(((n % 100) == 12) || ((n % 100) == 72) || ((n % 100) == 92))))) return 1;
    return 4;
}
if (locale == "ca" || locale == "ca@valencia" || locale == "scn") {
    if (count != 2) return -1;
    return (((n == 1)) && ((0 == 0))) ? 0 : 1;
}
if (locale == "cs" || locale == "sk") {
    if (count != 4) return -1;
    if ((((n >= 2 && n <= 4)) && ((0 == 0)))) return 1;
    if ((!((0 == 0)))) return 2;
    if ((((n == 1)) && ((0 == 0)))) return 0;
    return 3;
}
if (locale == "cy") {
    if (count != 6) return -1;
    if (n == 0) return 0;
    if (n == 1) return 1;
    if (n == 2) return 2;
    if (n == 3) return 3;
    if (n == 6) return 4;
    return 5;
}
if (locale == "da") {
    if (count != 2) return -1;
    if ((((n == 1)) || ((!((0 == 0))) && ((n == 0) || (n == 1))))) return 0;
    return 1;
}
if (locale == "es") {
    if (count != 3) return -1;
    if (((((((0 == 0)) && (!((n == 0)))) && (((n % 1000000) == 0))) && ((0 == 0))) || (!((0 >= 0 && 0 <= 5))))) return 1;
    if (((n == 1))) return 0;
    return 2;
}
if (locale == "fa" || locale == "hi_IN") {
    if (count != 2) return -1;
    if ((((n == 0)) || ((n == 1)))) return 0;
    return 1;
}
if (locale == "fil") {
    if (count != 2) return -1;
    if ((((((0 == 0)) && ((n == 1) || (n == 2) || (n == 3))) || (((0 == 0)) && (!(((n % 10) == 4) || ((n % 10) == 6) || ((n % 10) == 9))))) || ((!((0 == 0))) && (!(((0 % 10) == 4) || ((0 % 10) == 6) || ((0 % 10) == 9)))))) return 0;
    return 1;
}
if (locale == "fr") {
    if (count != 3) return -1;
    if (((((((0 == 0)) && (!((n == 0)))) && (((n % 1000000) == 0))) && ((0 == 0))) || (!((0 >= 0 && 0 <= 5))))) return 1;
    if (((n == 0) || (n == 1))) return 0;
    return 2;
}
if (locale == "ga") {
    if (count != 5) return -1;
    if (((n >= 3 && n <= 6))) return 2;
    if (((n >= 7 && n <= 10))) return 3;
    if (((n == 1))) return 0;
    if (((n == 2))) return 1;
    return 4;
}
if (locale == "gd") {
    if (count != 4) return -1;
    if (((n >= 3 && n <= 10) || (n >= 13 && n <= 19))) return 2;
    if (((n == 1) || (n == 11))) return 0;
    if (((n == 2) || (n == 12))) return 1;
    return 3;
}
if (locale == "he") {
    if (count != 3) return -1;
    if (((((n == 1)) && ((0 == 0))) || (((n == 0)) && (!((0 == 0)))))) return 0;
    if ((((n == 2)) && ((0 == 0)))) return 1;
    return 2;
}
if (locale == "hr" || locale == "sr" || locale == "sr_RS") {
    if (count != 3) return -1;
    if ((((((0 == 0)) && (((n % 10) >= 2 && (n % 10) <= 4))) && (!(((n % 100) >= 12 && (n % 100) <= 14)))) || ((((0 % 10) >= 2 && (0 % 10) <= 4)) && (!(((0 % 100) >= 12 && (0 % 100) <= 14)))))) return 1;
    if ((((((0 == 0)) && (((n % 10) == 1))) && (!(((n % 100) == 11)))) || ((((0 % 10) == 1)) && (!(((0 % 100) == 11)))))) return 0;
    return 2;
}
if (locale == "hy" || locale == "kab") {
    if (count != 2) return -1;
    if (((n == 0) || (n == 1))) return 0;
    return 1;
}
if (locale == "id" || locale == "ig" || locale == "ja" || locale == "ko" || locale == "th" || locale == "uz@Latn" || locale == "vi" || locale == "zh_CN" || locale == "zh_HK" || locale == "zh_TW") {
    return count == 1 ? 0 : -1;
}
if (locale == "it") {
    if (count != 3) return -1;
    if (((((((0 == 0)) && (!((n == 0)))) && (((n % 1000000) == 0))) && ((0 == 0))) || (!((0 >= 0 && 0 <= 5))))) return 1;
    if ((((n == 1)) && ((0 == 0)))) return 0;
    return 2;
}
if (locale == "lt") {
    if (count != 4) return -1;
    if (((((n % 10) >= 2 && (n % 10) <= 9)) && (!(((n % 100) >= 11 && (n % 100) <= 19))))) return 1;
    if ((!((0 == 0)))) return 2;
    if (((((n % 10) == 1)) && (!(((n % 100) >= 11 && (n % 100) <= 19))))) return 0;
    return 3;
}
if (locale == "lv") {
    if (count != 3) return -1;
    if (((((((n % 10) == 1)) && (!(((n % 100) == 11)))) || ((((0 == 2)) && (((0 % 10) == 1))) && (!(((0 % 100) == 11))))) || ((!((0 == 2))) && (((0 % 10) == 1))))) return 1;
    if ((((((n % 10) == 0)) || (((n % 100) >= 11 && (n % 100) <= 19))) || (((0 == 2)) && (((0 % 100) >= 11 && (0 % 100) <= 19))))) return 0;
    return 2;
}
if (locale == "mt") {
    if (count == 4) {
        if (n == 1) return 0;
        if (n == 0 || (n % 100 >= 2 && n % 100 <= 10)) return 1;
        if (n % 100 >= 11 && n % 100 <= 19) return 2;
        return 3;
    }
    if (count != 5) return -1;
    if (n == 1) return 0;
    if (n == 2) return 1;
    if (n == 0 || (n % 100 >= 3 && n % 100 <= 10)) return 2;
    if (n % 100 >= 11 && n % 100 <= 19) return 3;
    return 4;
}
if (locale == "pl") {
    if (count != 4) return -1;
    if (((((0 == 0)) && (((n % 10) >= 2 && (n % 10) <= 4))) && (!(((n % 100) >= 12 && (n % 100) <= 14))))) return 1;
    if (((((((0 == 0)) && (!((n == 1)))) && (((n % 10) >= 0 && (n % 10) <= 1))) || (((0 == 0)) && (((n % 10) >= 5 && (n % 10) <= 9)))) || (((0 == 0)) && (((n % 100) >= 12 && (n % 100) <= 14))))) return 2;
    if ((((n == 1)) && ((0 == 0)))) return 0;
    return 3;
}
if (locale == "pt" || locale == "pt_BR") {
    if (count != 3) return -1;
    if (((((((0 == 0)) && (!((n == 0)))) && (((n % 1000000) == 0))) && ((0 == 0))) || (!((0 >= 0 && 0 <= 5))))) return 1;
    if (((n >= 0 && n <= 1))) return 0;
    return 2;
}
if (locale == "ro") {
    if (count != 3) return -1;
    if ((((!((0 == 0))) || ((n == 0))) || ((!((n == 1))) && (((n % 100) >= 1 && (n % 100) <= 19))))) return 1;
    if ((((n == 1)) && ((0 == 0)))) return 0;
    return 2;
}
if (locale == "ru" || locale == "uk") {
    if (count != 4) return -1;
    if (((((0 == 0)) && (((n % 10) >= 2 && (n % 10) <= 4))) && (!(((n % 100) >= 12 && (n % 100) <= 14))))) return 1;
    if ((((((0 == 0)) && (((n % 10) == 0))) || (((0 == 0)) && (((n % 10) >= 5 && (n % 10) <= 9)))) || (((0 == 0)) && (((n % 100) >= 11 && (n % 100) <= 14))))) return 2;
    if (((((0 == 0)) && (((n % 10) == 1))) && (!(((n % 100) == 11))))) return 0;
    return 3;
}
if (locale == "sl") {
    if (count != 4) return -1;
    if (((((0 == 0)) && (((n % 100) >= 3 && (n % 100) <= 4))) || (!((0 == 0))))) return 2;
    if ((((0 == 0)) && (((n % 100) == 1)))) return 0;
    if ((((0 == 0)) && (((n % 100) == 2)))) return 1;
    return 3;
}
