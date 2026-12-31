#include "world.hpp"

#include "neuraling.hpp"
#include "random.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <filesystem>
#include <limits>
#include <numbers>
#include <stdexcept>

#include <nlohmann/json.hpp>

namespace
{
    float WrapCoordinate(float value, float dimension)
    {
        value = std::fmod(value, dimension);
        if (value < 0.0f)
            value += dimension;
        return value;
    }
}

World::World(const Config& config) : m_Config(config)
{
}

World::~World() = default;

void World::GenerateTerrain()
{
    m_GridWidth = static_cast<int32_t>(
        std::ceil(
            m_Config.World.Dimensions.x() /
            static_cast<float>(m_Config.World.CellSize)
        )
    );

    m_GridHeight = static_cast<int32_t>(
        std::ceil(
            m_Config.World.Dimensions.y() /
            static_cast<float>(m_Config.World.CellSize)
        )
    );

    m_SolidGrid.assign(
        static_cast<std::size_t>(m_GridWidth) * static_cast<std::size_t>(m_GridHeight),
        false
    );

    auto& rng = RandomGenerator::GetInstance();

    for (int32_t y = 0; y < m_GridHeight; ++y)
    {
        for (int32_t x = 0; x < m_GridWidth; ++x)
        {
            const bool inCentreSafeZone =
                x >= m_GridWidth / 2 - 4 &&
                x <= m_GridWidth / 2 + 4 &&
                y >= m_GridHeight / 2 - 4 &&
                y <= m_GridHeight / 2 + 4;

            if (!inCentreSafeZone &&
                rng.GetRandomFloat(0.0f, 1.0f) < m_Config.World.ObstacleChance)
            {
                m_SolidGrid[
                    static_cast<std::size_t>(y) * static_cast<std::size_t>(m_GridWidth) +
                    static_cast<std::size_t>(x)
                ] = true;
            }
        }
    }

}

// A clear straight braking path is a feasible escape, not forced control.
// The default body can coast for nine ticks, then brake to rest.
float World::RunwayLength() const
{
    const auto& p = m_Config.Neuralings;
    if (!std::isfinite(p.StartSpeed) || !std::isfinite(p.MinSpeed) || !std::isfinite(p.MaxSpeed) ||
        p.MinSpeed>p.MaxSpeed || p.StartSpeed<0 || p.StartSpeed>p.MaxSpeed || !std::isfinite(p.Acceleration))
        throw std::runtime_error("Invalid start speed or acceleration.");
    const float v = p.StartSpeed;
    if (!std::isfinite(v) || v < 0 || p.MinSpeed > 0 || !(p.Acceleration > 0))
        throw std::runtime_error("Safe starts require forward speed, braking and a minimum speed at or below zero.");
    return 0.15f*v + v*v/(2*p.Acceleration);
}

bool World::ClearRunway(const Eigen::Vector2f& start, float heading) const
{
    // Swept segment against obstacle rectangles expanded by 6 (furthest
    // vertex is sqrt(34)). Include wrapped copies and clipped edge cells.
    const float length = RunwayLength();
    const Eigen::Vector2f delta(std::cos(heading)*length,std::sin(heading)*length);
    const auto& dims = m_Config.World.Dimensions;
    const float cell = float(m_Config.World.CellSize);
    if (!std::isfinite(length) || length+6.01f >= dims.minCoeff() || dims.minCoeff() <= 12)
        throw std::runtime_error("Spawn runway exceeds supported world size.");
    for (int y=0; y<m_GridHeight; ++y) {
        for (int x=0; x<m_GridWidth; ++x) {
            if (!m_SolidGrid[y*m_GridWidth+x]) continue;
            for(int oy=-1; oy<=1; ++oy) for(int ox=-1; ox<=1; ++ox) {
                float first=0, last=1;
                for(int a=0; a<2; ++a) {
                    float edge=(a?y:x)*cell;
                    float offset=(a?oy:ox)*dims[a]-start[a];
                    float lo=edge+offset-6.001f;
                    float hi=std::min(edge+cell,dims[a])+offset+6.001f;
                    if (std::abs(delta[a])<1e-6f) {
                        if (lo>0 || hi<0) { first=2; break; }
                    } else {
                        float u=lo/delta[a], v=hi/delta[a];
                        first=std::max(first,std::min(u,v));
                        last=std::min(last,std::max(u,v));
                        if(first>last) break;
                    }
                }
                if(first<=last) return false;
            }
        }
    }
    return true;
}

void World::PrepareSpawn(Neuraling& agent) const
{
    // Try the original heading first. No extra RNG draws, even on fallback.
    auto tryPoint=[&](Eigen::Vector2f point) {
        constexpr float turn=2*std::numbers::pi_v<float>;
        for(int i=0;i<32;++i) {
            int step=(i%2 ? 1 : -1)*((i+1)/2);
            float h=agent.m_Heading+turn*step/32;
            if(h<0) h+=turn;
            if(h>=turn) h-=turn;
            if(!ClearRunway(point,h)) continue;
            agent.m_Position=agent.m_LastPosition=point;
            agent.m_Heading=h;
            agent.UpdateMesh();
            return true;
        }
        return false;
    };
    if(tryPoint(agent.m_Position)) return;
    const float cell=float(m_Config.World.CellSize);
    for(int y=0;y<m_GridHeight;++y) for(int x=0;x<m_GridWidth;++x) {
        Eigen::Vector2f point((x+0.5f)*cell,(y+0.5f)*cell);
        if((point.array()<m_Config.World.Dimensions.array()).all() &&
           IsSpawnAreaClear(point,8) && tryPoint(point)) return;
    }
    throw std::runtime_error("No clear spawn runway in this world.");
}

void World::CreateWorld(bool safeStarts)
{
    GenerateTerrain();
    m_EnvironmentStart = 0;
    m_EnvironmentNumber = 0;
    m_Neuralings.clear();
    m_Neuralings.reserve(m_Config.Simulation.Population);
    m_Food.clear();

    m_NextNeuralingId = 0;
    m_StepElapsedTime = 0.0f;
    m_SimulationTime = 0.0;
    m_Tick = 0;
    m_Replacements = 0;

    for (int32_t i = 0; i < m_Config.Simulation.Population; ++i)
    {
        m_Neuralings.push_back(std::make_unique<Neuraling>(
            this,
            GetValidNeuralingSpawnPosition(),
            m_Config
        ));
        if (safeStarts) PrepareSpawn(*m_Neuralings.back());
    }

    for (int32_t i = 0; i < m_Config.World.FoodAmount; ++i)
        DropFoodPellet();
}

void World::RotateEnvironment()
{
    // Stage terrain and food separately. No breeding or mutation at the boundary.
    World layout(m_Config);
    layout.GenerateTerrain();
    std::vector<std::unique_ptr<Neuraling>> fresh;
    fresh.reserve(m_Neuralings.size());
    for (const auto& old : m_Neuralings)
    {
        auto n = std::make_unique<Neuraling>(
            this, layout.GetValidNeuralingSpawnPosition(), m_Config);
        layout.PrepareSpawn(*n);
        *n->GetBrain() = *old->GetBrain();
        fresh.push_back(std::move(n));
    }
    for (int32_t i = 0; i < m_Config.World.FoodAmount; ++i)
        layout.DropFoodPellet();

    m_SolidGrid.swap(layout.m_SolidGrid);
    m_Food.swap(layout.m_Food);
    m_Neuralings.swap(fresh);
    m_StepElapsedTime = 0;
    m_EnvironmentStart = m_SimulationTime;
    ++m_EnvironmentNumber;
}

void World::Update(float delta)
{
    if (delta <= 0.0f)
        return;

    m_SimulationTime += delta;
    ++m_Tick;

    std::vector<Neuraling*> neuralingsToReplace;
    neuralingsToReplace.reserve(m_Neuralings.size());

    for (auto& neuraling : m_Neuralings)
    {
        neuraling->Update(delta);

        const auto& mesh = neuraling->GetMesh();
        const bool collided = IsSolid(mesh[0]) || IsSolid(mesh[1]) || IsSolid(mesh[2]);

        if (neuraling->IsDead() || neuraling->GetEnergy() <= 0.0f || collided)
        {
            neuraling->Kill();
            neuralingsToReplace.push_back(neuraling.get());
        }
    }

    for (Neuraling* neuraling : neuralingsToReplace)
        BreedReplacement(neuraling);

    m_StepElapsedTime += delta;

    if (m_Config.Simulation.StepTime > 0.0f &&
        m_StepElapsedTime >= m_Config.Simulation.StepTime)
    {
        m_StepElapsedTime = std::fmod(
            m_StepElapsedTime,
            m_Config.Simulation.StepTime
        );

        Neuraling* candidateToReplace = nullptr;

        for (const auto& neuraling : m_Neuralings)
        {
            if (neuraling->GetAge() < m_Config.Simulation.MinAge)
                continue;

            if (candidateToReplace == nullptr ||
                neuraling->GetFitness() < candidateToReplace->GetFitness())
            {
                candidateToReplace = neuraling.get();
            }
        }

        if (candidateToReplace != nullptr)
            BreedReplacement(candidateToReplace);
    }

    const std::size_t eatenCount = static_cast<std::size_t>(
        std::count_if(
            m_Food.begin(),
            m_Food.end(),
            [](const Food& food) { return food.Eaten; }
        )
    );

    std::erase_if(m_Food, [](const Food& food) { return food.Eaten; });

    for (std::size_t i = 0; i < eatenCount; ++i)
        DropFoodPellet();
}

Food* World::GetClosestActiveFood(const Eigen::Vector2f& position)
{
    Food* closest = nullptr;
    float closestDistanceSquared = std::numeric_limits<float>::max();

    for (Food& food : m_Food)
    {
        if (food.Eaten)
            continue;

        const float distanceSquared =
            GetWrappedDelta(food.Position, position).squaredNorm();

        if (distanceSquared < closestDistanceSquared)
        {
            closestDistanceSquared = distanceSquared;
            closest = &food;
        }
    }

    return closest;
}

Food* World::GetClosestVisibleActiveFood(
    const Eigen::Vector2f& position,
    float heading,
    float maxDistance,
    float halfFov
)
{
    Food* closest = nullptr;
    float closestDistance = maxDistance;

    for (Food& food : m_Food)
    {
        if (food.Eaten)
            continue;

        const Eigen::Vector2f delta = GetWrappedDelta(food.Position, position);
        const float distance = delta.norm();

        if (distance <= 0.0f || distance > closestDistance)
            continue;

        const float angle = std::atan2(delta.y(), delta.x());
        const float relativeAngle = std::remainder(
            angle - heading,
            2.0f * std::numbers::pi_v<float>
        );

        if (std::abs(relativeAngle) > halfFov)
            continue;

        closestDistance = distance;
        closest = &food;
    }

    return closest;
}

Eigen::Vector2f World::GetWrappedDelta(
    const Eigen::Vector2f& target,
    const Eigen::Vector2f& source
) const
{
    Eigen::Vector2f delta = target - source;

    const float halfWidth = m_Config.World.Dimensions.x() * 0.5f;
    const float halfHeight = m_Config.World.Dimensions.y() * 0.5f;

    if (delta.x() > halfWidth)
        delta.x() -= m_Config.World.Dimensions.x();
    else if (delta.x() < -halfWidth)
        delta.x() += m_Config.World.Dimensions.x();

    if (delta.y() > halfHeight)
        delta.y() -= m_Config.World.Dimensions.y();
    else if (delta.y() < -halfHeight)
        delta.y() += m_Config.World.Dimensions.y();

    return delta;
}

bool World::IsSolid(const Eigen::Vector2f& position) const
{
    if (m_GridWidth <= 0 || m_GridHeight <= 0)
        return false;

    const float wrappedX = WrapCoordinate(position.x(), m_Config.World.Dimensions.x());
    const float wrappedY = WrapCoordinate(position.y(), m_Config.World.Dimensions.y());

    const int32_t gridX = std::clamp(
        static_cast<int32_t>(wrappedX / static_cast<float>(m_Config.World.CellSize)),
        0,
        m_GridWidth - 1
    );

    const int32_t gridY = std::clamp(
        static_cast<int32_t>(wrappedY / static_cast<float>(m_Config.World.CellSize)),
        0,
        m_GridHeight - 1
    );

    const std::size_t index =
        static_cast<std::size_t>(gridY) * static_cast<std::size_t>(m_GridWidth) +
        static_cast<std::size_t>(gridX);

    return m_SolidGrid[index];
}

float World::RayCastToObstacle(
    const Eigen::Vector2f& startPosition,
    float angle,
    float maxDistance
) const
{
    const Eigen::Vector2f direction(std::cos(angle), std::sin(angle));

    for (float distance = 0.0f; distance <= maxDistance; distance += 1.0f)
    {
        const Eigen::Vector2f point = startPosition + direction * distance;
        if (IsSolid(point))
            return distance;
    }

    return maxDistance;
}

std::vector<Neuraling*> World::GetRankedLivingNeuralings(
    const Neuraling* excluded
) const
{
    std::vector<Neuraling*> ranked;
    ranked.reserve(m_Neuralings.size());

    for (const auto& neuraling : m_Neuralings)
    {
        if (neuraling.get() == excluded || neuraling->IsDead())
            continue;
        ranked.push_back(neuraling.get());
    }

    std::sort(
        ranked.begin(),
        ranked.end(),
        [](const Neuraling* a, const Neuraling* b)
        {
            return a->GetFitness() > b->GetFitness();
        }
    );

    return ranked;
}

void World::BreedReplacement(Neuraling* neuralingToReplace)
{
    if (neuralingToReplace == nullptr)
        return;

    const std::vector<Neuraling*> ranked =
        GetRankedLivingNeuralings(neuralingToReplace);

    const Eigen::Vector2f spawnPosition = GetValidNeuralingSpawnPosition();
    auto child = std::make_unique<Neuraling>(this, spawnPosition, m_Config);

    PrepareSpawn(*child);
    if (ranked.size() >= 2)
    {
        const int32_t tournamentSize = std::clamp(
            m_Config.Simulation.TopParentTournamentSize,
            2,
            static_cast<int32_t>(ranked.size())
        );

        auto& rng = RandomGenerator::GetInstance();

        Neuraling* parentA = ranked[
            static_cast<std::size_t>(rng.GetRandomInt(0, tournamentSize - 1))
        ];

        Neuraling* parentB = ranked[
            static_cast<std::size_t>(rng.GetRandomInt(0, tournamentSize - 1))
        ];

        if (parentA == parentB)
        {
            const std::size_t index =
                (static_cast<std::size_t>(rng.GetRandomInt(0, tournamentSize - 2)) + 1) %
                static_cast<std::size_t>(tournamentSize);
            parentB = ranked[index];
        }

        child->GetBrain()->Breed(parentA->GetBrain(), parentB->GetBrain());
    }

    for (auto& neuraling : m_Neuralings)
    {
        if (neuraling.get() == neuralingToReplace)
        {
            neuraling = std::move(child);
            ++m_Replacements;
            return;
        }
    }
}

void World::DropFood()
{
    DropFoodPellet();
}

void World::DropFoodPellet()
{
    Food food;
    food.Position = GetValidFoodSpawnPosition();
    m_Food.push_back(food);
}

bool World::IsSpawnAreaClear(
    const Eigen::Vector2f& position,
    float radius
) const
{
    constexpr int sampleCount = 16;

    if (IsSolid(position))
        return false;

    for (int i = 0; i < sampleCount; ++i)
    {
        const float angle =
            static_cast<float>(i) / static_cast<float>(sampleCount) *
            2.0f * std::numbers::pi_v<float>;

        const Eigen::Vector2f sample = position + Eigen::Vector2f(
            std::cos(angle) * radius,
            std::sin(angle) * radius
        );

        if (IsSolid(sample))
            return false;
    }

    return true;
}

Eigen::Vector2f World::GetValidNeuralingSpawnPosition()
{
    constexpr int32_t maxAttempts = 1000;
    constexpr float bodyClearance = 8.0f;

    auto& rng = RandomGenerator::GetInstance();

    for (int32_t attempt = 0; attempt < maxAttempts; ++attempt)
    {
        const Eigen::Vector2f candidate(
            rng.GetRandomFloat(0.0f, m_Config.World.Dimensions.x()),
            rng.GetRandomFloat(0.0f, m_Config.World.Dimensions.y())
        );

        if (IsSpawnAreaClear(candidate, bodyClearance))
            return candidate;
    }

    for (int32_t y = 0; y < m_GridHeight; ++y)
    {
        for (int32_t x = 0; x < m_GridWidth; ++x)
        {
            const Eigen::Vector2f candidate(
                (static_cast<float>(x) + 0.5f) * m_Config.World.CellSize,
                (static_cast<float>(y) + 0.5f) * m_Config.World.CellSize
            );

            if (IsSpawnAreaClear(candidate, bodyClearance))
                return candidate;
        }
    }

    throw std::runtime_error("World contains no valid neuraling spawn position.");
}

Eigen::Vector2f World::GetValidFoodSpawnPosition()
{
    constexpr int32_t maxAttempts = 1000;
    constexpr float safetyBuffer = 4.0f;

    auto& rng = RandomGenerator::GetInstance();

    for (int32_t attempt = 0; attempt < maxAttempts; ++attempt)
    {
        const Eigen::Vector2f candidate(
            rng.GetRandomFloat(0.0f, m_Config.World.Dimensions.x()),
            rng.GetRandomFloat(0.0f, m_Config.World.Dimensions.y())
        );

        if (IsSpawnAreaClear(candidate, safetyBuffer))
            return candidate;
    }

    throw std::runtime_error("World contains no valid food spawn position.");
}

WorldSnapshot World::CreateSnapshot() const
{
    WorldSnapshot snapshot;
    snapshot.Tick = m_Tick;
    snapshot.SimulationTime = m_SimulationTime;
    snapshot.Width = m_Config.World.Dimensions.x();
    snapshot.Height = m_Config.World.Dimensions.y();
    snapshot.CellSize = m_Config.World.CellSize;
    snapshot.GridWidth = m_GridWidth;
    snapshot.GridHeight = m_GridHeight;
    snapshot.Replacements = m_Replacements;

    snapshot.SolidGrid.reserve(m_SolidGrid.size());
    for (bool solid : m_SolidGrid)
        snapshot.SolidGrid.push_back(solid ? 1u : 0u);

    snapshot.Neuralings.reserve(m_Neuralings.size());
    for (const auto& neuraling : m_Neuralings)
        snapshot.Neuralings.push_back(neuraling->CreateSnapshot());

    snapshot.Food.reserve(m_Food.size());
    for (const Food& food : m_Food)
    {
        if (!food.Eaten)
            snapshot.Food.push_back({food.Position.x(), food.Position.y()});
    }

    return snapshot;
}

void World::SaveToJson(const char* filename) const
{
    nlohmann::json json;
    json["simulation_time"] = m_SimulationTime;
    json["tick"] = m_Tick;
    json["environment_number"] = m_EnvironmentNumber;
    json["environment_start"] = m_EnvironmentStart;
    json["replacements"] = m_Replacements;
    json["next_id"] = m_NextNeuralingId;

    json["solid_grid"] = nlohmann::json::array();
    for (bool solid : m_SolidGrid)
        json["solid_grid"].push_back(solid);

    json["food"] = nlohmann::json::array();
    for (const Food& food : m_Food)
    {
        if (!food.Eaten)
            json["food"].push_back({food.Position.x(), food.Position.y()});
    }

    json["neuralings"] = nlohmann::json::array();
    for (const auto& neuraling : m_Neuralings)
        json["neuralings"].push_back(neuraling->SaveToJson());

    const std::string tempFilename = std::string(filename) + ".tmp";

    {
        std::ofstream file(tempFilename, std::ios::trunc);
        if (!file)
            throw std::runtime_error("Could not open temporary save file.");
        file.exceptions(std::ios::failbit | std::ios::badbit);
        file << json.dump(2);
        file.close();
    }

    namespace fs = std::filesystem;
    if (fs::exists(filename))
    {
        const std::string backup = std::string(filename) + ".bak";
        fs::copy_file(filename, backup + ".tmp", fs::copy_options::overwrite_existing);
        fs::rename(backup + ".tmp", backup);
    }
    fs::rename(tempFilename, filename);
}

bool World::LoadFromJson(const char* filename)
{
    std::ifstream file(filename);
    if (!file)
        return false;

    try
    {
        nlohmann::json json;
        file >> json;

        const auto& neuralingsJson = json.at("neuralings");
        if (neuralingsJson.size() != static_cast<std::size_t>(m_Config.Simulation.Population))
            return false;

        const auto solidGrid = json.at("solid_grid").get<std::vector<bool>>();
        if (solidGrid.size() != m_SolidGrid.size())
            return false;

        m_SolidGrid = solidGrid;
        m_SimulationTime = json.value("simulation_time", 0.0);
        m_Tick = json.value("tick", uint64_t{0});
        m_EnvironmentNumber = json.value("environment_number", uint64_t{0});
        m_EnvironmentStart = json.value("environment_start", 0.0);
        if (!std::isfinite(m_EnvironmentStart) || m_EnvironmentStart<0 ||
            m_EnvironmentStart>m_SimulationTime) return false;
        m_Replacements = json.value("replacements", uint64_t{0});
        const uint32_t savedNextId = json.value("next_id", uint32_t{0});

        m_Food.clear();
        for (const auto& foodJson : json.at("food"))
        {
            Food food;
            food.Position = Eigen::Vector2f(foodJson.at(0).get<float>(), foodJson.at(1).get<float>());
            m_Food.push_back(food);
        }

        m_Neuralings.clear();
        m_Neuralings.reserve(neuralingsJson.size());

        for (const auto& neuralingJson : neuralingsJson)
        {
            auto neuraling = std::make_unique<Neuraling>(
                this,
                GetValidNeuralingSpawnPosition(),
                m_Config
            );

            if (!neuraling->LoadFromJson(neuralingJson))
                return false;

            m_Neuralings.push_back(std::move(neuraling));
        }

        m_NextNeuralingId = savedNextId;
        return true;
    }
    catch (const nlohmann::json::exception&)
    {
        return false;
    }
}
