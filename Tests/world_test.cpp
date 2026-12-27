// Intentionally include only world.hpp, not neuraling.hpp, to exercise the destructor fix.
#include "world.hpp"
#include <cmath>
#include <filesystem>
#include <iostream>

int main()
{
    Config config;
    World world(config);
    world.CreateWorld();
    for (int i = 0; i < 120; ++i)
        world.Update(1.0f / 60.0f);
    const auto snapshot = world.CreateSnapshot();
    if (snapshot.Neuralings.size() != static_cast<std::size_t>(config.Simulation.Population) ||
        snapshot.Tick != 120 ||
        std::abs(snapshot.SimulationTime - 2.0) > 0.01 ||
        snapshot.Width != config.World.Dimensions.x())
        return 1;

    const char* save = "world_smoke_test_save.json";
    world.SaveToJson(save);
    World restored(config);
    restored.CreateWorld();
    const bool loaded = restored.LoadFromJson(save);
    std::filesystem::remove(save);
    if (!loaded || restored.CreateSnapshot().Neuralings.size() != snapshot.Neuralings.size())
        return 2;
    std::cout << "World update, out-of-line destructor and save/load: PASS\n";
    return 0;
}
