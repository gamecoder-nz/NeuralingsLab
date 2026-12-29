#include "../Server/selection.hpp"
#include "../Server/recheck.hpp"
#include "../Server/validation.hpp"
#include <atomic>
#include <cassert>
using namespace std::chrono_literals;
static Lab::Dashboard Wait(Lab::Validator& worker, size_t size) {
    for(int i=0;i<500;++i) {
        auto d=worker.Status(21);
        if(d.errors) throw std::runtime_error("Validation failed");
        if(d.history.size()==size) return d;
        std::this_thread::sleep_for(10ms);
    }
    throw std::runtime_error("Validation timeout");
}
int main() {
    auto cwd=fs::current_path();
    auto dir=fs::temp_directory_path()/("lab-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    if(!fs::create_directory(dir)) return 1;
    fs::current_path(dir);
    BrainGenome b;
    b.info={0,20,650,550,1234,30,1};
    b.body={100,100,400,6,0,200,100,.5f,.01f,10,15,.8f};
    Ancestry::BrainLibrary bank;
    assert(bank.Consider(b));
    assert(bank.Save());
    std::atomic<unsigned> calls{};
    auto fake=[&](const BrainGenome& brain,uint32_t,int seconds) {
        ++calls;
        if(brain.genes[0]>0) return Trial{Outcome::Collision,60,0,0};
        return Trial{Outcome::Survived,seconds*60,15,0};
    };
    auto step=Training::Every;
    {
        Lab::Validator worker("checks",fake);
        assert(worker.Status(1).next==step);
        worker.Checkpoint(0,bank);
        worker.Checkpoint(step,bank);
        worker.Checkpoint(step,bank);
        b.genes.fill(.4f);
        assert(bank.Consider(b)); assert(bank.Save());
        worker.Checkpoint(2*step,bank);
        auto d=Wait(worker,2);
        assert(d.history[0].brains==1 && d.history[1].reused==1);
        assert(d.history[1].collisions==Training::Trials && d.promoted==1);
        assert(calls==2*Training::Trials);
        auto wire=d.Encode();
        Lab::Dashboard incoming;
        assert(incoming.Decode(wire) && incoming.history[1].Survival()==50);
        assert(incoming.history[1].Peak()==100 && incoming.history[1].Top()==50);
        assert(incoming.history[1].half==1 && incoming.record==Training::Trials);
        assert(incoming.seeds.size()==Training::Trials && incoming.seeds[0].early==1);
        assert(incoming.seeds[0].survived==1 && incoming.firstSeed==Training::Seed);
        wire.push_back('x'); assert(!incoming.Decode(wire));
    }
    {
        Lab::Validator resumed("checks",fake);
        resumed.Checkpoint(3*step,bank);
        auto d=Wait(resumed,3);
        assert(calls==2*Training::Trials && d.promoted==1 && d.history.back().reused==2);
    }
    // Real simulator, including durable recovery of an uncommitted checkpoint.
    auto job=fs::path("real")/("env-"+std::to_string(step));
    fs::create_directories(job/"partial");
    fs::copy_file("neuralings_brains.v1",job/"candidates.v1");
    {
        Lab::Validator worker("real");
        auto d=Wait(worker,1);
        assert(d.history[0].trials==2*Training::Trials);
        assert(fs::exists(job/"results"/"rankings.csv"));
        assert(fs::exists(job/"results"/"validated_brains.v1"));
    }
    {
        auto src=fs::path("replay/old/env-240");
        fs::create_directories(src/"results");
        std::ofstream(src/"results/rankings.csv")<<"rank,brain_id\n";
        std::ofstream("replay/old/history.csv")<<"240,100,2000,433,1459,108,0,86,21.65\n";
        Ancestry::BrainLibrary original(src/"candidates.v1");
        for(int i=0;i<100;++i) {
            b.genes.fill(.04f*i);
            assert(original.Consider(b));
        }
        assert(original.Save());
        assert(Lab::Import240("replay/new",241));
        assert(!Lab::Import240("replay/new",241));
        Lab::Validator replay("replay/new",fake);
        auto d=Wait(replay,1);
        assert(d.history.front().environment==240 && d.history.front().brains==100);
        assert(d.history.front().Top()==10 && d.history.front().reused==0);
        assert(fs::exists("replay/new/env-240/results/seeds.csv"));
        assert(!fs::exists("replay/old/env-240/results/seeds.csv"));
    }
    // Regression: all 100 slots have already been tested, then lower-fitness
    // recent candidates must be able to enter without flushing the trial cache.
    {
        fs::create_directory("turnover");
        fs::current_path("turnover");
        Ancestry::BrainLibrary initial;
        for(int i=0;i<100;++i) {
            b.genes.fill(.04f*i); b.info.fitness=10000+i;
            assert(initial.Consider(b));
        }
        assert(initial.Save());
        {
            Lab::Validator first("checks",fake);
            first.Checkpoint(step,initial);
            auto d=Wait(first,1);
            assert(d.history.back().reused==0);
        }
        auto before=calls.load();
        Lab::Selector selection("checks",initial,step+1);
        assert(selection.Begin(step+1,50000));
        for(int i=0;i<100;++i) {
            b.genes.fill(-.04f*(i+1)); b.info.fitness=100+i;
            selection.Observe(b);
        }
        selection.SaveScan();
        selection.Finish(initial);
        {
            Lab::Validator next("checks",fake);
            next.Checkpoint(2*step,initial);
            auto d=Wait(next,2);
            assert(d.history.back().reused==50 && d.promoted==51);
            assert(calls==before+50*Training::Trials);
            d.selection=selection.History();
            Lab::Dashboard viewer;
            assert(viewer.Decode(d.Encode()) && viewer.selection.back().admitted==50);
        }
        fs::current_path("..");
    }
    fs::current_path(cwd);
    fs::remove_all(dir);
    std::cout<<"Validation queue, duplicate handling, promotion, restart and real trials: PASS\n";
}
