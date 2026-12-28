#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

#include <Eigen/Dense>
#include <nlohmann/json.hpp>

#include "brain.hpp"
#include "parameters.hpp"
#include "world_snapshot.hpp"

class World;

class Neuraling
{
    friend class World;
public:
    Neuraling(World* world, Eigen::Vector2f spawnPosition, const Config& config);
    ~Neuraling();

    void Update(float delta);
    void Kill();

    Brain* GetBrain() { return m_Brain.get(); }
    const Brain* GetBrain() const { return m_Brain.get(); }

    uint32_t GetId() const { return m_Id; }
    float GetFitness() const { return m_Fitness; }
    float GetAge() const { return m_Age; }
    float GetEnergy() const { return m_Energy; }
    float GetHungerLevel() const { return m_HungerLevel; }
    float GetSpeed() const { return m_Speed; }
    float GetHeading() const { return m_Heading; }
    int32_t GetGoodFoodCount() const { return m_GoodFoodCount; }
    int32_t GetBadFoodCount() const { return m_BadFoodCount; }
    bool IsDead() const { return m_Dead; }

    const Eigen::Vector2f& GetPosition() const { return m_Position; }
    const std::array<Eigen::Vector2f, 3>& GetMesh() const { return m_Mesh; }

    NeuralingSnapshot CreateSnapshot() const;

    nlohmann::json SaveToJson() const;
    bool LoadFromJson(const nlohmann::json& json);

private:
    void Think();
    void Move(float delta);
    void TryEat();
    void EvaluateFitness(float delta);
    void UpdateMesh();

private:
    World* m_World = nullptr;
    Config m_Config;

    uint32_t m_Id = 0;

    Eigen::Vector2f m_Position = Eigen::Vector2f::Zero();
    Eigen::Vector2f m_LastPosition = Eigen::Vector2f::Zero();

    float m_Heading = 0.0f;
    float m_Speed = 0.0f;

    std::unique_ptr<Brain> m_Brain;

    float m_Fitness = 0.0f;
    bool m_Dead = false;
    float m_Age = 0.0f;
    float m_Energy = 0.0f;
    float m_HungerLevel = 0.0f;

    int32_t m_BadFoodCount = 0;
    int32_t m_GoodFoodCount = 0;

    std::vector<bool> m_VisitedGrid;
    std::array<Eigen::Vector2f, 3> m_Mesh{};
};
