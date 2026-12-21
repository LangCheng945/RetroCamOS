#pragma once

#include <string>

namespace retro {
struct UpdateStatus {
    std::string version;
    std::string message;
};

UpdateStatus readUpdateVersion(const std::string& body, const std::string& installed);
UpdateStatus checkUpdate(const std::string& url, const std::string& installed, bool simulator);
}
