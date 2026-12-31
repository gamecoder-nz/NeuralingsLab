#pragma once
#include "brain_library.hpp"
#include "../Core/parameters.hpp"

namespace Lab {
// Branch only once. No previous-world validation, selection or production
// records are eligible for the reverse experiment.
inline std::filesystem::path ReverseRun(const std::filesystem::path& training,bool fresh) {
    namespace fs=std::filesystem;
    auto root=training/"Reverse90";
    const auto save="neuralings_save.json";
    const auto brains="neuralings_brains.v1";
    if(fresh && fs::exists(training) && !fs::is_empty(training))
        throw std::runtime_error("--new requires an empty Training folder.");
    if(fs::exists(root)) {
        if(!fs::is_regular_file(root/save))
            throw std::runtime_error("Existing Reverse90 run has no save. Restore its backup before continuing.");
        return root;
    }
    if(!fresh && !fs::is_regular_file(training/save))
        throw std::runtime_error("Missing Training/neuralings_save.json. Use --new only for a fresh run.");
    fs::create_directories(training);
    const auto stage=training/"Reverse90.pending";
    if(!fs::create_directory(stage))
        throw std::runtime_error("Inspect and move the unfinished Reverse90.pending directory before retrying.");
    try {
        if(!fresh) {
            fs::copy_file(training/save,stage/save);
            if(fs::is_regular_file(training/brains)) {
                Ancestry::BrainLibrary original(training/brains);
                if(!original.Summary().healthy) throw std::runtime_error("Unreadable source brain library");
                fs::copy_file(training/brains,stage/"starting_brains.v1");
                auto candidates=original.Entries();
                for(auto& b:candidates) b.body[4]=Config{}.Neuralings.MinSpeed;
                Ancestry::BrainLibrary converted(stage/brains);
                converted.ReplaceSelection(candidates,original.NextId());
                Ancestry::BrainLibrary check(stage/brains);
                if(!check.Summary().healthy || check.NextId()!=original.NextId() ||
                   check.Entries().size()!=candidates.size()) throw std::runtime_error("Reverse archive verification failed");
                for(size_t i=0;i<candidates.size();++i) {
                    auto& a=check.Entries()[i];auto& b=candidates[i];
                    if(a.info.id!=b.info.id || a.body!=b.body || a.genes!=b.genes)
                        throw std::runtime_error("Reverse genome verification failed");
                }
            } else if(fs::exists(training/"neuralings_brains.v1.bak"))
                throw std::runtime_error("Original archive missing. Restore neuralings_brains.v1 before branching.");
        }
        fs::rename(stage,root);
    } catch(...) {
        std::error_code ec; fs::remove_all(stage,ec);
        throw;
    }
    return root;
}
}
