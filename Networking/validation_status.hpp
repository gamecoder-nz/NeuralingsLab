#pragma once
#include <cstdint>
#include <sstream>
#include <iomanip>
#include <vector>
#include <locale>
#include <cmath>

namespace Lab {
struct Summary {
    uint64_t environment{};
    unsigned brains{}, trials{}, survived{}, collisions{}, starvation{}, passed{}, reused{};
    double Survival() const { return 100.0*survived/trials; }
};
struct Dashboard {
    uint64_t active{}, next{};
    unsigned queued{}, done{}, total{}, promoted{}, errors{};
    std::vector<Summary> history;
    std::vector<uint8_t> Encode() const {
        std::ostringstream out;
        out.imbue(std::locale::classic());
        out<<active<<' '<<next<<' '<<queued<<' '<<done<<' '<<total<<' '<<promoted<<' '<<errors<<' '<<history.size()<<'\n';
        for(auto s:history)
            out<<s.environment<<' '<<s.brains<<' '<<s.trials<<' '<<s.survived<<' '<<s.collisions<<' '
               <<s.starvation<<' '<<s.passed<<' '<<s.reused<<'\n';
        auto text=out.str();
        return {text.begin(),text.end()};
    }
    bool Decode(const std::vector<uint8_t>& bytes) {
        if(bytes.size()>32768) return false;
        std::istringstream in(std::string(bytes.begin(),bytes.end()));
        in.imbue(std::locale::classic());
        Dashboard d;
        unsigned n;
        if(!(in>>d.active>>d.next>>d.queued>>d.done>>d.total>>d.promoted>>d.errors>>n)
           || n>100 || d.done>d.total) return false;
        for(unsigned i=0;i<n;++i) {
            Summary s;
            if(!(in>>s.environment>>s.brains>>s.trials>>s.survived>>s.collisions>>s.starvation>>s.passed>>s.reused)
               || !s.trials || uint64_t(s.survived)+s.collisions+s.starvation!=s.trials ||
               s.passed>s.brains || s.reused>s.brains) return false;
            d.history.push_back(s);
        }
        in>>std::ws;
        if(!in.eof()) return false;
        *this=std::move(d);
        return true;
    }
};
}
