#include "../Server/selection.hpp"
#include "../Networking/validation_status.hpp"
#include <chrono>
#include <cassert>

namespace fs=std::filesystem;
using namespace Ancestry;

BrainGenome make(int i,double fitness) {
    BrainGenome b;
    b.info={0,static_cast<uint32_t>(i),1,550,fitness,20,0};
    b.body={100,100,400,6,0,200,100,.5f,.01f,10,15,.8f};
    b.genes.fill(i*.05f);
    return b;
}
int main() {
    auto cwd=fs::current_path();
    auto parent=fs::temp_directory_path()/("selection-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    if(!fs::create_directory(parent)) return 1;
    fs::current_path(parent);
    BrainLibrary bank;
    for(int i=1;i<=100;++i) assert(bank.Consider(make(i,100000-i)));
    assert(bank.Save());
    fs::create_directories("validation/env-310/results");
    fs::copy_file("neuralings_brains.v1","validation/env-310/candidates.v1");
    {
        std::ofstream ranking("validation/env-310/results/rankings.csv");
        ranking<<"rank,brain_id,source_id,survived,survival_pct,mean_seconds,status\n";
        for(int i=100;i>=1;--i)
            ranking<<101-i<<','<<i<<','<<i<<",10,50,"<<i<<",fail\n";
    }
    {
        Lab::Selector selector("validation",bank,311);
        assert(selector.Begin(311,1000));
        auto r=make(800,1).info;
        r.age=499; assert(!selector.Eligible(r,false));
        r.age=550;r.good=9;assert(!selector.Eligible(r,false));
        r.good=11;r.bad=1;assert(!selector.Eligible(r,false));
        for(int i=101;i<=200;++i) selector.Observe(make(i,300-i));
        selector.Observe(make(101,1));
        selector.SaveScan();
    }
    {
        Lab::Selector selector("validation",bank,311);
        assert(!selector.Begin(311,1000));
        assert(selector.Live().eligible==100);
        selector.Finish(bank);
        auto a=selector.History().back();
        assert(a.elite==50 && a.recent==30 && a.experimental==20 && !a.reserve);
        assert(a.admitted==50 && a.removed==50 && a.unselected==50);
        assert(a.young==1 && a.meals==1 && a.accuracy==1 && a.duplicate==1);
        assert(a.diversity>0 && a.cutoff==170);
        assert(bank.Entries()[0].info.id==100);
        assert(bank.Entries()[49].info.id==51);
        assert(bank.Entries()[50].info.source==101 && bank.Entries()[50].info.fitness==199);
        assert(bank.Entries()[80].info.source==200);
        assert(BrainLibrary("validation/Selection87/initial.v1").Entries()[0].info.id==1);
        assert(BrainLibrary("validation/env-310/candidates.v1").Entries()[0].info.id==1);
    }
    BrainLibrary saved;
    assert(saved.Entries().size()==100);
    Lab::Selector resumed("validation",saved,312);
    assert(resumed.History().size()==1);
    for(unsigned w=312;w<=321;++w) {
        assert(resumed.Begin(w,1000*w));
        resumed.SaveScan();
        resumed.Finish(saved);
        auto a=resumed.History().back();
        if(w<321) assert(a.recent==30 && a.admitted==0 && a.experimental==20);
        else assert(a.recent==0 && a.experimental==0 && a.reserve==50);
    }
    Lab::Dashboard source,restored;
    source.selection=resumed.History();
    assert(restored.Decode(source.Encode()) && restored.selection.size()==11);
    assert(restored.selection.front().admitted==50 && restored.selection.back().world==321);
    Lab::Summary s;
    s.brains=100;s.reused=99;source.history.push_back(s);
    s.reused=100;for(int i=0;i<6;++i) source.history.push_back(s);
    assert(source.ReuseStreak()==6);
    source.history.back().reused=92;
    assert(!source.ReuseStreak());
    fs::current_path(cwd);
    fs::remove_all(parent);
    std::cout<<"Selection, historical rank, duplicate checks, metrics, expiry and restart: PASS\n";
}
