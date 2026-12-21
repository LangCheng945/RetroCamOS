#include "update.hpp"

#include <array>
#include <cerrno>
#include <charconv>
#include <fcntl.h>
#include <optional>
#include <spawn.h>
#include <string_view>
#include <sys/wait.h>
#include <unistd.h>

extern char** environ;

namespace retro {
namespace {
std::optional<std::array<unsigned, 3>> parseVersion(std::string_view text)
{
    std::array<unsigned, 3> version{};
    for (auto& part : version) {
        const auto length = text.find('.');
        const auto field = text.substr(0, length);
        if (field.empty() || field.size() > 9 || (field.size() > 1 && field.front() == '0')) return {};
        const auto converted = std::from_chars(field.begin(), field.end(), part);
        if (converted.ec != std::errc{} || converted.ptr != field.end()) return {};
        if ((&part == &version.back()) != (length == text.npos)) return {};
        text.remove_prefix(length == text.npos ? field.size() : length + 1);
    }
    return version;
}

std::optional<std::string> fetch(const std::string& url)
{
    int pipeFds[2];
    if (pipe2(pipeFds, O_CLOEXEC) != 0) return {};
    posix_spawn_file_actions_t actions;
    if (posix_spawn_file_actions_init(&actions) != 0) {
        close(pipeFds[0]);
        close(pipeFds[1]);
        return {};
    }
    const char* args[] = {"curl", "-q", "--fail", "--silent", "--proto", "=https", "--max-time", "8",
                          "--max-filesize", "32", "--", url.c_str(), nullptr};
    pid_t child = -1;
    const bool ready = posix_spawn_file_actions_adddup2(&actions, pipeFds[1], STDOUT_FILENO) == 0;
    const int error = ready ? posix_spawnp(&child, "curl", &actions, nullptr, const_cast<char* const*>(args), environ) : EINVAL;
    posix_spawn_file_actions_destroy(&actions);
    close(pipeFds[1]);
    std::string body;
    if (!error) {
        char buffer[33];
        while (body.size() <= 32) {
            const auto size = read(pipeFds[0], buffer, sizeof(buffer));
            if (size < 0 && errno == EINTR) continue;
            if (size <= 0) break;
            body.append(buffer, size);
        }
    }
    close(pipeFds[0]);
    if (error) return {};
    int status;
    pid_t waited;
    do { waited = waitpid(child, &status, 0); } while (waited < 0 && errno == EINTR);
    if (waited != child || !WIFEXITED(status) || WEXITSTATUS(status) != 0 || body.size() > 32) return {};
    return body;
}
}

UpdateStatus readUpdateVersion(const std::string& body, const std::string& installed)
{
    const auto last = body.find_last_not_of("\r\n");
    const auto version = last == body.npos ? std::string{} : body.substr(0, last + 1);
    const auto current = parseVersion(installed);
    const auto available = parseVersion(version);
    if (body.size() > 32 || !current || !available) return {{}, "Invalid release version"};
    if (*available > *current) return {version, "New version available"};
    if (*available == *current) return {version, "Current version is up to date"};
    return {version, "Published version is older"};
}

UpdateStatus checkUpdate(const std::string& url, const std::string& installed, bool simulator)
{
    if (url.empty() && simulator) return {"2.2.0", "Simulator: sample update available"};
    if (url.empty()) return {{}, "No update source configured"};
    if (url.rfind("https://", 0) != 0 || url.size() > 1024)
        return {{}, "Update source must use HTTPS"};
    const auto body = fetch(url);
    return body ? readUpdateVersion(*body, installed) : UpdateStatus{{}, "Cannot reach update source"};
}
}
