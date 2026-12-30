#pragma once
#include "../Trainer/report.hpp"
#include "../Networking/independent.hpp"
#include <mutex>
#include <thread>
#include <chrono>
#include <map>
#include <functional>
#include <set>
#include <iterator>

namespace Lab {
// This worker reads committed standard reports. Its output is never consumed
// by the evolutionary selector, which only indexes env-N at the group root.
class Holdout {
    using Runner=std::function<Trial(const BrainGenome&,uint32_t,int)>;
    using Key=std::pair<std::array<float,292>,std::array<float,12>>;
    fs::path group,root;
    Runner run;
    uint64_t first;
    std::mutex guard;
    Independent status;
    std::set<uint64_t> processed;
    std::map<Key,std::pair<uint64_t,uint64_t>> approved;
    std::map<uint64_t,Independent> history;
    std::jthread worker;
    void Publish() {
        auto file=Output(root/"history.tmp");
        file<<"world,first_seed,brains,overall_pct,best_id,best_pct,passed\n";
        for(auto& [w,d]:history) {
            unsigned sum=0,passed=0;
            for(auto r:d.scores) {sum+=r.survived; passed+=r.passed;}
            file<<w<<','<<d.seed<<','<<d.scores.size()<<','<<double(sum)/d.scores.size()<<','
                <<d.scores.front().id<<','<<d.scores.front().survived<<','<<passed<<'\n';
        }
        file.close();
        fs::rename(root/"history.tmp",root/"history.csv");
        auto index=Output(root/"production.tmp");
        index<<"world,brain_id,archive\n";
        for(auto& [key,where]:approved)
            index<<where.first<<','<<where.second<<",world-"<<where.first<<"/validated_brains.v1\n";
        index.close();
        fs::rename(root/"production.tmp",root/"production.csv");
        std::lock_guard lock(guard);
        auto& latest=history.rbegin()->second;
        status.scores=latest.scores; status.world=latest.world; status.seed=latest.seed;
        status.unique=static_cast<unsigned>(approved.size());
    }
    void Restore(const fs::path& dir,uint64_t w) {
        std::ifstream in(dir/"summary.txt",std::ios::binary);
        std::vector<uint8_t> bytes(std::istreambuf_iterator<char>(in),{});
        Independent d;
        if(!d.Decode(bytes)||d.world!=w||d.scores.empty()||d.seed!=FirstSeed(w))
            throw std::runtime_error("Invalid independent summary");
        if(!fs::is_regular_file(dir/"validated_brains.v1")) throw std::runtime_error("Missing holdout archive");
        Ancestry::BrainLibrary archive(dir/"validated_brains.v1");
        if(!archive.Summary().healthy) throw std::runtime_error("Invalid holdout archive");
        std::set<uint64_t> expected;
        for(auto& row:d.scores) if(row.passed) expected.insert(row.id);
        for(auto& b:archive.Entries())
            if(!expected.erase(b.info.id)) throw std::runtime_error("Unexpected production ID");
        if(!expected.empty()) throw std::runtime_error("Missing production ID");
        for(auto& b:archive.Entries())
            approved.try_emplace(Key{b.genes,b.body},w,b.info.id);
        history[w]=std::move(d);
    }
    void Evaluate(uint64_t w,std::stop_token stop) {
        auto dest=root/("world-"+std::to_string(w));
        if(fs::exists(dest)) { Restore(dest,w); return; }
        auto source=group/("env-"+std::to_string(w));
        auto temp=root/("pending-"+std::to_string(w));
        fs::create_directories(temp);
        fs::copy_file(source/"candidates.v1",temp/"candidates.v1",fs::copy_options::overwrite_existing);
        Ancestry::BrainLibrary bank(temp/"candidates.v1");
        if(!bank.Summary().healthy || bank.Entries().empty()) throw std::runtime_error("Invalid candidate archive");
        std::ifstream input(source/"results"/"rankings.csv");
        std::string line;
        std::getline(input,line);
        std::vector<Result> results;
        std::set<uint64_t> used;
        auto size=std::min<size_t>(10,bank.Entries().size());
        while(results.size()<size && std::getline(input,line)) {
            std::replace(line.begin(),line.end(),',',' ');
            std::istringstream fields(line);
            uint64_t rank,id;
            if(!(fields>>rank>>id)||rank!=results.size()+1||!used.insert(id).second)
                throw std::runtime_error("Invalid standard ranking");
            for(auto& b:bank.Entries()) if(b.info.id==id) results.push_back(Result{&b});
        }
        if(results.size()!=size) throw std::runtime_error("Incomplete top ten");
        Independent d;
        d.world=w; d.seed=FirstSeed(w);
        {
            std::lock_guard lock(guard);
            status.active=w;status.total=unsigned(size)*100;status.done=0;
        }
        auto log=Output(temp/"trials.csv");
        log<<"brain_id,source_id,seed,outcome,seconds,good,bad\n";
        for(auto& r:results) for(unsigned i=0;i<100;++i) {
            if(stop.stop_requested()) return;
            auto t=run(*r.brain,d.seed+i,600);
            r.Add(t);
            log<<r.brain->info.id<<','<<r.brain->info.source<<','<<d.seed+i<<','
               <<(t.outcome==Outcome::Survived?"survived":t.outcome==Outcome::Collision?"collision":"starvation")
               <<','<<t.Seconds()<<','<<t.good<<','<<t.bad<<'\n';
            std::lock_guard lock(guard);++status.done;
        }
        log.close();
        Report(temp,results,100,600);
        for(auto& r:results) d.scores.push_back({r.brain->info.id,unsigned(r.survived),unsigned(r.collisions),
            unsigned(r.starved),unsigned(r.fed),unsigned(r.good),unsigned(r.bad),r.Pass(100,600)});
        auto bytes=d.Encode();
        auto summary=Output(temp/"summary.txt");
        summary.write(reinterpret_cast<const char*>(bytes.data()),bytes.size());
        summary.close();
        fs::rename(temp,dest);
        Restore(dest,w);
        std::cout<<"Independent test completed for world "<<w<<" in "<<dest<<std::endl;
    }
    void Loop(std::stop_token stop) {
        using namespace std::chrono_literals;
        // Rebuild the entire index before publishing, even if older standard
        // checkpoints have subsequently been moved to offline storage.
        try {
            std::set<uint64_t> saved;
            for(auto& e:fs::directory_iterator(root)) {
                auto name=e.path().filename().string();
                if(!name.starts_with("world-")) continue;
                uint64_t w{};
                auto end=name.data()+name.size();
                auto p=std::from_chars(name.data()+6,end,w);
                if(p.ec==std::errc{} && p.ptr==end && w) saved.insert(w);
            }
            for(auto w:saved) {
                Restore(root/("world-"+std::to_string(w)),w);
                processed.insert(w);
            }
            if(!saved.empty()) Publish();
        } catch(const std::exception& err) {
            std::cerr<<"Independent index recovery stopped: "<<err.what()<<std::endl;
            std::lock_guard lock(guard);++status.errors;
            return;
        }
        while(!stop.stop_requested()) {
            try {
                std::set<uint64_t> jobs;
                for(auto& e:fs::directory_iterator(group)) {
                    auto name=e.path().filename().string();
                    if(!name.starts_with("env-")) continue;
                    uint64_t w=0;
                    auto end=name.data()+name.size();
                    auto parsed=std::from_chars(name.data()+4,end,w);
                    if(parsed.ec!=std::errc{} || parsed.ptr!=end || !w || processed.contains(w)) continue;
                    if((w==430 || (w>=first && w%50==0)) && fs::is_regular_file(e.path()/"results"/"rankings.csv"))
                        jobs.insert(w);
                }
                for(auto w:jobs) {
                    if(stop.stop_requested()) return;
                    try {Evaluate(w,stop); if(stop.stop_requested()) return; Publish();}
                    catch(const std::exception& err) {
                        std::cerr<<"Independent world "<<w<<": "<<err.what()<<std::endl;
                        std::lock_guard lock(guard);++status.errors;
                    }
                    processed.insert(w);
                    std::lock_guard lock(guard);status.active=0;status.done=status.total=0;
                }
            } catch(const std::exception& err) {
                std::cerr<<"Independent queue: "<<err.what()<<std::endl;
                std::lock_guard lock(guard);++status.errors;
            }
            for(int i=0;i<20&&!stop.stop_requested();++i) std::this_thread::sleep_for(100ms);
        }
    }
public:
    static uint32_t FirstSeed(uint64_t w) {
        if(w>40000000) throw std::runtime_error("Independent seed range exhausted");
        auto seed=uint32_t(100000000ULL+100*w);
        if(seed<=uint64_t(Training::Seed)+Training::Trials-1 && seed+99>=Training::Seed)
            throw std::runtime_error("Seed ranges overlap");
        return seed;
    }
    Holdout(fs::path g,uint64_t current,Runner f=TrialRunner::Run)
        :group(std::move(g)),root(group/"Independent88"),run(std::move(f)),first(current) {
        static_assert(50%Training::Every==0, "Use a standard validation interval dividing 50");
        fs::create_directories(root);
        if(fs::exists(root/"start.txt")) {
            if(!(std::ifstream(root/"start.txt")>>first)||!first) throw std::runtime_error("Invalid holdout start");
        } else {
            auto file=Output(root/"start.tmp");file<<first<<'\n';file.close();
            fs::rename(root/"start.tmp",root/"start.txt");
        }
        worker=std::jthread([this](std::stop_token token){Loop(token);});
    }
    Independent Status(uint64_t world) {
        std::lock_guard lock(guard);
        auto copy=status;
        copy.next=(std::max(world,status.world+1)+49)/50*50;
        return copy;
    }
};
}
