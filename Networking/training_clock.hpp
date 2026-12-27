#pragma once
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

struct TrainingStatus
{
    std::uint64_t environment = 0;
    double remaining = 0;
    double speed = 0;
    bool paused = false;

    std::string Countdown() const
    {
        if (paused) return "Paused";
        if (!(speed > 0)) return "Measuring speed...";
        double seconds = std::ceil(remaining / speed);
        if (seconds > 3599999) return "Over 999 hours";
        auto t = static_cast<int>(seconds);
        char buffer[32];
        std::snprintf(buffer, sizeof buffer, "%02d:%02d:%02d", t/3600, (t/60)%60, t%60);
        return buffer;
    }
};

class TrainingClock
{
    using Time = std::chrono::steady_clock::time_point;
    Time last{};
    double previous = 0;
    bool running = false;
public:
    TrainingStatus status;
    // Call from the simulation thread. Time includes work done between samples.
    bool Sample(Time now, double simulation, std::uint64_t environment,
                double remaining, bool paused)
    {
        double elapsed = std::chrono::duration<double>(now-last).count();
        bool reset = !running || paused != status.paused || simulation < previous;
        if (!reset && environment == status.environment && elapsed < 0.5) return false;
        if (reset || paused || elapsed <= 0 || simulation == previous)
            status.speed = 0;
        else
        {
            double measured = (simulation-previous)/elapsed;
            double weight = status.speed > 0 ? 1-std::exp(-elapsed/4.0) : 1;
            status.speed += weight*(measured-status.speed);
        }
        status.environment = environment;
        status.remaining = remaining > 0 ? remaining : 0;
        status.paused = paused;
        running = true;
        last = now;
        previous = simulation;
        return true;
    }
};
