#pragma once
#include "../Trainer/report.hpp"
#include "../Networking/replay.hpp"
#include <condition_variable>
#include <thread>
#include <mutex>
#include <functional>
#include <optional>

namespace Lab {
inline Recording RecordTrial(const fs::path& group, ReplayKey key) {
    if(!key.world || !key.brain || !key.seed || key.independent>1)
        throw std::runtime_error("Invalid world, brain or seed");
    auto folder=key.independent?group/"Independent88"/("world-"+std::to_string(key.world)):
                                 group/("env-"+std::to_string(key.world));
    auto trials=(key.independent?folder:folder/"results")/"trials.csv";
    std::ifstream in(trials);
    std::string line,expected;
    double seconds=0;
    int good=0,bad=0;
    std::getline(in,line);
    while(std::getline(in,line)) {
        std::replace(line.begin(),line.end(),',',' ');
        std::istringstream row(line);
        row.imbue(std::locale::classic());
        uint64_t id,source,seed;
        if(row>>id>>source>>seed && id==key.brain && seed==key.seed) {
            if(!(row>>expected>>seconds>>good>>bad)) throw std::runtime_error("Invalid trial");
            break;
        }
    }
    if(expected.empty()) throw std::runtime_error("No matching completed trial");
    if(!fs::is_regular_file(folder/"candidates.v1")) throw std::runtime_error("Missing candidate archive");
    Ancestry::BrainLibrary bank(folder/"candidates.v1");
    auto& entries=bank.Entries();
    auto it=std::find_if(entries.begin(),entries.end(),[&](auto& b){return b.info.id==key.brain;});
    if(!bank.Summary().healthy || it==entries.end()) throw std::runtime_error("Missing genome");
    Recording rec;
    rec.key=key; rec.sight=it->body[0];
    int lastMeals=-1;
    auto capture=[&](int tick,const World& w,const Neuraling& n) {
        rec.frames.push_back(n.CreateSnapshot());
        int meals=n.GetGoodFoodCount()+n.GetBadFoodCount();
        if(meals!=lastMeals) {
            auto state=w.CreateSnapshot();
            if(!tick) {
                rec.width=state.Width;rec.height=state.Height;rec.cols=state.GridWidth;
                rec.rows=state.GridHeight;rec.cell=state.CellSize;rec.grid=std::move(state.SolidGrid);
            }
            rec.changes.push_back({uint32_t(tick),std::move(state.Food)});
            lastMeals=meals;
        }
    };
    auto t=TrialRunner::Trace(*it,key.seed,key.independent?600:Training::Seconds,capture);
    rec.outcome=int(t.outcome);
    auto outcome=t.outcome==Outcome::Survived?"survived":t.outcome==Outcome::Collision?"collision":"starvation";
    if(expected!=outcome || t.ticks!=std::llround(seconds*60) || t.good!=good || t.bad!=bad)
        throw std::runtime_error("Replay disagrees with archived trial. Check simulation build.");
    return rec;
}

// One bounded worker for all laptop requests. No client-supplied paths.
class ReplayService {
    using Reply=std::function<void(Bytes)>;
    fs::path group;
    std::mutex mutex;
    std::condition_variable_any ready;
    std::optional<std::pair<ReplayKey,Reply>> pending;
    std::jthread thread;
    void Loop(std::stop_token stop) {
        while(!stop.stop_requested()) {
            std::unique_lock lock(mutex);
            if(!ready.wait(lock,stop,[&]{return pending.has_value();})) return;
            auto job=std::move(*pending);
            pending.reset();
            lock.unlock();
            try { job.second(RecordTrial(group,job.first).Encode()); }
            catch(const std::exception& e) {
                std::cerr<<"Replay: "<<e.what()<<std::endl;
                job.second(Bytes{0});
            }
        }
    }
public:
    explicit ReplayService(fs::path path):group(std::move(path)),thread([this](std::stop_token t){Loop(t);}) {}
    void Request(const Bytes& data,Reply deliver) {
        std::lock_guard lock(mutex);
        if(data.size()!=sizeof(ReplayKey)||pending) {deliver(Bytes{0});return;}
        ReplayKey key;
        std::memcpy(&key,data.data(),sizeof(key));
        pending.emplace(key,std::move(deliver));
        ready.notify_one();
    }
};
}
