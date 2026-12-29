#pragma once
#include "selection.hpp"
#include "../Core/world.hpp"
#include "../Core/neuraling.hpp"

namespace Ancestry {
inline void Collect(Lab::Selector& library, const World& world) {
    if(!library.Begin(world.EnvironmentNumber(),world.GetSimulationTime())) return;
    const auto& p = world.GetConfig().Neuralings;
    world.VisitNeuralings([&](const Neuraling& n) {
        BrainGenome b;
        b.info = {0, n.GetId(), world.GetSimulationTime(), n.GetAge(),
                  n.GetFitness(), n.GetGoodFoodCount(), n.GetBadFoodCount()};
        if (!library.Eligible(b.info,n.IsDead())) return;
        b.body = {p.Sight,p.StartSpeed,p.Acceleration,p.TurningForce,p.MinSpeed,
                  p.MaxSpeed,p.MaxEnergy,p.BaseMetabolicRate,p.SprintEnergyCost,
                  p.MaxEatingSpeed,p.MaxEatingDistance,world.GetConfig().Simulation.HungerThreshold};
        const auto json = n.GetBrain()->SaveToJson();
        if (json.at("input_size")!=13 || json.at("hidden_size")!=17 ||
            json.at("output_size")!=3) {library.Invalid(); return;}
        size_t offset = 0;
        for (auto key : {"W1","B1","W2","B2"}) {
            for (const auto& x : json.at(key)) {
                if (offset>=b.genes.size() || !x.is_number()) {library.Invalid(); return;}
                b.genes[offset++] = x.get<float>();
            }
        }
        if (offset==b.genes.size()) library.Observe(b);
        else library.Invalid();
    });
    library.SaveScan();
}

// For use in isolated trials. Does not change a live Neuraling.
inline bool RestoreBrain(const BrainGenome& genome, Brain& target) {
    if (!genome.Valid()) return false;
    auto start = genome.genes.begin();
    auto slice = [&](int offset,int length) {
        return std::vector<float>(start+offset,start+offset+length);
    };
    return target.LoadFromJson(nlohmann::json{
        {"input_size",13},{"hidden_size",17},{"output_size",3},
        {"storage_order","eigen_native"},{"W1",slice(0,221)},{"B1",slice(221,17)},
        {"W2",slice(238,51)},{"B2",slice(289,3)}});
}
}
