#pragma once

#include <cstdint>
#include <Eigen/Dense>

struct SimulationParameters
{
    int32_t Population = 500;

    float MutationScale = 0.15f;
    float MutationRate = 0.05f;

    float UpdateFitnessBonus = 1.0f;
    float NewVisitedCellBonus = 50.0f;

    float SteeringPenalty = 100.0f;
    float DeathPenalty = 1000.0f;
    float SlowPenalty = 10.0f;

    int32_t TopParentTournamentSize = 20;

    float StepTime = 1.0f;
    float MinAge = 10.0f;

    float FoodBonus = 1000.0f;
    float HungerThreshold = 0.8f;
    float FoodEnergyBonus = 100.0f;
};

struct WorldParameters
{
    Eigen::Vector2f Dimensions = { 1500.0f, 700.0f };
    int32_t CellSize = 20;
    int32_t FoodAmount = 300;
    float ObstacleChance = 0.10f;
};

struct NeuralingsParameters
{
    float Sight = 100.0f;

    float StartSpeed = 100.0f;
    float Acceleration = 400.0f;
    float TurningForce = 6.0f;

    float MinSpeed = -60.0f; // signed speed along the heading
    float MaxSpeed = 200.0f;

    float MaxEnergy = 100.0f;
    float BaseMetabolicRate = 0.5f;
    float SprintEnergyCost = 0.01f;

    float MaxEatingSpeed = 10.0f;
    float MaxEatingDistance = 15.0f;
};

struct Config
{
    SimulationParameters Simulation;
    WorldParameters World;
    NeuralingsParameters Neuralings;
};
