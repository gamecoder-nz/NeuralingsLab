#pragma once
#include "../Core/training_parameters.hpp"
#include "trial.hpp"
#include "../Server/brain_library.hpp"
#include <charconv>
#include <tuple>
#include <string_view>
#include <limits>

namespace fs = std::filesystem;
using Ancestry::BrainGenome;

struct Result {
    const BrainGenome* brain;
    int survived=0, starved=0, collisions=0, fed=0;
    long long good=0, bad=0;
    double seconds=0;
    void Add(const Trial& t) {
        survived += t.outcome==Outcome::Survived;
        starved += t.outcome==Outcome::Starvation;
        collisions += t.outcome==Outcome::Collision;
        fed += t.good>0;
        good+=t.good; bad+=t.bad; seconds+=t.Seconds();
    }
    double Accuracy() const { return good ? double(good)/(good+bad) : 0; }
    double MealsPerMinute() const { return seconds ? good*60.0/seconds : 0; }
    bool Pass(int count,int duration) const {
        return count>=20 && duration>=600 && 100u*survived>=count*Training::SurvivalPercent &&
               100u*fed>=count*Training::FedPercent && good+bad>0 && 100*good>=(good+bad)*Training::AccuracyPercent;
    }
    auto Rank() const {
        return std::tuple{survived,seconds,fed,Accuracy(),MealsPerMinute(),-collisions};
    }
};

inline std::ofstream Output(const fs::path& path) {
    std::ofstream file;
    file.exceptions(std::ios::badbit|std::ios::failbit);
    file.open(path);
    file.imbue(std::locale::classic());
    file << std::setprecision(12);
    return file;
}

inline void WriteValidated(const fs::path& dir, const std::vector<Result>& ranked,
                    int count, int duration) {
    const auto passed=std::count_if(ranked.begin(),ranked.end(),
        [&](const Result& r){return r.Pass(count,duration);});
    uint64_t highest=0;
    for (const auto& r : ranked) highest=std::max(highest,r.brain->info.id);
    auto temp=dir/"validated.tmp";
    auto file=Output(temp);
    file << std::setprecision(17) << "Neuralings-v1-13-17-3 " << highest+1 << ' ' << passed << '\n';
    for (auto& r : ranked) if (r.Pass(count,duration)) {
        file << r.brain->info;
        for (float v : r.brain->body) file << ' ' << v;
        for (float v : r.brain->genes) file << ' ' << v;
        file << '\n';
    }
    file.close();
    Ancestry::BrainLibrary check(temp);
    if (!check.Summary().healthy || check.Entries().size()!=static_cast<size_t>(passed))
        throw std::runtime_error("Archive verification failed");
    fs::rename(temp,dir/"validated_brains.v1");
    std::cout << passed << " of " << ranked.size() << " qualified.\n";
}

inline void Report(const fs::path& dir, std::vector<Result>& ranked, int count, int duration) {
    std::stable_sort(ranked.begin(),ranked.end(),[](const auto& a,const auto& b){return a.Rank()>b.Rank();});
    auto report=Output(dir/"rankings.csv");
    report<<"rank,brain_id,source_id,survived,survival_pct,mean_seconds,starvations,collisions,trials_fed,good,bad,accuracy_pct,good_per_minute,status\n";
    int rank=0;
    for (auto& r : ranked) {
        report << ++rank << ',' << r.brain->info.id << ',' << r.brain->info.source << ','
               << r.survived << ',' << 100.0*r.survived/count << ',' << r.seconds/count << ','
               << r.starved << ',' << r.collisions << ',' << r.fed << ',' << r.good << ',' << r.bad << ',';
        if (r.good+r.bad) report<<100*r.Accuracy();
        report << ',' << r.MealsPerMinute() << ','
               << (count<20 || duration<600 ? "practice" : r.Pass(count,duration)?"pass":"fail") << '\n';
    }
    report.close();
    if (count>=20 && duration>=600) WriteValidated(dir,ranked,count,duration);
    else std::cout<<"Practice run only. No validated archive created.\n";
}
