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
    fs::current_path(cwd);
    fs::remove_all(dir);
    std::cout<<"Validation queue, duplicate handling, promotion, restart and real trials: PASS\n";
}
