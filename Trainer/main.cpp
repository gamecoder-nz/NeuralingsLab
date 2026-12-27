#include "report.hpp"
unsigned Number(std::string_view arg,unsigned max) {
    unsigned x=0;
    auto end=arg.data()+arg.size();
    const auto result=std::from_chars(arg.data(),end,x);
    if (result.ec!=std::errc{} || result.ptr!=end || !x || x>max)
        throw std::runtime_error("Invalid numeric option");
    return x;
}
int main(int argc,char** argv) try {
    if (argc<2 || std::string_view(argv[1])=="--help") {
        std::cout<<"NeuralingsTrainer <archive> [--output NEW_FOLDER] [--seed N] [--trials 1..1000] [--seconds 1..3600]\n";
        return argc<2 ? 1:0;
    }
    const fs::path source=argv[1];
    fs::path dir;
    int count=20,duration=600;
    uint32_t seed=731001;
    for (int i=2;i<argc;i+=2) {
        if (i+1>=argc) throw std::runtime_error("Missing option value");
        std::string_view key=argv[i];
        if (key=="--output") dir=argv[i+1];
        else if (key=="--seed") seed=Number(argv[i+1],4294966000u);
        else if (key=="--trials") count=Number(argv[i+1],1000);
        else if (key=="--seconds") duration=Number(argv[i+1],3600);
        else throw std::runtime_error("Unknown option");
    }
    if (!fs::is_regular_file(source)) throw std::runtime_error("Cannot find the input archive");
    if (dir.empty()) {
        for (int i=1;;++i) {
            dir="TrainerResults_"+std::to_string(i);
            if (!fs::exists(dir)) break;
        }
    }
    if (!fs::create_directories(dir)) throw std::runtime_error("Use a new output folder");
    // Evaluate a frozen copy. The library's recovery logic never runs on the source.
    fs::copy_file(source,dir/"candidates.v1");
    Ancestry::BrainLibrary library(dir/"candidates.v1");
    if (!library.Summary().healthy || library.Entries().empty())
        throw std::runtime_error("Invalid or empty candidate archive");
    const Config config;
    auto settings=Output(dir/"run.txt");
    settings << "Candidates " << library.Entries().size() << "\nFirst seed " << seed
             << "\nTrials per brain " << count << "\nSeconds " << duration
             << "\nTicks per second 60\nFood " << config.World.FoodAmount
             << "\nWorld " << config.World.Dimensions.x() << " x " << config.World.Dimensions.y()
             << "\nObstacle chance " << config.World.ObstacleChance
             << "\nCell size " << config.World.CellSize << "\nFood energy " << config.Simulation.FoodEnergyBonus
             << "\nOne agent per trial. Pass requires >=20 trials of >=600s, " << Training::SurvivalPercent << "% survival, "
             << Training::FedPercent << "% trials with a good meal and " << Training::AccuracyPercent << "% meal accuracy.\n";
    settings.close();
    auto log=Output(dir/"trials.csv");
    log << "brain_id,source_id,seed,outcome,seconds,good,bad\n";
    std::vector<Result> ranked;
    std::cout << fs::absolute(dir) << "\n" << library.Entries().size()*count << " trials, "
              << config.World.FoodAmount << " food per world\n";
    for (const auto& b : library.Entries()) {
        Result r{&b};
        for (int i=0;i<count;++i) {
            auto t=TrialRunner::Run(b,seed+i,duration);
            r.Add(t);
            log << b.info.id << ',' << b.info.source << ',' << seed+i << ','
                << (t.outcome==Outcome::Survived?"survived":t.outcome==Outcome::Collision?"collision":"starvation")
                << ',' << t.Seconds() << ',' << t.good << ',' << t.bad << '\n';
        }
        log.flush();
        ranked.push_back(r);
        std::cout << ranked.size() << "/" << library.Entries().size() << " brain " << b.info.id
                  << " survived " << r.survived << "/" << count << std::endl;
    }
    log.close();
    Report(dir,ranked,count,duration);
    return 0;
} catch (const std::exception& e) {
    std::cerr << "Trainer error: " << e.what() << '\n';
    return 1;
}
