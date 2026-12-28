#include "../Core/world.hpp"
#include "../Core/neuraling.hpp"
#include "../Core/random.hpp"
#include <stdexcept>
#include <iostream>
#include <filesystem>
#include <chrono>

static void Check(bool condition) {
    if (!condition) throw std::runtime_error("Rotation invariant failed");
}
int main() {
    Config c;
    c.Simulation.Population = 50;
    c.World.FoodAmount = 30;
    RandomGenerator::GetInstance().SeedForTrial(3412);
    World w(c);
    w.CreateWorld();
    for (int i=0;i<120;++i) w.Update(1.f/60);
    auto previous = w.CreateSnapshot();
    for (unsigned cycle=1;cycle<=5;++cycle) {
        std::vector<Eigen::VectorXf> outputs;
        const Eigen::VectorXf input = Eigen::VectorXf::LinSpaced(13,-1,1);
        w.VisitNeuralings([&](const Neuraling& n){
            Brain copy=*n.GetBrain();
            copy.Forward(input);
            outputs.push_back(copy.GetOutput());
        });
        w.RotateEnvironment();
        auto now=w.CreateSnapshot();
        Check(w.EnvironmentNumber()==cycle && w.EnvironmentAge()==0);
        Check(now.Tick==previous.Tick && now.SimulationTime==previous.SimulationTime);
        Check(now.Replacements==previous.Replacements && now.SolidGrid!=previous.SolidGrid);
        Check(now.Food.size()==30 && now.Neuralings.size()==50);
        Check(now.Food.front().X!=previous.Food.front().X || now.Food.front().Y!=previous.Food.front().Y);
        for(auto& f:now.Food) Check(!w.IsSolid(Eigen::Vector2f(f.X,f.Y)));
        size_t index=0;
        w.VisitNeuralings([&](const Neuraling& n){
            Brain copy=*n.GetBrain();
            copy.Forward(input);
            Check(copy.GetOutput().isApprox(outputs.at(index),0));
            Check(n.GetId()!=previous.Neuralings.at(index++).Id);
            Check(n.GetAge()==0 && n.GetFitness()==0 && n.GetGoodFoodCount()==0 &&
                  n.GetBadFoodCount()==0 && n.GetEnergy()==c.Neuralings.MaxEnergy);
            Check(w.ClearRunway(n.GetPosition(),n.GetHeading()));
            for(auto& p:n.GetMesh()) Check(!w.IsSolid(p));
        });
        for(int i=0;i<60;++i) w.Update(1.f/60);
        previous=w.CreateSnapshot();
    }
#ifndef OMIT_SAVE_TEST
    auto file=std::filesystem::temp_directory_path() /
        ("rotation-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".json");
    w.SaveToJson(file.string().c_str());
    World restored(c);
    restored.CreateWorld();
    Check(restored.LoadFromJson(file.string().c_str()));
    Check(restored.EnvironmentNumber()==5 && restored.EnvironmentAge()==w.EnvironmentAge());
    std::filesystem::remove(file);
#endif
    std::cout<<"Rotation checks passed.\n";
}
