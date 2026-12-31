#include "../Core/statistics.hpp"
#include "../Networking/network_protocol.hpp"
#include "../Server/statistics.hpp"
#include <cassert>
#include <filesystem>
#include <iostream>
#include <limits>
#include <stdexcept>

void Check(bool good) { if (!good) throw std::runtime_error("statistics test failed"); }

int main()
{
    WorldSnapshot world;
    world.SimulationTime = 60;
    world.Replacements = 41;
    NeuralingSnapshot a, b;
    a.Fitness = -100; b.Fitness = -50;
    a.Age = 20; b.Age = 60;
    a.Energy = 80; b.Energy = 20;
    a.Speed = -30; b.Speed = 50;
    a.GoodFoodCount = 2; b.GoodFoodCount = 3;
    a.BadFoodCount = 1; b.BadFoodCount = 2;
    world.Neuralings = {a,b};
    const auto s = CalculateStatistics(world);
    Check(s.AverageFitness == -75 && s.MaxFitness == -50 && s.AverageAge == 40 &&
          s.MaxAge == 60 && s.AverageEnergy == 50 && s.AverageSpeed == 40 &&
          s.GoodFoodCount == 5 && s.BadFoodCount == 3 && s.Replacements == 41);
    auto packet = NetworkProtocol::SerializeStatistics({s});
    std::vector<StatisticsSample> out;
    Check(NetworkProtocol::DeserializeStatistics(packet, out) && out.size() == 1);
    Check(out[0].MaxFitness == -50 && out[0].GoodFoodCount == 5);
    packet.pop_back();
    Check(!NetworkProtocol::DeserializeStatistics(packet, out) && out.size() == 1);
    Check(!NetworkProtocol::DeserializeStatistics(NetworkProtocol::SerializeStatistics({s,s}), out));
    Check(NetworkProtocol::DeserializeStatistics(NetworkProtocol::SerializeStatistics({}), out) && out.empty());
    const auto dir = std::filesystem::temp_directory_path() / "neuralings-statistics-smoke";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directory(dir);
    const auto path = dir / "stats.csv";
    {
        StatisticsRecorder recorder(0, path);
        recorder.Record(world);
        world.SimulationTime = 120;
        recorder.Record(world);
        Check(recorder.History().size() == 2);
    }
    {
        StatisticsRecorder recorder(120, path);
        Check(recorder.History().size() == 2);
        recorder.Record(world); // duplicate checkpoint
        Check(recorder.History().size() == 2);
    }
    {
        StatisticsRecorder recorder(60, path); // rollback
        Check(recorder.History().size() == 1);
        Check(std::filesystem::exists(dir / "stats.csv.previous"));
        world.SimulationTime = 120;
        recorder.Record(world);
    }
    {
        StatisticsRecorder recorder(120, path);
        Check(recorder.History().size() == 2);
    }
    std::filesystem::remove_all(dir);
    std::cout << "Statistics aggregation, wire validation, persistence and rollback: PASS\n";
}
