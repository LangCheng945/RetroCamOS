#include "ui_language.hpp"
#include <cstdlib>
#include <iostream>
#include <unistd.h>

int main()
{
    char dir[] = "/tmp/retrocam-locale-XXXXXX";
    if (!mkdtemp(dir)) return 1;
    const std::filesystem::path data(dir);
    using namespace retro;
    using L = UiLanguage;
    bool ok = readUiLanguage(data) == L::English &&
              saveUiLanguage(data, L::TraditionalChinese) &&
              readUiLanguage(data) == L::TraditionalChinese &&
              saveUiLanguage(data, L::English) &&
              readUiLanguage(data) == L::English;
    std::ofstream(data / "ui-language") << "zh-TW extra\n";
    ok = ok && readUiLanguage(data) == L::English &&
         !saveUiLanguage(data / "ui-language", L::TraditionalChinese);
    std::filesystem::remove_all(data);
    if (!ok) std::cerr << "Locale preference invariant failed\n";
    return ok ? 0 : 1;
}
