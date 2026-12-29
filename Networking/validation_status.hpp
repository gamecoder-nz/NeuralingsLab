#pragma once
#include "selection_stats.hpp"
#include <cstdint>
#include <sstream>
#include <iomanip>
#include <vector>
#include <locale>
#include <cmath>
#include <algorithm>

namespace Lab {
struct SeedStats {
    unsigned survived{},collision{},starvation{},early{};
};
struct Summary {
    uint64_t environment{};
    unsigned brains{}, trials{}, survived{}, collisions{}, starvation{}, passed{}, reused{};
    uint64_t bestId{};
    unsigned best{},topWins{},half{};
    double Survival() const { return 100.0*survived/trials; }
    unsigned Count() const {return trials/brains;}
    double Peak() const {return 100.*best/Count();}
    double Top() const {return 100.*topWins/(Count()*std::min(brains,10u));}
};
struct Dashboard {
    uint64_t active{}, next{};
    unsigned queued{}, done{}, total{}, promoted{}, errors{};
    std::vector<Summary> history;
    std::vector<SelectionStats> selection;
    unsigned ReuseStreak() const {
        unsigned n=0;
        for(auto i=history.rbegin();i!=history.rend() && i->reused==i->brains;++i) ++n;
        return n;
    }
    uint32_t firstSeed{};
    unsigned record{};
    std::vector<SeedStats> seeds;
    std::vector<uint8_t> Encode() const {
        std::ostringstream out;
        out.imbue(std::locale::classic());
        out<<"LAB87 "<<active<<' '<<next<<' '<<queued<<' '<<done<<' '<<total<<' '<<promoted<<' '<<errors<<' '<<history.size()<<'\n';
        for(auto s:history)
            out<<s.environment<<' '<<s.brains<<' '<<s.trials<<' '<<s.survived<<' '<<s.collisions<<' '
               <<s.starvation<<' '<<s.passed<<' '<<s.reused<<' '<<s.bestId<<' '<<s.best<<' '<<s.topWins<<' '<<s.half<<'\n';
        out<<firstSeed<<' '<<record<<' '<<seeds.size()<<'\n';
        for(auto s:seeds) out<<s.survived<<' '<<s.collision<<' '<<s.starvation<<' '<<s.early<<'\n';
        out<<selection.size()<<'\n';
        for(auto& s:selection) out<<s<<'\n';
        auto text=out.str();
        return {text.begin(),text.end()};
    }
    bool Decode(const std::vector<uint8_t>& bytes) {
        if(bytes.size()>65536) return false;
        std::istringstream in(std::string(bytes.begin(),bytes.end()));
        in.imbue(std::locale::classic());
        Dashboard d;
        unsigned n;
        std::string version;
        if(!(in>>version>>d.active>>d.next>>d.queued>>d.done>>d.total>>d.promoted>>d.errors>>n)
           || version!="LAB87" || n>100 || d.done>d.total) return false;
        for(unsigned i=0;i<n;++i) {
            Summary s;
            if(!(in>>s.environment>>s.brains>>s.trials>>s.survived>>s.collisions>>s.starvation>>s.passed>>s.reused
                 >>s.bestId>>s.best>>s.topWins>>s.half)
               || !s.brains || s.brains>100 || !s.trials || s.trials%s.brains || s.Count()>1000
               || uint64_t(s.survived)+s.collisions+s.starvation!=s.trials ||
               s.passed>s.brains || s.reused>s.brains || s.best>s.Count() ||
               s.topWins>s.survived || s.half>s.brains) return false;
            d.history.push_back(s);
        }
        if(!(in>>d.firstSeed>>d.record>>n) || n!=(d.history.empty()?0:d.history.back().Count()) || d.record>n) return false;
        for(unsigned i=0;i<n;++i) {
            SeedStats s;
            if(!(in>>s.survived>>s.collision>>s.starvation>>s.early) ||
               uint64_t(s.survived)+s.collision+s.starvation!=d.history.back().brains ||
               s.early>s.collision) return false;
            d.seeds.push_back(s);
        }
        if(!(in>>n) || n>100) return false;
        d.selection.resize(n);
        for(auto& row:d.selection) if(!(in>>row)) return false;
        in>>std::ws;
        if(!in.eof()) return false;
        *this=std::move(d);
        return true;
    }
};
}
