#pragma once
#include <filesystem>
#include <fstream>
#include <string>

namespace retro {
enum class UiLanguage { English, TraditionalChinese };
inline UiLanguage readUiLanguage(const std::filesystem::path& data)
{
    std::ifstream in(data / "ui-language");
    std::string code;
    if (!(in >> code) || code != "zh-TW") return UiLanguage::English;
    std::string extra;
    return in >> extra ? UiLanguage::English : UiLanguage::TraditionalChinese;
}
inline bool saveUiLanguage(const std::filesystem::path& data, UiLanguage lang)
{
    std::error_code error;
    std::filesystem::create_directories(data, error);
    if (error) return false;
    const auto tmp = data / "ui-language.tmp";
    std::ofstream out(tmp, std::ios::trunc);
    out << (lang == UiLanguage::TraditionalChinese ? "zh-TW\n" : "en\n");
    out.close();
    if (out) {
        std::filesystem::rename(tmp, data / "ui-language", error);
        if (!error) return true;
    }
    std::filesystem::remove(tmp, error);
    return false;
}
}
