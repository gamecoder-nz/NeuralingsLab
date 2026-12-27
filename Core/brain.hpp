#pragma once

#include <cstdint>
#include <Eigen/Dense>
#include <nlohmann/json.hpp>

#include "parameters.hpp"

class Brain
{
    friend class TrialRunner;
public:
    Brain(int32_t inputSize, int32_t hiddenSize, int32_t outputSize, const Config& config);

    void Forward(const Eigen::VectorXf& input);
    void Breed(const Brain* parentA, const Brain* parentB);

    const Eigen::VectorXf& GetInput() const { return m_Input; }
    const Eigen::VectorXf& GetOutput() const { return m_Output; }

    nlohmann::json SaveToJson() const;
    bool LoadFromJson(const nlohmann::json& json);

private:
    Config m_Config;

    Eigen::MatrixXf m_W1;
    Eigen::VectorXf m_B1;
    Eigen::MatrixXf m_W2;
    Eigen::VectorXf m_B2;

    Eigen::VectorXf m_Input;
    Eigen::VectorXf m_Output;
};
