#pragma once
#include "../Trainer/report.hpp"
#include "../Networking/collision.hpp"
#include <thread>
#include <chrono>
#include <set>
#include <mutex>
#include <map>

namespace Lab {
struct CrashRow {
    uint64_t id{};
    unsigned seed{};
    int ticks{},good{},bad{};
};
inline std::vector<CrashRow> ReadCrashes(const fs::path& file) {
    std::ifstream input(file);
    std::string line;
    std::getline(input,line);
    if(!line.starts_with("brain_id,source_id,seed,outcome,seconds,good,bad"))
        throw std::runtime_error("Missing trial log or unsupported header");
    std::vector<CrashRow> jobs;
    std::set<std::pair<uint64_t,unsigned>> seen;
    while(std::getline(input,line)) {
        std::replace(line.begin(),line.end(),',',' ');
        std::istringstream in(line); in.imbue(std::locale::classic());
        CrashRow row; uint64_t source; std::string result; double sec;
        if(!(in>>row.id>>source>>row.seed>>result>>sec>>row.good>>row.bad)||
           !(sec>0 && sec<=3600)||!seen.emplace(row.id,row.seed).second)
            throw std::runtime_error("Invalid or duplicate trial");
        row.ticks=int(std::llround(sec*60));
        if(result=="collision") jobs.push_back(row);
        else if(result!="survived" && result!="starvation") throw std::runtime_error("Invalid outcome");
    }
    if(seen.empty() || input.bad()) throw std::runtime_error("Unreadable trial log");
    return jobs;
}

inline Impact Reconstruct(const BrainGenome& brain,const CrashRow& row,int duration) {
    Recording rec;
    rec.outcome=2; rec.sight=brain.body[0];
    rec.frames.reserve(121);
    auto trial=TrialRunner::Trace(brain,row.seed,duration,[&](int tick,const World& world,const Neuraling& n){
        if(tick<row.ticks-120 || tick>row.ticks) return;
        rec.frames.push_back(n.CreateSnapshot());
        if(tick==row.ticks) {
            auto map=world.CreateSnapshot();
            rec.width=map.Width;rec.height=map.Height;rec.cols=map.GridWidth;rec.rows=map.GridHeight;
            rec.cell=map.CellSize;rec.grid=std::move(map.SolidGrid);
        }
    });
    if(trial.outcome!=Outcome::Collision || trial.ticks!=row.ticks ||
       trial.good!=row.good || trial.bad!=row.bad) throw std::runtime_error("Archived outcome mismatch");
    return AnalyseImpact(rec);
}

class Diagnostics {
    using Job=std::pair<unsigned,bool>;
    fs::path group,root;
    std::mutex mutex;
    CollisionStatus status;
    std::set<Job> finished;
    std::jthread worker;
    void Publish(const CollisionSummary& d) {
        std::lock_guard lock(mutex);
        if(!d.independent && d.world==660) status.baseline=d;
        auto& latest=d.independent?status.holdout:status.standard;
        if(latest.world<d.world) latest=d;
    }
    void Process(Job job,std::stop_token stop) {
        auto [world,ind]=job;
        auto name=std::string(ind?"independent-":"standard-")+std::to_string(world);
        auto dest=root/name;
        if(fs::exists(dest)) {
            std::ifstream in(dest/"summary.txt");in.imbue(std::locale::classic());
            CollisionSummary d;
            if(!d.Read(in)||d.world!=world||d.independent!=ind||!fs::is_regular_file(dest/"collisions.csv"))
                throw std::runtime_error("Invalid committed diagnostics");
            Publish(d);return;
        }
        auto folder=ind?group/"Independent88"/("world-"+std::to_string(world)):group/("env-"+std::to_string(world));
        auto jobs=ReadCrashes((ind?folder:folder/"results")/"trials.csv");
        if(!fs::is_regular_file(folder/"candidates.v1")) throw std::runtime_error("Missing candidates.v1");
        Ancestry::BrainLibrary bank(folder/"candidates.v1");
        if(!bank.Summary().healthy) throw std::runtime_error("Damaged brain archive");
        std::map<uint64_t,const BrainGenome*> brains;
        for(auto& b:bank.Entries()) brains[b.info.id]=&b;
        {
            std::lock_guard lock(mutex);
            status.active=world;status.independent=ind;status.total=unsigned(jobs.size());status.done=0;
        }
        auto temp=root/("pending-"+name); fs::create_directories(temp);
        auto out=Output(temp/"collisions.csv");
        out<<"world,independent,brain_id,seed,seconds,good,bad,cell_index,vertex,speed_before,speed_impact,warning_s,detection_distance,ray_deg,peak_abs_turn,peak_brake,food_signal,both_sides_close,steering_cost\n";
        CollisionSummary d;d.world=world;d.independent=ind;
        const float penalty=Config{}.Simulation.SteeringPenalty;
        for(auto& row:jobs) {
            if(stop.stop_requested()) return;
            Impact hit;
            try {hit=Reconstruct(*brains.at(row.id),row,ind?600:Training::Seconds);}
            catch(const std::exception& e) {
                throw std::runtime_error("brain "+std::to_string(row.id)+" seed "+std::to_string(row.seed)+" "+e.what());
            }
            d.Add(hit,penalty);
            out<<world<<','<<ind<<','<<row.id<<','<<row.seed<<','<<row.ticks/60.<<','<<row.good<<','<<row.bad<<','
               <<hit.cell<<','<<hit.vertex<<','<<hit.previous<<','<<hit.speed<<',';
            if(hit.warning) out<<hit.warning/60.<<','<<hit.distance<<','<<(hit.ray-3)*30;
            else out<<",,";
            out<<','<<hit.turn<<','<<hit.brake<<','<<hit.food<<','<<hit.narrow<<','<<hit.turnCost*penalty<<'\n';
            std::lock_guard lock(mutex);++status.done;
        }
        out.close();
        auto summary=Output(temp/"summary.txt");d.Write(summary);summary.close();
        fs::rename(temp,dest);
        Publish(d);
        std::cout<<"Collision diagnostics: "<<dest<<" ("<<d.count<<" collisions)"<<std::endl;
    }
    void Loop(std::stop_token stop) {
        using namespace std::chrono_literals;
        while(!stop.stop_requested()) {
            try {
                std::set<Job> jobs;
                for(bool ind:{false,true}) {
                    auto dir=ind?group/"Independent88":group;
                    if(!fs::is_directory(dir)) continue;
                    std::string prefix=ind?"world-":"env-";
                    for(auto& e:fs::directory_iterator(dir)) {
                        auto n=e.path().filename().string();
                        if(!n.starts_with(prefix)) continue;
                        unsigned w=0;
                        auto end=n.data()+n.size();
                        auto p=std::from_chars(n.data()+prefix.size(),end,w);
                        if(p.ec!=std::errc{} || p.ptr!=end || w<(ind?650u:660u) || finished.contains({w,ind})) continue;
                        if(fs::is_regular_file((ind?e.path():e.path()/"results")/"trials.csv")) jobs.emplace(w,ind);
                    }
                }
                // Prefer the baseline, then process other completed checkpoints in order.
                if(jobs.erase({660,false})) jobs.emplace(0,false);
                for(auto job:jobs) {
                    if(!job.first) job.first=660;
                    if(stop.stop_requested()) return;
                    try {Process(job,stop);}
                    catch(const std::exception& e) {
                        std::cerr<<"Collision diagnostics "<<(job.second?"independent ":"standard ")<<job.first<<": "<<e.what()<<std::endl;
                        std::lock_guard lock(mutex);++status.errors;
                    }
                    finished.insert(job);
                    std::lock_guard lock(mutex);status.active=status.done=status.total=0;
                }
            } catch(const std::exception& e) {
                std::cerr<<"Diagnostics queue: "<<e.what()<<std::endl;
                std::lock_guard lock(mutex);++status.errors;
            }
            for(int i=0;i<50 && !stop.stop_requested();++i) std::this_thread::sleep_for(100ms);
        }
    }
public:
    explicit Diagnostics(fs::path g):group(std::move(g)),root(group/"Diagnostics89") {
        fs::create_directories(root);
        worker=std::jthread([this](std::stop_token stop){Loop(stop);});
    }
    CollisionStatus Status() {std::lock_guard lock(mutex);return status;}
};
}
