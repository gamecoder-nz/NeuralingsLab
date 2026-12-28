#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include <Eigen/Dense>

#include "parameters.hpp"
#include "world_snapshot.hpp"

class Neuraling;

struct Food
{
    bool Eaten = false;
    Eigen::Vector2f Position = Eigen::Vector2f::Zero();
};

class World
{
    friend class TrialRunner;
public:
    explicit World(const Config& config);
    ~World(); // Defined in world.cpp, where Neuraling is a complete type.

    void CreateWorld(bool safeStarts = true);
    bool ClearRunway(const Eigen::Vector2f& position, float heading) const;
    float RunwayLength() const;
    void Update(float delta);
    void RotateEnvironment();
    uint64_t EnvironmentNumber() const { return m_EnvironmentNumber; }
    double EnvironmentAge() const { return m_SimulationTime - m_EnvironmentStart; }

    uint32_t GetNextId() { return m_NextNeuralingId++; }

    void SaveToJson(const char* filename = "neuralings_save.json") const;
    bool LoadFromJson(const char* filename = "neuralings_save.json");

    void DropFood();

    Food* GetClosestActiveFood(const Eigen::Vector2f& position);
    Food* GetClosestVisibleActiveFood(
        const Eigen::Vector2f& position,
        float heading,
        float maxDistance,
        float halfFov
    );

    Eigen::Vector2f GetWrappedDelta(
        const Eigen::Vector2f& target,
        const Eigen::Vector2f& source
    ) const;

    bool IsSolid(const Eigen::Vector2f& position) const;

    float RayCastToObstacle(
        const Eigen::Vector2f& startPosition,
        float angle,
        float maxDistance
    ) const;

    WorldSnapshot CreateSnapshot() const;

    template<class Visitor>
    void VisitNeuralings(Visitor&& visit) const
    {
        for (const auto& ptr : m_Neuralings)
            visit(static_cast<const Neuraling&>(*ptr));
    }

    const Config& GetConfig() const { return m_Config; }
    double GetSimulationTime() const { return m_SimulationTime; }

private:
    std::vector<Neuraling*> GetRankedLivingNeuralings(const Neuraling* excluded) const;
    void BreedReplacement(Neuraling* neuralingToReplace);

    void GenerateTerrain();
    void PrepareSpawn(Neuraling& agent) const;
    void DropFoodPellet();
    bool IsSpawnAreaClear(const Eigen::Vector2f& position, float radius) const;
    Eigen::Vector2f GetValidNeuralingSpawnPosition();
    Eigen::Vector2f GetValidFoodSpawnPosition();

private:
    Config m_Config;

    float m_StepElapsedTime = 0.0f;
    double m_SimulationTime = 0.0;
    double m_EnvironmentStart = 0.0;
    uint64_t m_EnvironmentNumber = 0;
    uint64_t m_Tick = 0;
    uint64_t m_Replacements = 0;

    uint32_t m_NextNeuralingId = 0;

    int32_t m_GridWidth = 0;
    int32_t m_GridHeight = 0;

    std::vector<bool> m_SolidGrid;
    std::vector<std::unique_ptr<Neuraling>> m_Neuralings;
    std::vector<Food> m_Food;
};
