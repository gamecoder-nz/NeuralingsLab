// Paired counterfactual check. Neither run is eligible for selection or promotion.
#include "report.hpp"
#include <iostream>

static const char* Label(Outcome outcome) {
    return outcome==Outcome::Survived?"survived":outcome==Outcome::Collision?"collision":"starvation";
}
int main(int argc,char** argv) try {
    if(argc>3 || (argc>1 && std::string_view(argv[1])=="--help")) {
        std::cout<<"NeuralingsCompare [archive.v1] [new_output_directory]\n";
        return argc>3?1:0;
    }
    const fs::path source=argc>1?argv[1]:"Training/Reverse90/starting_brains.v1";
    if(!fs::is_regular_file(source)) throw std::runtime_error("Specify a saved candidate archive or launch the reverse server once first.");
    fs::path dir;
    if(argc>2) dir=argv[2];
    else for(unsigned i=1;;++i) {
        dir="MovementComparison-"+std::to_string(i);
        if(!fs::exists(dir)) break;
    }
    if(!fs::create_directories(dir)) throw std::runtime_error("Choose an unused output folder");
    fs::copy_file(source,dir/"source.v1");
    Ancestry::BrainLibrary bank(dir/"source.v1");
    if(!bank.Summary().healthy || bank.Entries().empty()) throw std::runtime_error("Invalid or empty comparison archive");
    std::cout<<"Writing paired results to "<<fs::absolute(dir)<<std::endl;
    auto pairs=Output(dir/"pairs.csv");
    pairs<<"brain_id,seed,forward_outcome,reverse_outcome,forward_seconds,reverse_seconds,forward_good,reverse_good,forward_bad,reverse_bad,seconds_reversing,reverse_at_collision\n";
    auto stats=Output(dir/"summary.csv");
    stats<<"brain_id,trials,forward_survived,reverse_survived,forward_collisions,reverse_collisions,forward_starved,reverse_starved,forward_fed,reverse_fed,gained_survivals,lost_survivals,trials_reversed,reverse_impacts\n";
    struct Counts {
        Result a{},b{};
        unsigned gained{},lost{},used{},backHits{};
        void Add(Trial x,Trial y,unsigned backwards,bool backHit) {
            a.Add(x); b.Add(y);
            gained+=x.outcome!=Outcome::Survived && y.outcome==Outcome::Survived;
            lost+=x.outcome==Outcome::Survived && y.outcome!=Outcome::Survived;
            used+=backwards!=0; backHits+=backHit;
        }
        void Write(std::ostream& out) const {
            out<<','<<a.survived+a.collisions+a.starved<<','<<a.survived<<','<<b.survived<<','
               <<a.collisions<<','<<b.collisions<<','<<a.starved<<','<<b.starved<<','<<a.fed<<','<<b.fed
               <<','<<gained<<','<<lost<<','<<used<<','<<backHits<<'\n';
        }
    } total;
    unsigned n=0;
    for(const auto& original:bank.Entries()) {
        auto a=original,b=original;
        a.body[4]=0;b.body[4]=Config{}.Neuralings.MinSpeed;
        Counts row;
        for(unsigned i=0;i<Training::Trials;++i) {
            auto seed=Training::Seed+i;
            auto x=TrialRunner::Run(a,seed,Training::Seconds);
            unsigned backwards=0;
            bool reversing=false;
            auto y=TrialRunner::Trace(b,seed,Training::Seconds,[&](int tick,const World&,const Neuraling& agent){
                reversing=agent.GetSpeed()<0;
                backwards+=tick>0 && reversing && !agent.IsDead();
            });
            bool backHit=y.outcome==Outcome::Collision && reversing;
            row.Add(x,y,backwards,backHit); total.Add(x,y,backwards,backHit);
            pairs<<original.info.id<<','<<seed<<','<<Label(x.outcome)<<','<<Label(y.outcome)<<','
                 <<x.Seconds()<<','<<y.Seconds()<<','<<x.good<<','<<y.good<<','<<x.bad<<','<<y.bad<<','
                 <<backwards/60.<<','<<backHit<<'\n';
        }
        stats<<original.info.id;row.Write(stats);
        std::cout<<++n<<"/"<<bank.Entries().size()<<" brain "<<original.info.id<<" survived "
                 <<row.a.survived<<" forward, "<<row.b.survived<<" reverse enabled"<<std::endl;
    }
    stats<<"ALL";total.Write(stats);stats.close();pairs.close();
    std::cout<<"Matched trials: "<<bank.Entries().size()*Training::Trials
             <<". Survivals gained: "<<total.gained<<". Lost: "<<total.lost<<".\n";
    return 0;
} catch(const std::exception& e) {
    std::cerr<<"Comparison failed: "<<e.what()<<'\n';return 1;
}
