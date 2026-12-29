#pragma once
#include "../Core/brain_genome.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>

namespace Ancestry {
class BrainLibrary {
    std::filesystem::path path;
    std::vector<BrainGenome> entries;
    uint64_t next = 1;
    bool healthy = true, dirty = false, locked = false;
    void Read(std::istream& in) {
        in.imbue(std::locale::classic());
        std::string magic;
        unsigned count;
        uint64_t serial;
        if (!(in >> magic >> serial >> count) || magic!="Neuralings-v1-13-17-3" ||
            count>Capacity || serial==0) throw std::runtime_error("Invalid library header");
        std::set<uint64_t> ids;
        std::vector<BrainGenome> restored(count);
        for (auto& b : restored) {
            in >> b.info;
            for (auto& v : b.body) in >> v;
            for (auto& v : b.genes) in >> v;
            if (!in || !b.Valid() || !b.info.id || b.info.id>=serial ||
                !ids.insert(b.info.id).second) throw std::runtime_error("Invalid genome");
        }
        in >> std::ws;
        if (!in.eof()) throw std::runtime_error("Unexpected library data");
        entries.swap(restored);
        next = serial;
    }
public:
    explicit BrainLibrary(std::filesystem::path file="neuralings_brains.v1") : path(file) {
        try {
            if (!std::filesystem::exists(path)) {
                if (std::filesystem::exists(path.string()+".bak"))
                    std::filesystem::copy_file(path.string()+".bak", path);
                else return;
            }
            std::ifstream input(path);
            Read(input);
        } catch (const std::exception& e) {
            std::cerr << "Brain collection disabled. Check archive and .bak: " << e.what() << '\n';
            locked = true;
            healthy = false;
        }
    }
    uint64_t NextId() const {return next;}
    void ReplaceSelection(std::vector<BrainGenome> selected, uint64_t serial) {
        if(locked || selected.size()>Capacity || serial<next)
            throw std::runtime_error("Invalid selection state");
        std::set<uint64_t> ids;
        for(auto& b:selected) if(!b.Valid() || !b.info.id || b.info.id>=serial ||
                                    !ids.insert(b.info.id).second)
            throw std::runtime_error("Invalid candidate or duplicate ID");
        entries=std::move(selected);
        next=serial;
        dirty=true;
        if(!Save()) throw std::runtime_error("Cannot persist selected candidates");
    }
    const auto& Entries() const { return entries; }
    Catalogue Summary() const {
        Catalogue result;
        result.healthy = healthy;
        for (auto& b : entries) result.rows.push_back(b.info);
        std::sort(result.rows.begin(),result.rows.end(),
            [](auto& a, auto& b){ return a.fitness>b.fitness; });
        return result;
    }
    bool Consider(BrainGenome b) {
        if (locked || !b.Valid()) return false;
        auto slot = entries.end();
        for (auto it=entries.begin(); it!=entries.end(); ++it) {
            const auto distance = b.Distance(*it);
            if (distance >= MinRms) continue;
            if (distance==0) {
                if (b.info.fitness <= it->info.fitness) return false;
                b.info.id = it->info.id;
                *it = b;
                dirty = true;
                return true;
            }
            // Don't introduce a near duplicate of a second retained brain.
            if (slot!=entries.end() || b.info.fitness<=it->info.fitness) return false;
            slot = it;
        }
        if (slot==entries.end() && entries.size()>=Capacity) {
            slot = std::min_element(entries.begin(),entries.end(),
                [](auto& a,auto& c){ return a.info.fitness<c.info.fitness; });
            if (b.info.fitness<=slot->info.fitness) return false;
        }
        b.info.id = next++;
        if (slot==entries.end()) entries.push_back(b);
        else *slot = b;
        dirty = true;
        return true;
    }
    bool Save() {
        if (locked || !dirty) return healthy;
        try {
            auto temp = path.string()+".tmp";
            std::ofstream out(temp, std::ios::trunc);
            out.exceptions(std::ios::failbit | std::ios::badbit);
            out.imbue(std::locale::classic());
            out << std::setprecision(17) << "Neuralings-v1-13-17-3 " << next << ' ' << entries.size() << '\n';
            for (auto& b : entries) {
                out << b.info;
                for (auto v : b.body) out << ' ' << v;
                for (auto v : b.genes) out << ' ' << v;
                out << '\n';
            }
            out.close();
            if (std::filesystem::exists(path))
                std::filesystem::copy_file(path, path.string()+".bak",
                    std::filesystem::copy_options::overwrite_existing);
            std::filesystem::rename(temp,path);
            healthy = true;
            dirty = false;
        } catch (const std::exception& e) {
            healthy = false;
            std::cerr << "Brain archive write failed: " << e.what() << '\n';
        }
        return healthy;
    }
};
}
