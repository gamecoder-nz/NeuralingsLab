#pragma once
#include "../Trainer/report.hpp"
#include "../Networking/validation_status.hpp"
#include <map>
#include <mutex>
#include <condition_variable>
#include <thread>
#include <functional>
#include <deque>

namespace Lab {
// An immutable candidate file is the durable queue entry. A published results
// directory commits the entire run. Only the worker writes results or indexes.
class Validator {
    using Key = std::pair<std::array<float,292>,std::array<float,12>>;
    using Batch = std::vector<Trial>;
    using Runner = std::function<Trial(const BrainGenome&,uint32_t,int)>;
    fs::path root;
    Runner run;
    std::map<Key,Batch> cache;
    std::map<Key,std::pair<uint64_t,uint64_t>> promoted;
    std::vector<Summary> history;
    std::mutex mutex;
    std::condition_variable_any ready;
    Dashboard dashboard;
    std::deque<uint64_t> jobs;
    std::jthread worker; // joined before any shared state is destroyed

    fs::path Folder(uint64_t env) const {return root/("env-"+std::to_string(env));}
    void Error(const std::exception& e) {
        std::cerr<<"Validation error: "<<e.what()<<std::endl;
        std::lock_guard guard(mutex);
        ++dashboard.errors;
    }
    void Publish(const std::vector<SeedStats>& seeds) {
        auto index=Output(root/"validated.tmp");
        index<<"environment,brain_id,archive\n";
        for(auto& [key,where]:promoted)
            index<<where.first<<','<<where.second<<",env-"<<where.first<<"/results/validated_brains.v1\n";
        index.close();
        fs::rename(root/"validated.tmp",root/"validated.csv");
        auto file=Output(root/"history.tmp");
        file<<"environment,brains,trials,survived,collision,starvation,qualified,reused,survival_pct,best_id,best_pct,top10_pct,at_least_half\n";
        for(auto s:history)
            file<<s.environment<<','<<s.brains<<','<<s.trials<<','<<s.survived<<','<<s.collisions<<','
                <<s.starvation<<','<<s.passed<<','<<s.reused<<','<<s.Survival()<<','<<s.bestId<<','<<s.Peak()<<','<<s.Top()<<','<<s.half<<'\n';
        file.close();
        fs::rename(root/"history.tmp",root/"history.csv");
        std::lock_guard guard(mutex);
        dashboard.seeds=seeds;
        dashboard.firstSeed=Training::Seed;
        for(auto& row:history) dashboard.record=std::max(dashboard.record,row.best);
        dashboard.promoted=static_cast<unsigned>(promoted.size());
        dashboard.history.assign(history.size()>100 ? history.end()-100 : history.begin(),history.end());
    }

    void Evaluate(uint64_t env,std::stop_token stop) {
        using namespace Training;
        auto dir=Folder(env);
        Ancestry::BrainLibrary bank(dir/"candidates.v1");
        if(!bank.Summary().healthy || bank.Entries().empty())
            throw std::runtime_error("Invalid checkpoint "+dir.string());
        std::vector<SeedStats> seeds(Trials);
        Summary summary;
        summary.environment=env;
        summary.brains=static_cast<unsigned>(bank.Entries().size());
        summary.trials=summary.brains*Trials;
        auto out=dir/"results";
        auto work=dir/"partial";
        bool restore=fs::exists(out);
        std::ifstream previous;
        std::ofstream log,raw;
        if(restore) {
            previous.open(out/"samples.txt");
            if(!(previous>>summary.reused) || summary.reused>summary.brains)
                throw std::runtime_error("Unreadable committed results "+out.string());
        } else {
            fs::create_directories(work);
            log=Output(work/"trials.csv");
            log<<"brain_id,source_id,seed,outcome,seconds,good,bad\n";
            raw=Output(work/"samples.txt");
            for(auto& b:bank.Entries()) summary.reused+=cache.contains({b.genes,b.body});
            raw<<summary.reused<<'\n';
            std::lock_guard guard(mutex);
            dashboard.active=env;
            dashboard.total=summary.trials;
            dashboard.done=0;
        }
        std::vector<Result> ranked;
        unsigned completed=0;
        for(auto& brain:bank.Entries()) {
            Result r{&brain};
            Key key{brain.genes,brain.body};
            auto found=cache.find(key);
            Batch batch;
            for(unsigned i=0;i<Trials;++i) {
                if(stop.stop_requested()) return;
                Trial t;
                if(restore) {
                    int code;
                    uint64_t id;
                    if(!(previous>>id>>code>>t.ticks>>t.good>>t.bad) || id!=brain.info.id ||
                       code<0 || code>2 || t.ticks<1 || t.ticks>int(Seconds*60) ||
                       t.good<0 || t.bad<0 || t.good>t.ticks || t.bad>t.ticks)
                        throw std::runtime_error("Damaged trial record "+out.string());
                    t.outcome=static_cast<Outcome>(code);
                } else {
                    t=found!=cache.end()?found->second.at(i):run(brain,Seed+i,Seconds);
                    raw<<brain.info.id<<' '<<int(t.outcome)<<' '<<t.ticks<<' '<<t.good<<' '<<t.bad<<'\n';
                    log<<brain.info.id<<','<<brain.info.source<<','<<Seed+i<<','
                       <<(t.outcome==Outcome::Survived?"survived":t.outcome==Outcome::Collision?"collision":"starvation")
                       <<','<<t.Seconds()<<','<<t.good<<','<<t.bad<<'\n';
                    std::lock_guard guard(mutex);
                    dashboard.done=++completed;
                }
                auto& cell=seeds[i];
                cell.survived+=t.outcome==Outcome::Survived;
                cell.collision+=t.outcome==Outcome::Collision;
                cell.starvation+=t.outcome==Outcome::Starvation;
                cell.early+=t.outcome==Outcome::Collision && t.ticks<=60;
                batch.push_back(t);
                r.Add(t);
            }
            cache.try_emplace(key,std::move(batch));
            summary.survived+=r.survived;
            summary.starvation+=r.starved;
            summary.collisions+=r.collisions;
            summary.passed+=r.Pass(Trials,Seconds);
            summary.half+=2u*r.survived>=Trials;
            ranked.push_back(r);
        }
        if(!restore) {
            raw.close();
            log.close();
            auto bySeed=Output(work/"seeds.csv");
            bySeed<<"seed,survived,collision,starvation,collision_first_second\n";
            for(unsigned i=0;i<Trials;++i) {
                const auto& s=seeds[i];
                bySeed<<Seed+i<<','<<s.survived<<','<<s.collision<<','<<s.starvation<<','<<s.early<<'\n';
            }
            bySeed.close();
            Report(work,ranked,Trials,Seconds);
            fs::rename(work,out);
        }
        for(auto& r:ranked) if(r.Pass(Trials,Seconds))
            promoted.try_emplace(Key{r.brain->genes,r.brain->body},env,r.brain->info.id);
        std::stable_sort(ranked.begin(),ranked.end(),[](const Result& a,const Result& b){return a.Rank()>b.Rank();});
        summary.bestId=ranked.front().brain->info.id;
        summary.best=ranked.front().survived;
        for(size_t i=0;i<std::min<size_t>(10,ranked.size());++i) summary.topWins+=ranked[i].survived;
        history.push_back(summary);
        Publish(seeds);
        std::cout<<"Validation env "<<env<<": "<<summary.survived<<"/"<<summary.trials
                 <<" survived, "<<summary.passed<<" qualified, "<<summary.reused<<" reused."<<std::endl;
    }
    void Loop(std::stop_token stop) {
        while(!stop.stop_requested()) {
            uint64_t env;
            {
                std::unique_lock lock(mutex);
                if(!ready.wait(lock,stop,[&]{return !jobs.empty();})) return;
                env=jobs.front();
                jobs.pop_front();
                dashboard.queued=static_cast<unsigned>(jobs.size());
            }
            try {Evaluate(env,stop);}
            catch(const std::exception& e) {Error(e);}
            std::lock_guard guard(mutex);
            dashboard.active=dashboard.total=dashboard.done=0;
        }
    }
public:
    explicit Validator(fs::path path, Runner runner=TrialRunner::Run)
        :root(std::move(path)),run(std::move(runner)) {
        fs::create_directories(root);
        auto settings=Output(root/"settings.tmp");
        Config c;
        settings<<"MinSpeed "<<c.Neuralings.MinSpeed<<"\nMaxSpeed "<<c.Neuralings.MaxSpeed<<"\nSeed "<<Training::Seed<<"\nTrials "<<Training::Trials<<"\nSeconds "<<Training::Seconds
                <<"\nSurvival % "<<Training::SurvivalPercent<<"\nFed % "<<Training::FedPercent
                <<"\nAccuracy % "<<Training::AccuracyPercent<<"\nFood "<<c.World.FoodAmount
                <<"\nWorld "<<c.World.Dimensions.x()<<' '<<c.World.Dimensions.y()
                <<"\nCell "<<c.World.CellSize<<"\nObstacle chance "<<c.World.ObstacleChance
                <<"\nFood energy "<<c.Simulation.FoodEnergyBonus<<"\n";
        settings.close();
        fs::rename(root/"settings.tmp",root/"settings.txt");
        for(auto& entry:fs::directory_iterator(root)) {
            auto name=entry.path().filename().string();
            if(name.starts_with("env-") && fs::is_regular_file(entry.path()/"candidates.v1")){
                auto env=std::stoull(name.substr(4));
                if(entry.path()==Folder(env)) jobs.push_back(env);
            }
        }
        std::sort(jobs.begin(),jobs.end());
        dashboard.queued=static_cast<unsigned>(jobs.size());
        worker=std::jthread([this](std::stop_token token){Loop(token);});
    }
    void Checkpoint(uint64_t env,const Ancestry::BrainLibrary& archive) {
        if(!env || env%Training::Every) return;
        try {
            auto dir=Folder(env);
            fs::create_directories(dir);
            if(fs::exists(dir/"candidates.v1")) return;
            if(!archive.Summary().healthy) throw std::runtime_error("Candidate library unhealthy");
            if(archive.Entries().empty()) {
                std::cout<<"No candidates yet at environment "<<env<<std::endl;
                return;
            }
            // On the simulation thread, immediately after collection and before rotation.
            fs::copy_file("neuralings_brains.v1",dir/"pending.tmp",fs::copy_options::overwrite_existing);
            fs::rename(dir/"pending.tmp",dir/"candidates.v1");
            std::lock_guard guard(mutex);
            jobs.push_back(env);
            dashboard.queued=static_cast<unsigned>(jobs.size());
            ready.notify_one();
        } catch(const std::exception& e) {Error(e);}
    }
    Dashboard Status(uint64_t env) {
        std::lock_guard guard(mutex);
        auto result=dashboard;
        result.next=((env-1)/Training::Every+1)*Training::Every;
        return result;
    }
};
}
