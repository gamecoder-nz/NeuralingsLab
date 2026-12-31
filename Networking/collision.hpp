#pragma once
#include "replay.hpp"
#include <numbers>
#include <sstream>
#include <locale>
#include <array>
#include <iomanip>

namespace Lab {
struct Impact {
    int cell=-1, vertex=-1, warning=0, ray=-1;
    float speed=0, previous=0, distance=-1, turn=0, brake=0, turnCost=0;
    bool food=false, narrow=false;
};

// The input/output stored in frame i was computed at the pose in frame i-1.
// A warning is a return from the actual struck cell, not any nearby wall.
inline Impact AnalyseImpact(const Recording& r) {
    if(r.outcome!=2 || r.frames.size()<2) throw std::runtime_error("Expected collision frames");
    auto index=[&](float x,float y) {
        auto wrap=[&](float v,float extent,int n) {
            v=std::fmod(v,extent);
            if(v<0) v+=extent;
            return std::clamp(int(v/r.cell),0,n-1);
        };
        return wrap(y,r.height,r.rows)*r.cols+wrap(x,r.width,r.cols);
    };
    Impact d;
    const int last=int(r.frames.size())-1;
    auto& f=r.frames.back();
    d.speed=f.Speed; d.previous=r.frames[last-1].Speed;
    float c=std::cos(f.Heading),s=std::sin(f.Heading);
    for(int v=0;v<3;++v) {
        float x=v?-5.f:5.f,y=v==0?0.f:v==1?3.f:-3.f;
        int k=index(f.X+(x*c-y*s),f.Y+(x*s+y*c));
        if(r.grid.at(k)) {d.cell=k;d.vertex=v;break;}
    }
    if(d.cell<0) throw std::runtime_error("No contact vertex");
    for(int i=std::max(1,last-119);i<=last;++i) {
        auto& a=r.frames[i-1]; auto& b=r.frames[i];
        if(!d.warning) {
            float best=r.sight+1;
            for(int j=0;j<7;++j) {
                if(!(b.Inputs[4+j]>0)) continue;
                // Core raycasts in whole world units.
                float dist=std::round((1-b.Inputs[4+j])*r.sight);
                float angle=a.Heading+float(30*(j-3))*std::numbers::pi_v<float>/180.f;
                if(dist<best && index(a.X+std::cos(angle)*dist,a.Y+std::sin(angle)*dist)==d.cell) {
                    best=dist; d.warning=last-i+1; d.distance=dist; d.ray=j;
                }
            }
        }
        if(last-i<30) {
            d.turn=std::max(d.turn,std::abs(b.Outputs[0]));
            // Braking opposes current travel. Negative acceleration in reverse
            // increases speed and must not be counted as braking.
            if(a.Speed!=0) d.brake=std::max(d.brake,a.Speed<0?b.Outputs[1]:-b.Outputs[1]);
            d.turnCost+=std::abs(b.Outputs[0])/60.f;
            d.food|=b.Inputs[0]>0 || b.Inputs[1]!=0;
            auto close=[&](float p){return p>0 && (1-p)*r.sight<=1.5f*r.cell;};
            d.narrow|=close(b.Inputs[4]) && close(b.Inputs[10]);
        }
    }
    return d;
}
struct CollisionSummary {
    unsigned world{},independent{},count{},unseen{},late{},turn{},brake{},food{},narrow{},reverseHits{};
    double speed{},lead{},distance{},cost{};
    void Add(const Impact& d,float penalty) {
        ++count; reverseHits+=d.speed<0; speed+=std::abs(d.speed); cost+=d.turnCost*penalty;
        if(d.warning) {lead+=d.warning/60.;distance+=d.distance;late+=d.warning<=15;}
        else ++unseen;
        turn+=d.turn>=.25f; brake+=d.brake>=.25f; food+=d.food; narrow+=d.narrow;
    }
    void Write(std::ostream& out) const {
        out<<world<<' '<<independent<<' '<<count<<' '<<unseen<<' '<<late<<' '<<turn<<' '
           <<brake<<' '<<food<<' '<<narrow<<' '<<std::setprecision(16)<<speed<<' '<<lead<<' '<<distance<<' '<<cost<<' '<<reverseHits<<'\n';
    }
    bool Read(std::istream& in) {
        return (in>>world>>independent>>count>>unseen>>late>>turn>>brake>>food>>narrow
                >>speed>>lead>>distance>>cost>>reverseHits) && reverseHits<=count && independent<=1 && unseen<=count && late<=count-unseen
                && turn<=count && brake<=count && food<=count && narrow<=count;
    }
};
struct CollisionStatus {
    unsigned active{},independent{},done{},total{},errors{};
    CollisionSummary baseline,standard,holdout;
    Bytes Encode() const {
        std::ostringstream out; out.imbue(std::locale::classic());
        out<<active<<' '<<independent<<' '<<done<<' '<<total<<' '<<errors<<'\n';
        baseline.Write(out);standard.Write(out);holdout.Write(out);
        auto s=out.str();return {s.begin(),s.end()};
    }
    bool Decode(const Bytes& data) {
        if(data.size()>2048) return false;
        std::istringstream in(std::string(data.begin(),data.end()));in.imbue(std::locale::classic());
        CollisionStatus s;
        if(!(in>>s.active>>s.independent>>s.done>>s.total>>s.errors)||s.done>s.total||s.independent>1||
            !s.baseline.Read(in)||!s.standard.Read(in)||!s.holdout.Read(in)) return false;
        in>>std::ws;if(!in.eof()) return false;
        *this=s;return true;
    }
};
}
