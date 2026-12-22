#pragma once
#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <string>
#include <string_view>

namespace retro {
// UI-only fixture. No networking, device access, credential persistence or logging.
class WifiDemo {
public:
    using Clock = std::chrono::steady_clock;
    enum class State { Idle, Connecting, DemoSuccess, DemoFailure, Cancelled, Invalid };
    enum class Mode { Lower, Upper, Numbers, Symbols };
    inline static constexpr std::array<const char*, 2> networks{"Demo-Workshop", "Demo-Unavailable"};

    void choose(std::string_view name)
    {
        clearPassword();
        ssid.assign(name);
        passwordField = !name.empty();
        state = State::Idle;
    }

    void edit(bool password)
    {
        if (state == State::Connecting) return;
        passwordField = password;
        mode = Mode::Lower;
    }

    void key(char ch)
    {
        if (state == State::Connecting || ch < 32 || ch > 126) return;
        if (passwordField) {
            if (length < secret.size()) secret[length++] = ch;
        } else if (ssid.size() < 32) {
            ssid += ch;
        }
        state = State::Idle;
    }

    void erase()
    {
        if (state == State::Connecting) return;
        if (passwordField && length > 0) secret[--length] = '\0';
        if (!passwordField && !ssid.empty()) ssid.pop_back();
        state = State::Idle;
    }

    std::string passwordText() const
    {
        return reveal ? std::string(secret.data(), length) : std::string(length, '*');
    }

    void clearPassword()
    {
        std::fill(secret.begin(), secret.end(), '\0');
        length = 0;
        reveal = false;
    }

    void leave()
    {
        clearPassword();
        state = State::Idle;
        mode = Mode::Lower;
    }

    void connect(Clock::time_point now)
    {
        if (state == State::Connecting) return;
        reveal = false;
        if (ssid.empty() || (length > 0 && length < 8)) {
            state = State::Invalid;
            return;
        }
        state = State::Connecting;
        deadline = now + std::chrono::milliseconds(700);
    }

    void cancel()
    {
        clearPassword();
        state = State::Cancelled;
    }

    bool tick(Clock::time_point now)
    {
        if (state != State::Connecting || now < deadline) return false;
        state = ssid == networks[1] ? State::DemoFailure : State::DemoSuccess;
        clearPassword();
        return true;
    }

    static constexpr std::string_view keys(Mode v)
    {
        switch (v) {
        case Mode::Lower: return "qwertyuiopasdfghjklzxcvbnm";
        case Mode::Upper: return "QWERTYUIOPASDFGHJKLZXCVBNM";
        case Mode::Numbers: return "1234567890!@#$%^&*()-_=+[]";
        case Mode::Symbols: return "{}\\|;:'\",.<>/?`~";
        }
        return {};
    }

    std::string ssid;
    State state = State::Idle;
    Mode mode = Mode::Lower;
    bool passwordField = false, reveal = false;
private:
    std::array<char, 63> secret{};
    std::size_t length = 0;
    Clock::time_point deadline{};
};
}
