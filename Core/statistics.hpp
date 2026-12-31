#pragma once
#include "world_snapshot.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

// Wire and CSV schema. Food counts are totals among living agents, not lifetime totals.
struct StatisticsSample
{
    double SimulationTime = 0;
    uint32_t Population = 0;
    double AverageFitness = 0, MaxFitness = 0;
    double AverageAge = 0, MaxAge = 0;
    double AverageEnergy = 0, AverageSpeed = 0;
    uint64_t GoodFoodCount = 0, BadFoodCount = 0, Replacements = 0;
};

inline constexpr std::size_t MAX_STATISTICS_SAMPLES = 10080; // 7 simulation days at 60s/sample
inline constexpr double STATISTICS_INTERVAL = 60.0;

inline StatisticsSample CalculateStatistics(const WorldSnapshot& world)
{
    StatisticsSample s{};
    s.SimulationTime = world.SimulationTime;
    s.Population = static_cast<uint32_t>(world.Neuralings.size());
    s.Replacements = world.Replacements;
    if (!s.Population) return s;
    s.MaxFitness = std::numeric_limits<double>::lowest();
    for (const auto& n : world.Neuralings)
    {
        s.AverageFitness += n.Fitness;
        s.MaxFitness = std::max(s.MaxFitness, static_cast<double>(n.Fitness));
        s.AverageAge += n.Age;
        s.MaxAge = std::max(s.MaxAge, static_cast<double>(n.Age));
        s.AverageEnergy += n.Energy;
        s.AverageSpeed += std::abs(n.Speed);
        s.GoodFoodCount += static_cast<uint64_t>(std::max(0, n.GoodFoodCount));
        s.BadFoodCount += static_cast<uint64_t>(std::max(0, n.BadFoodCount));
    }
    s.AverageFitness /= s.Population;
    s.AverageAge /= s.Population;
    s.AverageEnergy /= s.Population;
    s.AverageSpeed /= s.Population;
    return s;
}
