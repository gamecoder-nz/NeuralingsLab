#include "../Core/world.hpp"
#include "../Core/neuraling.hpp"
#include "../Core/random.hpp"
#include "../Core/training_parameters.hpp"
#include <iostream>
#include <cmath>
#include <algorithm>
#include <stdexcept>

static void require(bool good) { if(!good) throw std::runtime_error("Spawn audit failed"); }

// Independent 60 Hz replay of the movement and vertex collision rules.
// Return first collision tick, or zero if this control reaches rest safely.
static int drive(const World& w,const Neuraling& n,int delay,float steering) {
    constexpr float dt=1.f/60;
    auto p=n.GetPosition();
    auto h=n.GetHeading(),v=n.GetSpeed();
    auto& cfg=w.GetConfig().Neuralings;
    for(int tick=1;tick<=3600;++tick) {
        h+=steering*cfg.TurningForce*dt;
        if(tick>delay) v-=cfg.Acceleration*dt;
        // The safe-start test deliberately brakes to rest without going past zero.
        v=std::clamp(v,0.f,cfg.MaxSpeed);
        Eigen::Vector2f forward(std::cos(h),std::sin(h)),side(-forward.y(),forward.x());
        p+=forward*v*dt;
        if(w.IsSolid(p+5*forward)||w.IsSolid(p-5*forward+3*side)||w.IsSolid(p-5*forward-3*side)) return tick;
        if(!v) return 0;
    }
    throw std::runtime_error("Braking did not reach zero");
}
int main() {
    Config c; c.Simulation.Population=1;
    unsigned changed=0;
    for(unsigned i=0;i<std::max(100u,Training::Trials);++i) {
        auto seed=Training::Seed+i;
        World old(c),safe(c);
        auto& rng=RandomGenerator::GetInstance();
        rng.SeedForTrial(seed); old.CreateWorld(false);
        float x=rng.GetRandomFloat(0,1);
        rng.SeedForTrial(seed); safe.CreateWorld();
        require(x==rng.GetRandomFloat(0,1));
        auto a=old.CreateSnapshot(),b=safe.CreateSnapshot();
        require(a.SolidGrid==b.SolidGrid&&a.Food.size()==b.Food.size());
        for(size_t k=0;k<a.Food.size();++k)
            require(a.Food[k].X==b.Food[k].X && a.Food[k].Y==b.Food[k].Y);
        old.VisitNeuralings([&](const Neuraling& before){
            bool clear=old.ClearRunway(before.GetPosition(),before.GetHeading());
            safe.VisitNeuralings([&](const Neuraling& after){
                bool same=after.GetHeading()==before.GetHeading()&&after.GetPosition()==before.GetPosition();
                require(same==clear);
                changed+=!same;
                require(safe.ClearRunway(after.GetPosition(),after.GetHeading()));
                require(drive(safe,after,9,0)==0);
                if(i<Training::Trials) {
                    int escapes=0;
                    for(int k=-10;k<=10;++k) escapes+=drive(old,before,0,k*.1f)==0;
                    std::cout<<seed<<" changed="<<!same<<" old heading="<<before.GetHeading()
                        <<" new heading="<<after.GetHeading()<<" original delayed brake hit tick="
                        <<drive(old,before,9,0)<<" immediate braking controls reaching rest="<<escapes<<"/21\n";
                }
            });
        });
    }
    std::cout<<"Starts changed: "<<changed<<". All new starts passed delayed braking. Terrain, food and RNG match.\n";
}
