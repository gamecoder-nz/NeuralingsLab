#pragma once
#include <cstdint>
namespace Training {
    inline constexpr unsigned SecondsPerWorld = 1800;
    inline constexpr unsigned Every = 10; // completed environments
    inline constexpr unsigned Trials = 20;
    inline constexpr unsigned Seconds = 600;
    inline constexpr std::uint32_t Seed = 731001;
    inline constexpr unsigned SurvivalPercent = 80;
    inline constexpr unsigned FedPercent = 90;
    inline constexpr unsigned AccuracyPercent = 90;
    static_assert(Every && SecondsPerWorld && Trials >= 20 && Trials <= 1000);
    static_assert(Seconds >= 600 && Seconds <= 3600 && Seed <= 4294966000u);
    static_assert(SurvivalPercent <= 100 && FedPercent <= 100 && AccuracyPercent <= 100);
}
