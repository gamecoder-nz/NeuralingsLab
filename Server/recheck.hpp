#pragma once
#include "brain_library.hpp"
#include <algorithm>
#include <sstream>
#include <stdexcept>

namespace Lab {
// Import only an unambiguous, completed checkpoint from the original experiment.
// The validator treats the copied candidates as a new queue item, with no old cache.
inline bool Import240(const std::filesystem::path& target, uint64_t liveWorld) {
    namespace fs=std::filesystem;
    auto dest=target/"env-240";
    if(fs::exists(dest/"candidates.v1")) return false;
    if(liveWorld<=240 || fs::exists(dest/"results"))
        throw std::runtime_error("Recheck needs a post-240 save and an unused World 240 slot.");
    std::vector<fs::path> choices;
    for(const auto& group:fs::directory_iterator(target.parent_path())) {
        if(!group.is_directory() || group.path()==target) continue;
        auto folder=group.path()/"env-240";
        if(!fs::is_regular_file(folder/"candidates.v1") ||
           !fs::is_regular_file(folder/"results"/"rankings.csv")) continue;
        std::ifstream in(group.path()/"history.csv");
        std::string line;
        while(std::getline(in,line)) {
            std::replace(line.begin(),line.end(),',',' ');
            std::istringstream fields(line);
            unsigned env,count,trials,alive,hit,hungry;
            if(fields>>env>>count>>trials>>alive>>hit>>hungry &&
               env==240 && count==100 && trials==2000 && alive==433 && hit==1459 && hungry==108) {
                choices.push_back(folder/"candidates.v1");
                break;
            }
        }
    }
    if(choices.size()!=1)
        throw std::runtime_error("Expected exactly one matching original World 240 archive. Run StartLab.cmd to skip recheck.");
    fs::create_directories(dest);
    auto temp=dest/"import.tmp";
    fs::copy_file(choices.front(),temp,fs::copy_options::overwrite_existing);
    Ancestry::BrainLibrary check(temp);
    if(!check.Summary().healthy || check.Entries().size()!=100)
        throw std::runtime_error("Original World 240 archive did not verify.");
    fs::rename(temp,dest/"candidates.v1");
    std::cout<<"Queued World 240 from "<<choices.front()<<". Original results unchanged.\n";
    return true;
}
}
