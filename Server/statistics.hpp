#pragma once
#include "../Core/statistics.hpp"
#include <cmath>
#include <deque>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <locale>
#include <sstream>
#include <string>
#include <vector>

class StatisticsRecorder
{
public:
    StatisticsRecorder(double resumeTime,
                       const std::filesystem::path& filename = "neuralings_statistics.csv")
    {
        bool rolledBack = false;
        {
            std::ifstream input(filename);
            std::string line;
            while (std::getline(input, line))
            {
                std::replace(line.begin(), line.end(), ',', ' ');
                std::istringstream row(line);
                row.imbue(std::locale::classic());
                StatisticsSample s;
                if (!(row >> s.SimulationTime >> s.Population
                    >> s.AverageFitness >> s.MaxFitness >> s.AverageAge >> s.MaxAge
                    >> s.AverageEnergy >> s.AverageSpeed >> s.GoodFoodCount
                    >> s.BadFoodCount >> s.Replacements))
                    continue;
                if (!std::isfinite(s.SimulationTime) || s.SimulationTime < 0)
                    continue;
                if (s.SimulationTime > resumeTime + 0.0001)
                {
                    rolledBack = true;
                    continue;
                }
                Push(s);
            }
        }

        // The save can be older than the CSV after a crash or a fresh world.
        // Archive the original instead of mixing timelines or destroying data.
        if (rolledBack)
        {
            if (resumeTime <= 0.0) m_History.clear();
            auto backup = filename;
            backup += ".previous";
            for (unsigned i = 1; std::filesystem::exists(backup); ++i)
            {
                backup = filename;
                backup += ".previous." + std::to_string(i);
            }
            std::error_code error;
            std::filesystem::rename(filename, backup, error);
            if (error)
            {
                std::cerr << "Statistics archive failed; recording in memory only: "
                          << error.message() << '\n';
                return;
            }
            std::cout << "Previous statistics timeline archived: " << backup << '\n';
        }

        m_File.open(filename, std::ios::app);
        m_File.imbue(std::locale::classic());
        if (!m_File)
        {
            std::cerr << "Statistics CSV unavailable; recording in memory only.\n";
            return;
        }
        if (m_File.tellp() == std::streampos(0))
        {
            m_File << "SimulationTime,Population,AverageFitness,MaxFitness,"
                   << "AverageAge,MaxAge,AverageEnergy,AverageSpeed,GoodFoodCount,"
                   << "BadFoodCount,Replacements\n";
            // Restore the recent useful history on a rollback; the full old CSV is archived.
            if (rolledBack)
                for (const auto& s : m_History) Write(s);
            m_File.flush();
        }
    }

    void Record(const WorldSnapshot& snapshot)
    {
        const auto s = CalculateStatistics(snapshot);
        if (!s.Population || (!m_History.empty() &&
            s.SimulationTime <= m_History.back().SimulationTime)) return;
        Push(s);
        if (m_File)
        {
            Write(s);
            m_File.flush();
            if (!m_File)
                std::cerr << "Statistics CSV write failed; keeping in-memory history.\n";
        }
    }

    std::vector<StatisticsSample> History() const
    {
        return {m_History.begin(), m_History.end()};
    }

private:
    void Push(const StatisticsSample& s)
    {
        if (!m_History.empty() && s.SimulationTime <= m_History.back().SimulationTime)
            return;
        m_History.push_back(s);
        if (m_History.size() > MAX_STATISTICS_SAMPLES)
            m_History.pop_front();
    }
    void Write(const StatisticsSample& s)
    {
        m_File << std::setprecision(17) << s.SimulationTime << ',' << s.Population
            << ',' << s.AverageFitness << ',' << s.MaxFitness << ',' << s.AverageAge
            << ',' << s.MaxAge << ',' << s.AverageEnergy << ',' << s.AverageSpeed
            << ',' << s.GoodFoodCount << ',' << s.BadFoodCount << ',' << s.Replacements << '\n';
    }
    std::ofstream m_File;
    std::deque<StatisticsSample> m_History;
};
