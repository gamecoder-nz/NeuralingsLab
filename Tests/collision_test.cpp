#include "../Server/diagnostics.hpp"
#include <cassert>
using namespace std::chrono_literals;
int main(int argc,char** argv) {
    if(argc>1) {
        auto rows=Lab::ReadCrashes(argv[1]);
        assert(rows.size()==917);
        int best=0;
        for(auto r:rows) if(r.id==3103) ++best;
        assert(best==3);
    }
    Lab::Recording movie;
    movie.width=100;movie.height=100;movie.cols=movie.rows=5;movie.cell=20;
    movie.grid.resize(25);movie.grid[2]=1;movie.grid[5]=1;
    movie.outcome=2;movie.sight=100;movie.frames.resize(31);
    for(auto& f:movie.frames) {f.X=20;f.Y=10;f.Speed=100;}
    movie.frames.back().X=36;
    movie.frames[1].Inputs[7]=.8f;
    auto& f=movie.frames.back();
    f.Inputs[0]=.5f; f.Inputs[4]=f.Inputs[10]=.9f;
    f.Outputs[0]=-.7f;f.Outputs[1]=-.6f;
    auto d=Lab::AnalyseImpact(movie);
    assert(d.cell==2 && d.vertex==0 && d.warning==30 && d.distance==20 && d.ray==3);
    assert(d.turn==.7f && d.brake==.6f && d.food && d.narrow);
    movie.frames[1].Inputs[7]=0;
    assert(!Lab::AnalyseImpact(movie).warning);
    movie.grid[2]=0;movie.grid[0]=1;f.X=97;
    assert(Lab::AnalyseImpact(movie).cell==0);
    Lab::CollisionStatus status,copy;
    status.standard.Add(d,100);
    assert(copy.Decode(status.Encode()) && copy.standard.count==1 && copy.standard.turn==1);
    assert(!copy.Decode({1,2}));
    auto group=fs::temp_directory_path()/("collision89-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    auto dir=group/"env-660";fs::create_directories(dir/"results");
    Ancestry::BrainLibrary bank(dir/"candidates.v1");
    BrainGenome b;
    b.info={0,13,600,500,100,19,1};
    b.body={100,100,400,6,0,200,100,.5f,.01f,10,15,.8f};
    assert(bank.Consider(b) && bank.Save());
    auto log=Output(dir/"results"/"trials.csv");
    log<<"brain_id,source_id,seed,outcome,seconds,good,bad\n";
    int count=0;
    for(unsigned seed=731001;seed<=731020;++seed) {
        auto t=TrialRunner::Run(b,seed,600);
        if(t.outcome!=Outcome::Collision) continue;
        ++count;
        log<<"1,13,"<<seed<<",collision,"<<t.Seconds()<<','<<t.good<<','<<t.bad<<'\n';
        if(count==1) {
            bool rejected=false;
            try {Lab::Reconstruct(b,{1,seed,t.ticks+1,t.good,t.bad},600);}
            catch(const std::exception&) {rejected=true;}
            assert(rejected);
        }
    }
    assert(count);log.close();
    auto independent=group/"Independent88"/"world-650";
    fs::create_directories(independent);
    fs::copy_file(dir/"candidates.v1",independent/"candidates.v1");
    fs::copy_file(dir/"results"/"trials.csv",independent/"trials.csv");
    for(int run=0;run<2;++run) {
        Lab::Diagnostics worker(group);
        Lab::CollisionStatus s;
        for(int i=0;i<3000;++i) {
            s=worker.Status();assert(!s.errors);
            if(s.holdout.world && s.standard.world) break;
            std::this_thread::sleep_for(10ms);
        }
        assert(s.baseline.count==unsigned(count) && s.holdout.count==s.baseline.count && s.standard.world==660);
        assert(s.baseline.unseen<s.baseline.count);
    }
    fs::remove_all(group);
}
