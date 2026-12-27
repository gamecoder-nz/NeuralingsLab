#pragma once

#include <array>
#include <cstdint>
#include <vector>

struct NeuralingSnapshot
{
    uint32_t Id = 0;
    float X = 0.0f;
    float Y = 0.0f;
    float Heading = 0.0f;
    float Speed = 0.0f;
    float Fitness = 0.0f;
    float Age = 0.0f;
    float Energy = 0.0f;
    float Hunger = 0.0f;
    int32_t GoodFoodCount = 0;
    int32_t BadFoodCount = 0;
    std::array<float, 13> Inputs{};
    std::array<float, 3> Outputs{};
};

struct FoodSnapshot
{
    float X = 0.0f;
    float Y = 0.0f;
};

struct WorldSnapshot
{
    uint64_t Tick = 0;
    double SimulationTime = 0.0;

    float Width = 0.0f;
    float Height = 0.0f;
    int32_t CellSize = 0;
    int32_t GridWidth = 0;
    int32_t GridHeight = 0;

    uint64_t Replacements = 0;

    std::vector<uint8_t> SolidGrid;
    std::vector<NeuralingSnapshot> Neuralings;
    std::vector<FoodSnapshot> Food;
};
