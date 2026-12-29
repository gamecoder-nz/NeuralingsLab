#pragma once
#include "brain_library.hpp"
#include "../Networking/selection_stats.hpp"
#include <map>
#include <tuple>
#include <limits>

namespace Lab {
class Selector {
    using Brain=Ancestry::BrainGenome;
    using Key=std::pair<std::array<float,292>,std::array<float,12>>;
    static Key Identity(const Brain& b) {return {b.genes,b.body};}
    struct Seen {
        Brain brain;
        int wins=-1;
        double lifetime{};
        bool passed{};
    };
    using Pool=std::map<Key,Brain>;
    using Path=std::filesystem::path;
    Path group,root;
    std::map<Key,Seen> historical;
    std::map<uint64_t,Key> ids;
    std::set<Path> indexed;
    Pool current;
    double last=-1;
    uint64_t serial=1;
    SelectionStats live;
    std::vector<SelectionStats> rows;

    static std::ofstream Write(const Path& path) {
        std::ofstream out;
        out.exceptions(std::ios::failbit|std::ios::badbit);
        out.open(path);
        out.imbue(std::locale::classic());
        out<<std::setprecision(17);
        return out;
    }
    Path File(uint64_t world) const {return root/("observed-"+std::to_string(world)+".dat");}

    // Only committed results in this validation group can determine elite ranks.
    void Index() {
        namespace fs=std::filesystem;
        for(auto& dir:fs::directory_iterator(group)) {
            auto path=dir.path();
            if(!path.filename().string().starts_with("env-") || indexed.contains(path) ||
               !fs::is_regular_file(path/"candidates.v1")) continue;
            Ancestry::BrainLibrary bank(path/"candidates.v1");
            if(!bank.Summary().healthy) throw std::runtime_error("Damaged checkpoint "+path.string());
            std::map<uint64_t,const Brain*> byId;
            for(auto& b:bank.Entries()) {
                byId.emplace(b.info.id,&b);
                Remember(b);
            }
            if(!fs::is_directory(path/"results")) continue;
            std::ifstream file(path/"results"/"rankings.csv");
            std::string line;
            std::getline(file,line);
            while(std::getline(file,line)) {
                std::replace(line.begin(),line.end(),',',' ');
                std::istringstream in(line);
                in.imbue(std::locale::classic());
                uint64_t rank,id,source;
                int wins;
                double pct,time;
                if(!(in>>rank>>id>>source>>wins>>pct>>time) || !byId.contains(id) ||
                   wins<0 || !std::isfinite(time))
                    throw std::runtime_error("Invalid candidate rankings: "+path.string());
                auto& item=historical.at(Identity(*byId.at(id)));
                item.wins=wins;
                item.lifetime=time;
                item.passed=line.ends_with(" pass") || line.ends_with(" pass\r");
                byId.erase(id);
            }
            if(!byId.empty()) throw std::runtime_error("Incomplete rankings: "+path.string());
            indexed.insert(path);
        }
    }
    void Remember(const Brain& b) {
        auto k=Identity(b);
        if(!ids.emplace(b.info.id,k).second && ids.at(b.info.id)!=k)
            throw std::runtime_error("Brain ID conflict, check save and validation group");
        auto& record=historical[k];
        if(!record.brain.info.id || b.info.id<record.brain.info.id) record.brain=b;
        serial=std::max(serial,b.info.id+1);
    }
    Pool Read(uint64_t world,bool resume=false) {
        Pool items;
        if(!std::filesystem::exists(File(world))) return items;
        std::ifstream in(File(world));
        in.imbue(std::locale::classic());
        double t;
        SelectionStats s;
        if(!(in>>t>>s) || s.world!=world || !std::isfinite(t))
            throw std::runtime_error("Corrupt selection scan");
        for(unsigned i=0;i<s.eligible;++i) {
            Brain b;
            in>>b.info;
            for(auto& v:b.body) in>>v;
            for(auto& v:b.genes) in>>v;
            if(!in || !b.Valid() || !items.emplace(Identity(b),b).second)
                throw std::runtime_error("Corrupt observed genome");
        }
        in>>std::ws;
        if(!in.eof()) throw std::runtime_error("Unexpected selection data");
        if(resume) {last=t;live=s;}
        return items;
    }
    void Log() {
        namespace fs=std::filesystem;
        auto log=Write(root/"activity.tmp");
        log<<"world,too_young,too_few_meals,low_accuracy,invalid,repeats,unique_eligible,scans,elite,recent,experimental,reserve,admitted,removed,capacity_rejected,near_rejected,mean_pair_rms,recent_floor\n";
        for(auto& row:rows) {
            std::ostringstream out;
            out.imbue(std::locale::classic());
            out<<std::setprecision(17)<<row;
            auto line=out.str();
            std::replace(line.begin(),line.end(),' ',',');
            log<<line<<'\n';
        }
        log.close();
        fs::rename(root/"activity.tmp",root/"activity.csv");
    }
public:
    const SelectionStats& Live() const {return live;}
    const auto& History() const {return rows;}
    Selector(Path validation,const Ancestry::BrainLibrary& bank,uint64_t world):
        group(std::move(validation)),root(group/"Selection87"),serial(bank.NextId()) {
        namespace fs=std::filesystem;
        fs::create_directories(root);
        if(!bank.Summary().healthy) throw std::runtime_error("Archive unhealthy");
        if(!fs::exists(root/"initial.v1") && fs::is_regular_file("neuralings_brains.v1")) {
            fs::copy_file("neuralings_brains.v1",root/"initial.tmp",fs::copy_options::overwrite_existing);
            fs::rename(root/"initial.tmp",root/"initial.v1");
        }
        for(auto& b:bank.Entries()) Remember(b);
        Index();
        if(fs::exists(root/"activity.csv")) {
            std::ifstream in(root/"activity.csv");
            std::string line;
            if(!std::getline(in,line)) throw std::runtime_error("Cannot read selection log");
            while(std::getline(in,line)) {
                std::replace(line.begin(),line.end(),',',' ');
                std::istringstream fields(line);
                fields.imbue(std::locale::classic());
                SelectionStats row;
                if(!(fields>>row) || (!rows.empty() && rows.back().world>=row.world))
                    throw std::runtime_error("Malformed selection history");
                if(row.world>world) throw std::runtime_error("Selection history newer than save, restore matching backup");
                rows.push_back(row);
            }
        }
        live.world=world;
        current=Read(world,true);
    }
    bool Begin(uint64_t world,double t) {
        if(world!=live.world) {
            current.clear(); live={}; live.world=world; last=-1;
        }
        if(t<=last) return false;
        last=t; ++live.scans;
        return true;
    }
    bool Eligible(const Ancestry::Record& r,bool dead) {
        if(dead || !std::isfinite(r.fitness)) {++live.invalid;return false;}
        if(r.age<500) {++live.young;return false;}
        if(r.good<10) {++live.meals;return false;}
        if(r.Rate()<0.95) {++live.accuracy;return false;}
        if(!r.Eligible()) {++live.invalid;return false;}
        return true;
    }
    void Invalid() {++live.invalid;}
    void Observe(const Brain& b) {
        if(!b.Valid()) {Invalid();return;}
        auto [it,added]=current.emplace(Identity(b),b);
        if(added) ++live.eligible;
        else {
            ++live.duplicate;
            if(b.info.fitness>it->second.info.fitness) it->second=b;
        }
    }
    void SaveScan() {
        auto path=File(live.world);
        auto temp=path.string()+".tmp";
        auto out=Write(temp);
        out<<last<<' '<<live<<'\n';
        for(auto& [key,b]:current) {
            out<<b.info;
            for(auto v:b.body) out<<' '<<v;
            for(auto v:b.genes) out<<' '<<v;
            out<<'\n';
        }
        out.close();
        std::filesystem::rename(temp,path);
    }
    void Finish(Ancestry::BrainLibrary& bank) {
        namespace fs=std::filesystem;
        if(!rows.empty() && rows.back().world==live.world) return;
        Index();
        auto s=live;
        Pool pool=current;
        for(unsigned ago=1;ago<10 && ago<live.world;++ago) {
            for(auto& [k,b]:Read(live.world-ago)) {
                auto [pos,added]=pool.emplace(k,b);
                if(!added && b.info.fitness>pos->second.info.fitness) pos->second=b;
            }
        }
        std::set<Key> old,chosen;
        for(auto& b:bank.Entries()) old.insert(Identity(b));
        std::vector<Brain> selected;
        std::vector<std::string> categories;
        auto add=[&](Brain b,std::string label) {
            auto k=Identity(b);
            if(!chosen.insert(k).second) return false;
            auto it=historical.find(k);
            b.info.id=it==historical.end()?serial++:it->second.brain.info.id;
            if(!old.contains(k)) ++s.admitted;
            selected.push_back(b);
            categories.push_back(std::move(label));
            return true;
        };
        // Repeated validation of the same genome never increases its rank.
        std::vector<const Seen*> proven;
        for(auto& [k,h]:historical) if(h.wins>=0) proven.push_back(&h);
        auto score=[](const Seen* h) {
            return std::tuple(h->passed,h->wins,h->lifetime,h->brain.info.fitness);
        };
        std::stable_sort(proven.begin(),proven.end(),[&](auto a,auto b){return score(a)>score(b);});
        for(auto h:proven) {
            if(s.elite==50) break;
            if(add(h->brain,"elite")) ++s.elite;
        }
        std::vector<const Brain*> ranked;
        for(auto& [k,b]:pool) if(!chosen.contains(k)) ranked.push_back(&b);
        auto better=[](const Brain* a,const Brain* b){return a->info.fitness>b->info.fitness;};
        std::stable_sort(ranked.begin(),ranked.end(),better);
        size_t cursor=0;
        for(;cursor<ranked.size() && s.recent<30;++cursor) {
            auto b=ranked[cursor];
            if(add(*b,"recent")) {++s.recent; s.cutoff=b->info.fitness;}
        }
        // Farthest-first sampling. Prefer untested candidates beyond the RMS floor.
        struct Option {const Brain* brain; bool fresh; double distance;};
        std::vector<Option> options;
        for(;cursor<ranked.size();++cursor) {
            auto b=ranked[cursor];
            auto it=historical.find(Identity(*b));
            options.push_back({b,it==historical.end() || it->second.wins<0,
                               std::numeric_limits<double>::max()});
        }
        size_t measured=0;
        while(!options.empty()) {
            for(auto& opt:options)
                for(auto j=measured;j<selected.size();++j)
                    opt.distance=std::min(opt.distance,opt.brain->Distance(selected[j]));
            measured=selected.size();
            if(s.experimental==20 || measured>=Ancestry::Capacity) break;
            auto best=options.end();
            for(auto i=options.begin();i!=options.end();++i) {
                if(i->distance<Ancestry::MinRms) continue;
                if(best==options.end() || std::tie(i->fresh,i->distance)>std::tie(best->fresh,best->distance))
                    best=i;
            }
            if(best==options.end()) break;
            if(add(*best->brain,"experimental")) ++s.experimental;
            options.erase(best);
        }
        // Cold start and incomplete windows may leave vacancies. Label all backfills.
        for(auto& opt:options) {
            if(selected.size()>=Ancestry::Capacity) break;
            if(opt.distance>=Ancestry::MinRms && add(*opt.brain,"reserve")) ++s.reserve;
        }
        for(auto h:proven) {
            if(selected.size()>=Ancestry::Capacity) break;
            if(add(h->brain,"reserve")) ++s.reserve;
        }
        std::vector<const Brain*> prior;
        for(auto& b:bank.Entries()) prior.push_back(&b);
        std::stable_sort(prior.begin(),prior.end(),better);
        for(auto b:prior) {
            if(selected.size()>=Ancestry::Capacity) break;
            if(add(*b,"reserve")) ++s.reserve;
        }
        for(auto& opt:options) if(!chosen.contains(Identity(*opt.brain))) {
            if(opt.distance<Ancestry::MinRms) ++s.tooClose;
            else ++s.unselected;
        }
        for(auto& k:old) s.removed+=!chosen.contains(k);
        unsigned pairs=0;
        for(size_t i=0;i<selected.size();++i) {
            for(size_t j=0;j<i;++j) {
                s.diversity+=selected[i].Distance(selected[j]);
                ++pairs;
            }
        }
        if(pairs) s.diversity/=pairs;
        bank.ReplaceSelection(selected,serial);
        for(auto& b:selected) Remember(b);
        auto out=Write(root/"slots.tmp");
        out<<"brain_id,category,fitness\n";
        for(size_t i=0;i<selected.size();++i)
            out<<selected[i].info.id<<','<<categories[i]<<','<<selected[i].info.fitness<<'\n';
        out.close();
        fs::rename(root/"slots.tmp",root/("slots-"+std::to_string(live.world)+".csv"));
        rows.push_back(s);
        Log();
        if(live.world>10) fs::remove(File(live.world-10));
        std::cout<<"Selection world "<<s.world<<" | elite "<<s.elite<<" recent "<<s.recent
                 <<" diverse "<<s.experimental<<" reserve "<<s.reserve<<" admitted "<<s.admitted
                 <<" removed "<<s.removed<<std::endl;
    }
};
}
