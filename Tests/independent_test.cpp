#include "../Server/holdout.hpp"
#include "../Server/replay_service.hpp"
#include <cassert>
#include <atomic>
#include <future>
using namespace std::chrono_literals;
int main() {
    auto group=fs::temp_directory_path()/("neuralings88-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    auto dir=group/"env-430";
    fs::create_directories(dir/"results");
    Ancestry::BrainLibrary bank(dir/"candidates.v1");
    auto ranks=Output(dir/"results"/"rankings.csv");
    ranks<<"rank,brain_id\n";
    for(unsigned i=0;i<11;++i) {
        BrainGenome b;
        b.info={0,13,600,500,100,19,1};
        b.body={100,100,400,6,0,200,100,.5f,.01f,10,15,.8f};
        b.genes.fill(i*.05f);
        assert(bank.Consider(b));
        ranks<<i+1<<','<<11-i<<'\n';
    }
    assert(bank.Save());
    ranks.close();
    auto t=TrialRunner::Run(bank.Entries().front(),731013,600);
    auto log=Output(dir/"results"/"trials.csv");
    log<<"brain_id,source_id,seed,outcome,seconds,good,bad\n1,13,731013,"
       <<(t.outcome==Outcome::Survived?"survived":t.outcome==Outcome::Collision?"collision":"starvation")
       <<','<<t.Seconds()<<','<<t.good<<','<<t.bad<<'\n';
    log.close();
    Lab::ReplayKey key{430,1,731013,0};
    Lab::Recording rec;
    {
        Lab::ReplayService service(group);
        Lab::Bytes data(sizeof(key));
        std::memcpy(data.data(),&key,sizeof(key));
        std::promise<Lab::Bytes> reply;
        service.Request(data,[&](auto bytes){reply.set_value(std::move(bytes));});
        auto result=reply.get_future().get();
        assert(rec.Decode(result));
        assert(rec.key.brain==1 && rec.frames.size()==size_t(t.ticks+1) && rec.outcome==int(t.outcome));
        assert(!rec.FoodAt(0).empty());
        result.pop_back();
        assert(!rec.Decode(result));
    }
    fs::copy(dir,group/"env-450",fs::copy_options::recursive);
    std::atomic<int> calls{};
    auto fake=[&](const BrainGenome& b,uint32_t seed,int duration){
        auto i=calls.fetch_add(1);
        assert(b.info.id==11-(i/100)%10 && duration==600);
        assert(seed==Lab::Holdout::FirstSeed(i<1000?430:450)+i%100);
        return Trial{i%100<(b.info.id==11?80:79)?Outcome::Survived:Outcome::Collision,36000,18,2};
    };
    for(int i=0;i<2;++i) {
        Lab::Holdout worker(group,i?500:431,fake);
        Lab::Independent d;
        for(int j=0;j<500;++j) {
            assert(d.Decode(worker.Status(451).Encode()));
            assert(!d.errors);
            if(d.world==450) break;
            std::this_thread::sleep_for(10ms);
        }
        assert(d.world==450 && d.next==500 && d.unique==1 && d.scores.size()==10);
        assert(d.scores.front().passed && !d.scores.back().passed && calls==2000);
        assert(fs::exists(group/"Independent88"/"production.csv"));
        assert(!fs::exists(dir/"results"/"validated_brains.v1"));
    }
    // A complete non-mocked independent batch and replay of one of its trials.
    auto live=group/"env-500";
    fs::create_directories(live/"results");
    Ancestry::BrainLibrary one(live/"candidates.v1");
    assert(one.Consider(bank.Entries().front()) && one.Save());
    Output(live/"results"/"rankings.csv")<<"rank,brain_id\n1,1\n";
    {
        Lab::Holdout worker(group,501);
        Lab::Independent d;
        for(int j=0;j<3000;++j) {
            d=worker.Status(501);
            assert(!d.errors);
            if(d.world==500) break;
            std::this_thread::sleep_for(10ms);
        }
        assert(d.world==500 && d.scores.size()==1);
        auto movie=Lab::RecordTrial(group,{500,1,d.seed,1});
        assert(rec.Decode(movie.Encode()) && rec.key.independent==1);
    }
    fs::remove_all(group);
}
