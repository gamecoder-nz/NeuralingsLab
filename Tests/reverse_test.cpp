#include "../Server/reverse_run.hpp"
#include "../Trainer/trial.hpp"
#include "../Networking/collision.hpp"
#include "../Core/statistics.hpp"
#include <cassert>
#include <chrono>
#include <fstream>
namespace fs=std::filesystem;

int main() {
    Config config;
    assert(config.Neuralings.MinSpeed==-60 && config.Neuralings.MaxSpeed==200);
    Ancestry::BrainGenome b;
    b.info={0,17,650,600,1000,20,0};
    // Always request negative acceleration and food. All food is in reach.
    b.body={100,0,400,6,0,200,100,.5f,.01f,10,2000,.8f};
    b.genes[290]=-10; b.genes[291]=10;
    const auto root=fs::temp_directory_path()/("reverse90-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(root/"Validation");
    const auto save="neuralings_save.json", archive="neuralings_brains.v1";
    std::ofstream(root/save)<<"original";
    Ancestry::BrainLibrary source(root/archive);
    assert(source.Consider(b)&&source.Save());
    auto branch=Lab::ReverseRun(root,false);
    assert(!fs::exists(branch/"Validation"));
    Ancestry::BrainLibrary bank(branch/archive);
    assert(bank.Entries().size()==1 && bank.NextId()==source.NextId());
    auto rev=bank.Entries()[0];
    assert(rev.body[4]==-60 && rev.genes==b.genes && rev.info.id==source.Entries()[0].info.id);
    assert(Ancestry::BrainLibrary(root/archive).Entries()[0].body[4]==0);
    std::ofstream(branch/save)<<"resumed";
    assert(Lab::ReverseRun(root,false)==branch);
    std::string a,z;
    std::ifstream(root/save)>>a;std::ifstream(branch/save)>>z;
    assert(a=="original"&&z=="resumed");
    bool blocked=false;try{Lab::ReverseRun(root,true);}catch(...){blocked=true;}
    assert(blocked);
    fs::remove_all(root);

    // A zero-floor control may eat at rest. The same controller in reverse cannot.
    auto old=TrialRunner::Run(b,731003,1);
    assert(old.bad>0);
    bool full=false;
    for(unsigned seed=731001;seed<=731020 && !full;++seed) {
        NeuralingSnapshot last{};
        auto t=TrialRunner::Trace(rev,seed,1,[&](int tick,const World& w,const Neuraling& n){
            auto now=n.CreateSnapshot();
            if(tick) {
                assert(now.Speed<0 && now.Speed>=-60 && now.Outputs[2]>.5f);
                assert(std::abs(now.Inputs[2]-last.Speed/200.f)<1e-5f);
                auto delta=w.GetWrappedDelta({now.X,now.Y},{last.X,last.Y});
                assert(delta.dot(Eigen::Vector2f(std::cos(now.Heading),std::sin(now.Heading)))<0);
                auto energy=last.Energy-(.5f+std::abs(last.Speed)*.01f)/60;
                assert(std::abs(now.Energy-energy)<.0001f);
                assert(now.Fitness<5.f); // no 50-point exploration reward
                if(tick>=11) {assert(now.Speed==-60 && std::abs(now.Inputs[2]+.3f)<1e-5f);full=true;}
            }
            last=now;
        });
        assert(t.good==0 && t.bad==0);
    }
    assert(full);
    Lab::Recording r;
    r.outcome=2;r.frames.resize(2);r.width=r.height=100;r.cell=20;r.cols=r.rows=5;r.grid.resize(25);r.grid[0]=1;
    r.frames[0].Speed=-30;r.frames[1].Speed=-36;r.frames[1].Outputs[1]=-.9f;
    auto hit=Lab::AnalyseImpact(r);
    assert(hit.brake==0);
    r.frames[1].Outputs[1]=.9f;
    assert(Lab::AnalyseImpact(r).brake==.9f);
    Lab::CollisionSummary summary; summary.Add(hit,100);assert(summary.speed==36 && summary.reverseHits==1);
#ifndef OMIT_SAVE_TEST
    World world(config);
    world.CreateWorld();
    Neuraling n(&world,{100,100},config);
    auto json=n.SaveToJson();json["speed"]=-42.f;
    assert(n.LoadFromJson(json)&&n.GetSpeed()==-42.f);
#endif
}
