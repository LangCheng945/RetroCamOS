#pragma once
#include "devices.hpp"
#include <chrono>
#include <future>
#include <stdexcept>
#include <utility>

namespace retro {
class CameraSwitch {
public:
    using Clock = std::chrono::steady_clock;
    enum class Result { Idle, Pending, Changed, NoFrames };
    using Factory = std::unique_ptr<Camera> (*)(const std::string&);

    CameraSwitch(std::string source, Factory make)
        : factory(make), source_(std::move(source)), active(factory(source_)) {}

    const std::string& source() const { return source_; }
    bool pending() const { return static_cast<bool>(candidate); }
    auto latest() { return active->latest(); }

    bool request(std::string source, Clock::time_point now)
    {
        if (source.empty() || source == source_ || candidate ||
            (retiring.valid() && retiring.wait_for(std::chrono::seconds(0)) != std::future_status::ready))
            return false;
        auto next = factory(source);
        if (!next) throw std::runtime_error("Camera backend unavailable");
        target = std::move(source);
        candidate = std::move(next);
        deadline = now + std::chrono::seconds(6);
        return true;
    }

    Result poll(Clock::time_point now)
    {
        if (!candidate) return Result::Idle;
        if (candidate->latest().first) {
            std::swap(active, candidate);
            source_.swap(target);
            retireCandidate();
            return Result::Changed;
        }
        if (now < deadline) return Result::Pending;
        retireCandidate();
        return Result::NoFrames;
    }

private:
    void retireCandidate()
    {
        // Backend destructors join capture threads; retire off the UI tick.
        retiring = std::async(std::launch::async, [old = std::move(candidate)]() mutable { old.reset(); });
    }

    Factory factory;
    std::string source_, target;
    std::unique_ptr<Camera> active, candidate;
    Clock::time_point deadline{};
    std::future<void> retiring;
};
}
