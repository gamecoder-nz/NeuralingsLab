#pragma once
#include "../Core/statistics.hpp"
#include <imgui.h>
#include <algorithm>
#include <cfloat>
#include <vector>

namespace StatisticsUI
{
    inline void Plot(const char* title, const std::vector<StatisticsSample>& history,
                     std::size_t first, double StatisticsSample::*field)
    {
        std::vector<float> values;
        values.reserve(history.size() - first);
        for (std::size_t i = first; i < history.size(); ++i)
            values.push_back(static_cast<float>(history[i].*field));
        ImGui::TextUnformatted(title);
        ImGui::PushID(title);
        if (values.size() >= 2)
            ImGui::PlotLines("##history", values.data(), static_cast<int>(values.size()),
                             0, nullptr, FLT_MAX, FLT_MAX, ImVec2(-1, 85));
        else
            ImGui::TextDisabled("At least two samples needed.");
        if (!values.empty())
            ImGui::Text("Latest: %.2f", values.back());
        ImGui::PopID();
    }

    inline bool Draw(const WorldSnapshot* world, const std::vector<StatisticsSample>& history,
                     bool connected, bool received)
    {
        bool refresh = false;
        ImGui::SetNextWindowSize(ImVec2(410, 620), ImGuiCond_FirstUseEver);
        if (!ImGui::Begin("Population Statistics"))
        {
            ImGui::End();
            return false;
        }

        if (!connected)
            ImGui::TextDisabled("Disconnected - displaying last received data.");

        if (world && !world->Neuralings.empty())
        {
            const auto s = CalculateStatistics(*world);
            ImGui::SeparatorText("Current population");
            ImGui::Text("Population: %u | Food: %zu", s.Population, world->Food.size());
            ImGui::Text("Average fitness: %.2f | Best: %.2f", s.AverageFitness, s.MaxFitness);
            ImGui::Text("Average age: %.1f s | Oldest: %.1f s", s.AverageAge, s.MaxAge);
            ImGui::Text("Average energy: %.2f", s.AverageEnergy);
            ImGui::Text("Average speed: %.2f", s.AverageSpeed);
            auto reversing=std::count_if(world->Neuralings.begin(),world->Neuralings.end(),
                [](const auto& n){return n.Speed<0;});
            ImGui::Text("Reversing now (orange): %d / %u (%.1f%%)",int(reversing),s.Population,
                        100.0*reversing/s.Population);
            ImGui::Text("Food eaten correctly: %llu", static_cast<unsigned long long>(s.GoodFoodCount));
            ImGui::Text("Food eaten too early: %llu", static_cast<unsigned long long>(s.BadFoodCount));
            const double total = static_cast<double>(s.GoodFoodCount) + s.BadFoodCount;
            const float success = total ? static_cast<float>(s.GoodFoodCount / total) : 0;
            if (total)
            {
                ImGui::Text("Feeding success: %.1f%%", 100 * success);
                ImGui::ProgressBar(success);
            }
            else ImGui::TextDisabled("No food consumed by current population yet.");
            ImGui::TextDisabled("Food counts refer to living Neuralings.");
            ImGui::Text("Total replacements: %llu", static_cast<unsigned long long>(s.Replacements));
        }

        ImGui::SeparatorText("Server history");
        ImGui::BeginDisabled(!connected);
        refresh = ImGui::Button("Refresh history");
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::TextDisabled("Auto-refresh: 5s");

        if (!received)
            ImGui::TextDisabled("Waiting for server history (updated server required).");
        else if (history.empty())
            ImGui::TextDisabled("No historical samples yet.");
        else
        {
            static int range = 2;
            const char* ranges[] = {"Last hour", "Last 24 hours", "Last 7 days"};
            ImGui::Combo("Simulation range", &range, ranges, IM_ARRAYSIZE(ranges));
            const double durations[] = {3600, 86400, 604800};
            const double cutoff = history.back().SimulationTime - durations[range];
            const auto begin = std::lower_bound(history.begin(), history.end(), cutoff,
                [](const StatisticsSample& s, double time) { return s.SimulationTime < time; });
            const auto first = static_cast<std::size_t>(begin - history.begin());
            ImGui::Text("%.2f - %.2f simulation hours", history[first].SimulationTime / 3600,
                        history.back().SimulationTime / 3600);
            ImGui::TextDisabled("%zu samples (one per simulation minute)", history.size() - first);
            ImGui::TextDisabled("Horizontal axis: sample order, oldest to newest.");
            if (ImGui::CollapsingHeader("Fitness", ImGuiTreeNodeFlags_DefaultOpen))
            {
                Plot("Mean fitness", history, first, &StatisticsSample::AverageFitness);
                Plot("Best fitness", history, first, &StatisticsSample::MaxFitness);
            }
            if (ImGui::CollapsingHeader("Survival"))
            {
                Plot("Mean age (seconds)", history, first, &StatisticsSample::AverageAge);
                Plot("Oldest living Neuraling (seconds)", history, first, &StatisticsSample::MaxAge);
                Plot("Mean energy", history, first, &StatisticsSample::AverageEnergy);
            }
            if (ImGui::CollapsingHeader("Movement"))
                Plot("Mean speed", history, first, &StatisticsSample::AverageSpeed);
            if (ImGui::CollapsingHeader("Feeding"))
            {
                std::vector<float> ratios;
                ratios.reserve(history.size() - first);
                for (std::size_t i = first; i < history.size(); ++i)
                {
                    const auto& s = history[i];
                    const double total = static_cast<double>(s.GoodFoodCount) + s.BadFoodCount;
                    ratios.push_back(total ? static_cast<float>(100.0 * s.GoodFoodCount / total) : 0);
                }
                ImGui::TextUnformatted("Successful feeding (%)");
                if (ratios.size() >= 2)
                    ImGui::PlotLines("##feeding", ratios.data(), static_cast<int>(ratios.size()),
                                     0, nullptr, 0, 100, ImVec2(-1, 85));
                else ImGui::TextDisabled("At least two samples needed.");
                ImGui::TextDisabled("Living agents only; no food is plotted as 0%%.");
            }
            if (ImGui::CollapsingHeader("Evolution"))
            {
                std::vector<float> rates;
                rates.reserve(history.size() - first);
                for (std::size_t i = first + 1; i < history.size(); ++i)
                {
                    const auto& a = history[i - 1];
                    const auto& b = history[i];
                    rates.push_back(b.Replacements >= a.Replacements
                        ? static_cast<float>(60.0 * (b.Replacements - a.Replacements) /
                            (b.SimulationTime - a.SimulationTime)) : 0);
                }
                ImGui::TextUnformatted("Replacements per simulation minute");
                if (rates.size() >= 2)
                    ImGui::PlotLines("##replacements", rates.data(), static_cast<int>(rates.size()),
                                     0, nullptr, FLT_MAX, FLT_MAX, ImVec2(-1, 85));
                else ImGui::TextDisabled("At least three samples needed.");
            }
        }
        ImGui::End();
        return refresh;
    }
}
