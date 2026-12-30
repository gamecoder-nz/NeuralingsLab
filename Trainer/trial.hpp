#pragma once
#include "../Core/world.hpp"
#include "../Core/neuraling.hpp"
#include "../Core/random.hpp"
#include "../Core/brain_genome.hpp"
#include <algorithm>
#include <stdexcept>

enum class Outcome { Survived, Starvation, Collision };
struct Trial {
    Outcome outcome = Outcome::Survived;
    int ticks = 0, good = 0, bad = 0;
    double Seconds() const { return ticks / 60.0; }
};

class TrialRunner {
public:
    static Config Configuration(const Ancestry::BrainGenome& genome) {
        Config c;
        c.Simulation.Population = 1;
        c.Simulation.MutationRate = 0;
        c.Simulation.StepTime = 0;
        const auto& b = genome.body;
        auto& p = c.Neuralings;
        p.Sight=b[0]; p.StartSpeed=b[1]; p.Acceleration=b[2]; p.TurningForce=b[3];
        p.MinSpeed=b[4]; p.MaxSpeed=b[5]; p.MaxEnergy=b[6]; p.BaseMetabolicRate=b[7];
        p.SprintEnergyCost=b[8]; p.MaxEatingSpeed=b[9]; p.MaxEatingDistance=b[10];
        c.Simulation.HungerThreshold=b[11];
        if (!genome.Valid() || p.Sight<=0 || p.Sight>10000 || p.MaxEnergy<=0 ||
            p.MinSpeed>p.MaxSpeed || p.MaxSpeed<=0 || p.BaseMetabolicRate<0 ||
            p.SprintEnergyCost<0 || b[11]<0 || b[11]>1)
            throw std::runtime_error("Invalid physical settings for candidate");
        return c;
    }

    static Trial Run(const Ancestry::BrainGenome& genome, uint32_t seed, int seconds) {
        return Trace(genome,seed,seconds,[](int,const World&,const Neuraling&){});
    }

    template<class Capture>
    static Trial Trace(const Ancestry::BrainGenome& genome,uint32_t seed,int seconds,Capture capture) {
        RandomGenerator::GetInstance().SeedForTrial(seed);
        Config config = Configuration(genome);
        World world(config);
        world.CreateWorld();
        Neuraling& n = *world.m_Neuralings.at(0);
        Brain& brain = *n.GetBrain();
        // Match the exact Eigen-native layout written by the archive collector.
        if (brain.m_W1.rows()!=17 || brain.m_W1.cols()!=13 ||
            brain.m_W2.rows()!=3 || brain.m_W2.cols()!=17 ||
            brain.m_B1.size()!=17 || brain.m_B2.size()!=3)
            throw std::runtime_error("Expected a 13-17-3 brain");
        const auto* g = genome.genes.data();
        std::copy_n(g,221,brain.m_W1.data());
        std::copy_n(g+221,17,brain.m_B1.data());
        std::copy_n(g+238,51,brain.m_W2.data());
        std::copy_n(g+289,3,brain.m_B2.data());

        // World::Update replaces dead agents. Step just this individual to retain its outcome.
        Trial t;
        constexpr float dt = 1.0f/60.0f;
        while (t.ticks < seconds*60) {
            capture(t.ticks,world,n);
            ++t.ticks;
            n.Update(dt);
            const auto& mesh = n.GetMesh();
            if (n.IsDead() || n.GetEnergy()<=0) {
                t.outcome=Outcome::Starvation;
                break;
            }
            if (world.IsSolid(mesh[0]) || world.IsSolid(mesh[1]) || world.IsSolid(mesh[2])) {
                t.outcome=Outcome::Collision;
                break;
            }
            if (n.GetGoodFoodCount()!=t.good || n.GetBadFoodCount()!=t.bad) {
                std::erase_if(world.m_Food, [](const Food& f){ return f.Eaten; });
                world.DropFood();
                t.good=n.GetGoodFoodCount();
                t.bad=n.GetBadFoodCount();
            }
        }
        t.good=n.GetGoodFoodCount();
        t.bad=n.GetBadFoodCount();
        capture(t.ticks,world,n);
        return t;
    }
};
