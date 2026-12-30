#pragma once
#include <cstdint>
#include <sstream>
#include <string>
#include <vector>
#include <locale>
namespace Lab {
struct Score {
    uint64_t id{};
    unsigned survived{},hits{},starved{},fed{},good{},bad{};
    bool passed{};
    double Accuracy() const {return good ? 100.*good/(double(good)+bad) : 0;}
};
struct Independent {
    uint64_t world{},active{},next{};
    unsigned done{},total{},unique{},errors{},seed{};
    std::vector<Score> scores;
    std::vector<uint8_t> Encode() const {
        std::ostringstream out;
        out.imbue(std::locale::classic());
        out<<world<<' '<<active<<' '<<next<<' '<<done<<' '<<total<<' '<<unique<<' '<<errors<<' '<<seed<<' '<<scores.size()<<'\n';
        for(auto r:scores) out<<r.id<<' '<<r.survived<<' '<<r.hits<<' '<<r.starved<<' '
            <<r.fed<<' '<<r.good<<' '<<r.bad<<' '<<r.passed<<'\n';
        auto str=out.str();return {str.begin(),str.end()};
    }
    bool Decode(const std::vector<uint8_t>& bytes) {
        if(bytes.size()>4096) return false;
        std::istringstream in(std::string(bytes.begin(),bytes.end()));
        in.imbue(std::locale::classic());
        Independent d;
        unsigned n;
        if(!(in>>d.world>>d.active>>d.next>>d.done>>d.total>>d.unique>>d.errors>>d.seed>>n) ||
           n>10 || d.total>1000 || d.done>d.total) return false;
        d.scores.resize(n);
        for(auto& r:d.scores)
            if(!(in>>r.id>>r.survived>>r.hits>>r.starved>>r.fed>>r.good>>r.bad>>r.passed)
               || !r.id || uint64_t(r.survived)+r.hits+r.starved!=100 || r.fed>100) return false;
        in>>std::ws;
        if(!in.eof()) return false;
        *this=std::move(d);
        return true;
    }
};
}
