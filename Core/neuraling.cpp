#include "neuraling.hpp"

#include "random.hpp"
#include "world.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace
{
    constexpr int32_t INPUTS = 13;

    constexpr std::array<float, 7> VIEW_ANGLES =
    {
        -90.0f * std::numbers::pi_v<float> / 180.0f,
        -60.0f * std::numbers::pi_v<float> / 180.0f,
        -30.0f * std::numbers::pi_v<float> / 180.0f,
          0.0f,
         30.0f * std::numbers::pi_v<float> / 180.0f,
         60.0f * std::numbers::pi_v<float> / 180.0f,
         90.0f * std::numbers::pi_v<float> / 180.0f
    };

    float WrapAngle(float angle)
    {
        angle = std::fmod(angle, 2.0f * std::numbers::pi_v<float>);
        if (angle < 0.0f)
            angle += 2.0f * std::numbers::pi_v<float>;
        return angle;
    }

    float WrapCoordinate(float value, float dimension)
    {
        value = std::fmod(value, dimension);
        if (value < 0.0f)
            value += dimension;
        return value;
    }
}

Neuraling::Neuraling(
    World* world,
    Eigen::Vector2f spawnPosition,
    const Config& config
) :
    m_World(world),
    m_Config(config),
    m_Position(spawnPosition),
    m_LastPosition(spawnPosition),
    m_Speed(config.Neuralings.StartSpeed),
    m_Energy(config.Neuralings.MaxEnergy)
{
    m_Heading = RandomGenerator::GetInstance().GetRandomFloat(
        0.0f,
        2.0f * std::numbers::pi_v<float>
    );

    m_Brain = std::make_unique<Brain>(INPUTS, INPUTS + 4, 3, config);

    const int32_t gridWidth = static_cast<int32_t>(
        std::ceil(config.World.Dimensions.x() / static_cast<float>(config.World.CellSize))
    );

    const int32_t gridHeight = static_cast<int32_t>(
        std::ceil(config.World.Dimensions.y() / static_cast<float>(config.World.CellSize))
    );

    m_VisitedGrid.assign(
        static_cast<std::size_t>(gridWidth) * static_cast<std::size_t>(gridHeight),
        false
    );

    m_Id = world->GetNextId();
    UpdateMesh();
}

Neuraling::~Neuraling() = default;

void Neuraling::Update(float delta)
{
    if (m_Dead || delta <= 0.0f)
        return;

    m_Age += delta;

    const float metabolicCost =
        m_Config.Neuralings.BaseMetabolicRate +
        std::abs(m_Speed) * m_Config.Neuralings.SprintEnergyCost;

    m_Energy = std::max(0.0f, m_Energy - metabolicCost * delta);

    if (m_Energy <= 0.0f)
    {
        Kill();
        return;
    }

    Think();
    Move(delta);
    TryEat();
    EvaluateFitness(delta);
    UpdateMesh();
}

void Neuraling::Think()
{
    Eigen::VectorXf input = Eigen::VectorXf::Zero(INPUTS);

    m_HungerLevel = 1.0f - m_Energy / m_Config.Neuralings.MaxEnergy;
    m_HungerLevel = std::clamp(m_HungerLevel, 0.0f, 1.0f);

    // Preserve the forward input exactly. Full reverse is -0.30 at -60/200.
    input[2] = std::clamp(
        m_Speed / m_Config.Neuralings.MaxSpeed,
        -1.0f,
        1.0f
    );
    input[3] = m_HungerLevel;

    if (m_HungerLevel > m_Config.Simulation.HungerThreshold)
    {
        constexpr float maxFov = std::numbers::pi_v<float> / 2.0f;

        Food* visibleFood = m_World->GetClosestVisibleActiveFood(
            m_Position,
            m_Heading,
            m_Config.Neuralings.Sight,
            maxFov
        );

        if (visibleFood != nullptr)
        {
            const Eigen::Vector2f toFood =
                m_World->GetWrappedDelta(visibleFood->Position, m_Position);

            const float distance = toFood.norm();
            const float globalAngleToFood = std::atan2(toFood.y(), toFood.x());
            const float relativeAngle = std::remainder(
                globalAngleToFood - m_Heading,
                2.0f * std::numbers::pi_v<float>
            );

            input[0] = std::clamp(
                1.0f - distance / m_Config.Neuralings.Sight,
                0.0f,
                1.0f
            );

            input[1] = std::clamp(relativeAngle / maxFov, -1.0f, 1.0f);
        }
    }

    for (std::size_t index = 0; index < VIEW_ANGLES.size(); ++index)
    {
        const float distance = m_World->RayCastToObstacle(
            m_Position,
            m_Heading + VIEW_ANGLES[index],
            m_Config.Neuralings.Sight
        );

        input[4 + static_cast<int32_t>(index)] = std::clamp(
            1.0f - distance / m_Config.Neuralings.Sight,
            0.0f,
            1.0f
        );
    }

    // Inputs 11 and 12 are intentionally reserved for future predator sensing.
    // They remain zero while predators are removed, preserving the 13-input brain layout.
    input[11] = 0.0f;
    input[12] = 0.0f;

    m_Brain->Forward(input);
}

void Neuraling::Move(float delta)
{
    m_LastPosition = m_Position;

    const Eigen::VectorXf& output = m_Brain->GetOutput();
    if (output.size() < 2)
        return;

    m_Heading += output[0] * m_Config.Neuralings.TurningForce * delta;
    m_Speed += output[1] * m_Config.Neuralings.Acceleration * delta;

    m_Speed = std::clamp(
        m_Speed,
        m_Config.Neuralings.MinSpeed,
        m_Config.Neuralings.MaxSpeed
    );

    m_Heading = WrapAngle(m_Heading);

    m_Position.x() += std::cos(m_Heading) * m_Speed * delta;
    m_Position.y() += std::sin(m_Heading) * m_Speed * delta;

    m_Position.x() = WrapCoordinate(m_Position.x(), m_Config.World.Dimensions.x());
    m_Position.y() = WrapCoordinate(m_Position.y(), m_Config.World.Dimensions.y());
}

void Neuraling::TryEat()
{
    const Eigen::VectorXf& output = m_Brain->GetOutput();
    if (output.size() < 3 || output[2] <= 0.5f)
        return;

    Food* closestFood = m_World->GetClosestActiveFood(m_Position);
    if (closestFood == nullptr || closestFood->Eaten)
        return;

    const float distance = m_World
        ->GetWrappedDelta(closestFood->Position, m_Position)
        .norm();

    if (distance >= m_Config.Neuralings.MaxEatingDistance ||
        m_Speed < 0.0f ||
        m_Speed >= m_Config.Neuralings.MaxEatingSpeed)
    {
        return;
    }

    closestFood->Eaten = true;

    if (m_HungerLevel > m_Config.Simulation.HungerThreshold)
    {
        m_Fitness += m_Config.Simulation.FoodBonus;
        m_Energy = std::min(
            m_Config.Neuralings.MaxEnergy,
            m_Energy + m_Config.Simulation.FoodEnergyBonus
        );
        ++m_GoodFoodCount;
    }
    else
    {
        m_Fitness -= m_Config.Simulation.FoodBonus;
        ++m_BadFoodCount;
    }
}

void Neuraling::EvaluateFitness(float delta)
{
    const int32_t gridWidth = static_cast<int32_t>(
        std::ceil(
            m_Config.World.Dimensions.x() /
            static_cast<float>(m_Config.World.CellSize)
        )
    );

    const int32_t gridX = static_cast<int32_t>(
        std::floor(m_Position.x() / static_cast<float>(m_Config.World.CellSize))
    );

    const int32_t gridY = static_cast<int32_t>(
        std::floor(m_Position.y() / static_cast<float>(m_Config.World.CellSize))
    );

    const int32_t index = gridY * gridWidth + gridX;

    if (m_Speed > 0.0f &&
        index >= 0 &&
        index < static_cast<int32_t>(m_VisitedGrid.size()) &&
        !m_VisitedGrid[static_cast<std::size_t>(index)])
    {
        m_VisitedGrid[static_cast<std::size_t>(index)] = true;
        m_Fitness += m_Config.Simulation.NewVisitedCellBonus;
    }

    const Eigen::VectorXf& output = m_Brain->GetOutput();
    if (output.size() >= 1)
    {
        m_Fitness -=
            std::abs(output[0]) *
            m_Config.Simulation.SteeringPenalty *
            delta;
    }

    if (std::abs(m_Speed) < 10.0f)
        m_Fitness -= m_Config.Simulation.SlowPenalty * delta;
    else
        m_Fitness += m_Config.Simulation.UpdateFitnessBonus * delta;
}

void Neuraling::UpdateMesh()
{
    static const std::array<Eigen::Vector2f, 3> localShape =
    {
        Eigen::Vector2f(5.0f, 0.0f),
        Eigen::Vector2f(-5.0f, 3.0f),
        Eigen::Vector2f(-5.0f, -3.0f)
    };

    const float c = std::cos(m_Heading);
    const float s = std::sin(m_Heading);

    for (std::size_t i = 0; i < localShape.size(); ++i)
    {
        const float rx = localShape[i].x() * c - localShape[i].y() * s;
        const float ry = localShape[i].x() * s + localShape[i].y() * c;

        m_Mesh[i] = Eigen::Vector2f(m_Position.x() + rx, m_Position.y() + ry);
    }
}

void Neuraling::Kill()
{
    if (m_Dead)
        return;

    m_Dead = true;
    m_Fitness -= m_Config.Simulation.DeathPenalty;
}

NeuralingSnapshot Neuraling::CreateSnapshot() const
{
    NeuralingSnapshot snapshot;
    snapshot.Id = m_Id;
    snapshot.X = m_Position.x();
    snapshot.Y = m_Position.y();
    snapshot.Heading = m_Heading;
    snapshot.Speed = m_Speed;
    snapshot.Fitness = m_Fitness;
    snapshot.Age = m_Age;
    snapshot.Energy = m_Energy;
    snapshot.Hunger = m_HungerLevel;
    snapshot.GoodFoodCount = m_GoodFoodCount;
    snapshot.BadFoodCount = m_BadFoodCount;

    const Eigen::VectorXf& input = m_Brain->GetInput();
    for (int32_t i = 0; i < std::min<int32_t>(13, static_cast<int32_t>(input.size())); ++i)
        snapshot.Inputs[static_cast<std::size_t>(i)] = input[i];

    const Eigen::VectorXf& output = m_Brain->GetOutput();
    for (int32_t i = 0; i < std::min<int32_t>(3, static_cast<int32_t>(output.size())); ++i)
        snapshot.Outputs[static_cast<std::size_t>(i)] = output[i];

    return snapshot;
}

nlohmann::json Neuraling::SaveToJson() const
{
    return {
        {"id", m_Id},
        {"x", m_Position.x()},
        {"y", m_Position.y()},
        {"heading", m_Heading},
        {"speed", m_Speed},
        {"fitness", m_Fitness},
        {"age", m_Age},
        {"energy", m_Energy},
        {"good_food", m_GoodFoodCount},
        {"bad_food", m_BadFoodCount},
        {"brain", m_Brain->SaveToJson()}
    };
}

bool Neuraling::LoadFromJson(const nlohmann::json& json)
{
    try
    {
        m_Id = json.at("id").get<uint32_t>();
        m_Position.x() = json.at("x").get<float>();
        m_Position.y() = json.at("y").get<float>();
        m_Heading = json.at("heading").get<float>();
        m_Speed = json.at("speed").get<float>();
        m_Fitness = json.at("fitness").get<float>();
        m_Age = json.at("age").get<float>();
        m_Energy = json.at("energy").get<float>();
        m_GoodFoodCount = json.value("good_food", 0);
        m_BadFoodCount = json.value("bad_food", 0);
        m_Dead = false;

        if (!m_Brain->LoadFromJson(json.at("brain")))
            return false;

        UpdateMesh();
        return true;
    }
    catch (const nlohmann::json::exception&)
    {
        return false;
    }
}
