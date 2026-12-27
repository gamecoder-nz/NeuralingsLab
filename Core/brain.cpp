#include "brain.hpp"
#include "random.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <limits>
#include <numbers>
#include <stdexcept>

namespace
{
    float SampleNormal(float standardDeviation)
    {
        // Box-Muller transform using the project's shared RNG.
        auto& rng = RandomGenerator::GetInstance();

        const float u1 = std::max(
            rng.GetRandomFloat(0.0f, 1.0f),
            std::numeric_limits<float>::min()
        );
        const float u2 = rng.GetRandomFloat(0.0f, 1.0f);

        const float z =
            std::sqrt(-2.0f * std::log(u1)) *
            std::cos(2.0f * std::numbers::pi_v<float> * u2);

        return z * standardDeviation;
    }
}

Brain::Brain(
    int32_t inputSize,
    int32_t hiddenSize,
    int32_t outputSize,
    const Config& config
) :
    m_Config(config),
    m_Input(Eigen::VectorXf::Zero(inputSize)),
    m_Output(Eigen::VectorXf::Zero(outputSize))
{
    if (inputSize <= 0 || hiddenSize <= 0 || outputSize <= 0)
    {
        throw std::invalid_argument("Brain layer sizes must be positive.");
    }

    // Scaled initialization reduces immediate tanh saturation.
    const float inputScale =
        std::sqrt(1.0f / static_cast<float>(inputSize));

    const float hiddenScale =
        std::sqrt(1.0f / static_cast<float>(hiddenSize));

    // Keep weight initialization independent of the world seed and other threads.
    static thread_local std::mt19937 engine(std::random_device{}());
    auto randomWeight=[](){return std::uniform_real_distribution<float>(-1,1)(engine);};
    m_W1 = Eigen::MatrixXf::NullaryExpr(hiddenSize,inputSize,randomWeight)*inputScale;
    m_W2 = Eigen::MatrixXf::NullaryExpr(outputSize,hiddenSize,randomWeight)*hiddenScale;
    m_B1 = Eigen::VectorXf::NullaryExpr(hiddenSize,randomWeight)*0.1f;
    m_B2 = Eigen::VectorXf::NullaryExpr(outputSize,randomWeight)*0.1f;
}

void Brain::Forward(const Eigen::VectorXf& input)
{
    if (input.size() != m_W1.cols())
    {
        throw std::invalid_argument("Brain input size does not match network input layer.");
    }

    m_Input = input;

    const Eigen::VectorXf hidden =
        (m_W1 * input + m_B1).array().tanh().matrix();

    m_Output =
        (m_W2 * hidden + m_B2).array().tanh().matrix();
}

void Brain::Breed(const Brain* parentA, const Brain* parentB)
{
    if (parentA == nullptr || parentB == nullptr)
    {
        throw std::invalid_argument("Brain::Breed requires two valid parents.");
    }

    const bool matchingParents =
        parentA->m_W1.rows() == parentB->m_W1.rows() &&
        parentA->m_W1.cols() == parentB->m_W1.cols() &&
        parentA->m_W2.rows() == parentB->m_W2.rows() &&
        parentA->m_W2.cols() == parentB->m_W2.cols() &&
        parentA->m_B1.size() == parentB->m_B1.size() &&
        parentA->m_B2.size() == parentB->m_B2.size();

    const bool matchingChild =
        m_W1.rows() == parentA->m_W1.rows() &&
        m_W1.cols() == parentA->m_W1.cols() &&
        m_W2.rows() == parentA->m_W2.rows() &&
        m_W2.cols() == parentA->m_W2.cols() &&
        m_B1.size() == parentA->m_B1.size() &&
        m_B2.size() == parentA->m_B2.size();

    if (!matchingParents || !matchingChild)
    {
        throw std::invalid_argument("Cannot breed brains with different architectures.");
    }

    auto& rng = RandomGenerator::GetInstance();

    auto uniformCross = [&rng](float a, float b)
    {
        return rng.GetRandomFloat(0.0f, 1.0f) < 0.5f ? a : b;
    };

    m_W1 = parentA->m_W1.binaryExpr(parentB->m_W1, uniformCross);
    m_W2 = parentA->m_W2.binaryExpr(parentB->m_W2, uniformCross);
    m_B1 = parentA->m_B1.binaryExpr(parentB->m_B1, uniformCross);
    m_B2 = parentA->m_B2.binaryExpr(parentB->m_B2, uniformCross);

    const float mutationRate = std::clamp(
        m_Config.Simulation.MutationRate,
        0.0f,
        1.0f
    );

    const float mutationScale = std::max(
        0.0f,
        m_Config.Simulation.MutationScale
    );

    constexpr float maxParameterMagnitude = 5.0f;

    auto mutate = [&](float value)
    {
        if (rng.GetRandomFloat(0.0f, 1.0f) < mutationRate)
        {
            value += SampleNormal(mutationScale);
        }

        return std::clamp(
            value,
            -maxParameterMagnitude,
            maxParameterMagnitude
        );
    };

    m_W1 = m_W1.unaryExpr(mutate);
    m_W2 = m_W2.unaryExpr(mutate);
    m_B1 = m_B1.unaryExpr(mutate);
    m_B2 = m_B2.unaryExpr(mutate);
}

nlohmann::json Brain::SaveToJson() const
{
    nlohmann::json json;

    json["input_size"] = m_W1.cols();
    json["hidden_size"] = m_W1.rows();
    json["output_size"] = m_W2.rows();
    json["storage_order"] = "eigen_native";

    json["W1"] = std::vector<float>(
        m_W1.data(),
        m_W1.data() + m_W1.size()
    );

    json["B1"] = std::vector<float>(
        m_B1.data(),
        m_B1.data() + m_B1.size()
    );

    json["W2"] = std::vector<float>(
        m_W2.data(),
        m_W2.data() + m_W2.size()
    );

    json["B2"] = std::vector<float>(
        m_B2.data(),
        m_B2.data() + m_B2.size()
    );

    return json;
}

bool Brain::LoadFromJson(const nlohmann::json& json)
{
    try
    {
        const int32_t inputSize =
            json.at("input_size").get<int32_t>();

        const int32_t hiddenSize =
            json.at("hidden_size").get<int32_t>();

        const int32_t outputSize =
            json.at("output_size").get<int32_t>();

        // This simulation does not evolve topology, so reject incompatible saves.
        if (inputSize != m_W1.cols() ||
            hiddenSize != m_W1.rows() ||
            outputSize != m_W2.rows())
        {
            return false;
        }

        const auto w1Data =
            json.at("W1").get<std::vector<float>>();

        const auto b1Data =
            json.at("B1").get<std::vector<float>>();

        const auto w2Data =
            json.at("W2").get<std::vector<float>>();

        const auto b2Data =
            json.at("B2").get<std::vector<float>>();

        if (w1Data.size() != static_cast<std::size_t>(m_W1.size()) ||
            b1Data.size() != static_cast<std::size_t>(m_B1.size()) ||
            w2Data.size() != static_cast<std::size_t>(m_W2.size()) ||
            b2Data.size() != static_cast<std::size_t>(m_B2.size()))
        {
            return false;
        }

        std::copy(w1Data.begin(), w1Data.end(), m_W1.data());
        std::copy(b1Data.begin(), b1Data.end(), m_B1.data());
        std::copy(w2Data.begin(), w2Data.end(), m_W2.data());
        std::copy(b2Data.begin(), b2Data.end(), m_B2.data());

        return true;
    }
    catch (const nlohmann::json::exception&)
    {
        return false;
    }
}
