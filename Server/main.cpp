#include "diagnostics.hpp"
#include "holdout.hpp"
#include "replay_service.hpp"
#include "recheck.hpp"
#include "validation.hpp"
#include "server.hpp"
#include "../Core/training_parameters.hpp"
#include <charconv>
#include "statistics.hpp"
#include "brain_collection.hpp"

#include "../Core/parameters.hpp"
#include "../Core/world.hpp"

#include <atomic>
#include <chrono>
#include <csignal>
#include <filesystem>
#include <iostream>
#include <mutex>
#include <thread>
#include <string_view>

namespace
{
    std::atomic<bool> g_Running = true;

    void SignalHandler(int)
    {
        g_Running = false;
    }
}

int main(int argc, char** argv)
{
    constexpr float FIXED_DELTA = 1.0f / 60.0f;
    constexpr auto SNAPSHOT_INTERVAL = std::chrono::milliseconds(16);
    constexpr auto SAVE_INTERVAL = std::chrono::minutes(5);

    bool runAsFastAsPossible = true;
    bool create=false, recheck=false;
    constexpr unsigned interval=Training::SecondsPerWorld;
    for(int i=1; i<argc; ++i) {
        std::string_view arg(argv[i]);
        if(arg=="--realtime") runAsFastAsPossible=false;
        else if(arg=="--recheck-240") recheck=true;
        else if(arg=="--new") create=true;
        else if(arg!="--training") {
            std::cerr<<"Usage: NeuralingsServer [--new | --recheck-240] [--realtime]\n";
            return 1;
        }
    }

    if(create && recheck) return 1;
    std::signal(SIGINT, SignalHandler);
    std::signal(SIGTERM, SignalHandler);

    try
    {
        // Bind before writing files, so a second instance cannot alter this run.
        std::atomic<bool> paused = false;
        std::atomic<bool> saveRequested = false;
        std::atomic<bool> dropFoodRequested = false;
        std::atomic<bool> statisticsRequested = false;
        constexpr uint16_t port=5051;
        Server server(port);
        if(create && fs::exists("Training") && !fs::is_empty("Training"))
            throw std::runtime_error("--new requires an empty Training folder.");
        if(!create && !fs::is_regular_file("Training/neuralings_save.json"))
            throw std::runtime_error("Copy the previous Training folder here or use --new once for a fresh population.");
        fs::create_directories("Training");
        fs::current_path("Training");
        std::cout<<"Neuralings Lab, "<<interval<<" simulation seconds per environment.\n";
        std::cout << "Data folder: " << fs::current_path() << "\n";
        Config config;
        World world(config);
        world.CreateWorld();

        if (std::filesystem::exists("neuralings_save.json"))
        {
            if (world.LoadFromJson())
                std::cout << "Loaded neuralings_save.json\n";
            else
            {
                std::cerr << "Save exists but could not be loaded; aborting to protect it.\n";
                return 1;
            }
        }

        auto rotate = [&]()
        {
            world.RotateEnvironment();
            world.SaveToJson();
            std::cout << "Started training world " << world.EnvironmentNumber()
                      << " at simulation time " << world.GetSimulationTime() << std::endl;
        };
        {
            if (world.EnvironmentNumber()==0) rotate();
            else std::cout << "Resuming training world " << world.EnvironmentNumber()
                           << ", elapsed " << world.EnvironmentAge() << " seconds.\n";
        }
        StatisticsRecorder statistics(world.GetSimulationTime());
        // One baseline if this is a new timeline, then sample every simulation minute.
        statistics.Record(world.CreateSnapshot());
        double lastStatisticsTime = world.GetSimulationTime();

        Ancestry::BrainLibrary archive;
        if(!archive.Summary().healthy) throw std::runtime_error("Check the training archive before restarting.");
        std::cout << "Validation results: " << (fs::current_path() / "Validation" / LAB_CONDITIONS) << std::endl;
        const auto group=fs::path("Validation") / LAB_CONDITIONS;
        if(recheck) Lab::Import240(group,world.EnvironmentNumber());
        Lab::Selector selection(group,archive,world.EnvironmentNumber());
        Lab::Validator validator(group);
        Lab::Diagnostics diagnostics(group);
        Lab::Holdout holdout(group,world.EnvironmentNumber());
        auto replay=std::make_shared<Lab::ReplayService>(group);
        server.SetReplayHandler([replay](const auto& data,auto deliver) {
            replay->Request(data,std::move(deliver));
        });
        double lastScan = world.GetSimulationTime();
        Ancestry::Collect(selection,world);
        auto catalogue = archive.Summary().Encode();
        std::cout << "Archived candidate brains: " << archive.Entries().size() << "\n";


        server.SetCommandHandler([&](PacketType type)
        {
            switch (type)
            {
            case PacketType::Pause:
                paused = true;
                break;
            case PacketType::Resume:
                paused = false;
                break;
            case PacketType::Save:
                saveRequested = true;
                break;
            case PacketType::DropFood:
                dropFoodRequested = true;
                break;
            case PacketType::RequestStatistics:
                statisticsRequested = true;
                break;
            default:
                break;
            }
        });

        server.Start();

        std::cout << "Neuralings server running on TCP port " << port << "\n";
        std::cout << "Press Ctrl+C to stop.\n";

        auto lastSnapshot = std::chrono::steady_clock::now();
        auto lastStatisticsReply = std::chrono::steady_clock::now() - std::chrono::seconds(2);
        auto lastSave = std::chrono::steady_clock::now();
        auto nextRealtimeStep = std::chrono::steady_clock::now();
        uint64_t loopCounter = 0;

        TrainingClock timer;
        while (g_Running)
        {
            const auto now = std::chrono::steady_clock::now();

            if (!paused)
                world.Update(FIXED_DELTA);

            if (dropFoodRequested.exchange(false))
                world.DropFood();

            if (world.GetSimulationTime() - lastStatisticsTime >= STATISTICS_INTERVAL)
            {
                statistics.Record(world.CreateSnapshot());
                lastStatisticsTime = world.GetSimulationTime();
            }

            if (world.GetSimulationTime() - lastScan >= Ancestry::Interval)
            {
                Ancestry::Collect(selection,world);
                lastScan = world.GetSimulationTime();
                catalogue = archive.Summary().Encode();
            }

            // Give the outgoing population its last archive opportunity before resetting ages.
            if (!paused && world.EnvironmentAge() >= interval)
            {
                if (lastScan != world.GetSimulationTime())
                    Ancestry::Collect(selection,world);
                selection.Finish(archive);
                catalogue = archive.Summary().Encode();
                validator.Checkpoint(world.EnvironmentNumber(),archive);
                rotate();
                lastScan = world.GetSimulationTime();
                lastSave = now;
            }

            if (timer.Sample(std::chrono::steady_clock::now(),
                    world.GetSimulationTime(), world.EnvironmentNumber(),
                    interval - world.EnvironmentAge(), paused.load()))
            {
                server.BroadcastTimer(timer.status);
                auto status=validator.Status(world.EnvironmentNumber());
                const auto& selections=selection.History();
                status.selection.assign(selections.size()>100 ? selections.end()-100 : selections.begin(),selections.end());
                server.BroadcastValidation(status.Encode());
                server.BroadcastDiagnostics(diagnostics.Status().Encode());
                server.BroadcastIndependent(holdout.Status(world.EnvironmentNumber()).Encode());
            }

            // Coalesce simultaneous requests and limit historical traffic independently of snapshots.
            if (now - lastStatisticsReply >= std::chrono::seconds(2) &&
                statisticsRequested.exchange(false))
            {
                server.BroadcastStatistics(statistics.History());
                server.BroadcastBrains(catalogue);
                lastStatisticsReply = now;
            }

            if (now - lastSnapshot >= SNAPSHOT_INTERVAL)
            {
                if (server.GetClientCount()) server.BroadcastSnapshot(world.CreateSnapshot());
                lastSnapshot = now;
            }

            if (saveRequested.exchange(false) || now - lastSave >= SAVE_INTERVAL)
            {
                world.SaveToJson();
                lastSave = now;
                std::cout << "Autosaved at simulation time "
                          << world.GetSimulationTime() << "s\n";
            }

            if (runAsFastAsPossible)
            {
                // Yield occasionally so Windows and the networking thread remain responsive.
                ++loopCounter;
                if ((loopCounter % 1000u) == 0u)
                    std::this_thread::yield();
            }
            else
            {
                nextRealtimeStep += std::chrono::duration_cast<std::chrono::steady_clock::duration>(
                    std::chrono::duration<float>(FIXED_DELTA)
                );
                std::this_thread::sleep_until(nextRealtimeStep);
            }
        }

        std::cout << "Stopping server...\n";
        world.SaveToJson();
        Ancestry::Collect(selection,world);
        server.Stop();
        std::cout << "Final save complete.\n";
    }
    catch (const std::exception& exception)
    {
        std::cerr << "Fatal server error: " << exception.what() << "\n";
        return 1;
    }

    return 0;
}
