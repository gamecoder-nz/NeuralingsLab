#pragma once

#include <cstdint>
#include <random>

class RandomGenerator
{
public:
    static RandomGenerator& GetInstance()
    {
        static thread_local RandomGenerator instance;
        return instance;
    }

    void SeedForTrial(uint32_t seed) { m_Engine.seed(seed); }

    float GetRandomFloat(float minimum, float maximum)
    {
        std::uniform_real_distribution<float> distribution(minimum, maximum);
        return distribution(m_Engine);
    }

    int32_t GetRandomInt(int32_t minimum, int32_t maximum)
    {
        std::uniform_int_distribution<int32_t> distribution(minimum, maximum);
        return distribution(m_Engine);
    }

private:
    RandomGenerator() : m_Engine(std::random_device{}()) {}
    std::mt19937 m_Engine;
};
