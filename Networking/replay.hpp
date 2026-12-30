#pragma once
#include "../Core/world_snapshot.hpp"
#include <cstring>
#include <cmath>
#include <stdexcept>
#include <type_traits>
#include <algorithm>

namespace Lab {
using Bytes=std::vector<uint8_t>;
struct ReplayKey {
    uint32_t world{},brain{},seed{},independent{};
};
struct MealFrame {
    uint32_t tick{};
    std::vector<FoodSnapshot> food;
};
struct Recording {
    ReplayKey key{};
    float width{},height{},sight{};
    int32_t cols{},rows{},cell{},outcome{};
    std::vector<uint8_t> grid;
    std::vector<NeuralingSnapshot> frames;
    std::vector<MealFrame> changes;
    const auto& FoodAt(unsigned tick) const {
        auto it=std::upper_bound(changes.begin(),changes.end(),tick,
            [](auto n,const MealFrame& m){return n<m.tick;});
        return std::prev(it)->food;
    }
    Bytes Encode() const {
        Bytes bytes;
        auto put=[&](auto value) {
            static_assert(std::is_trivially_copyable_v<decltype(value)>);
            auto pos=bytes.size();
            bytes.resize(pos+sizeof(value));
            std::memcpy(bytes.data()+pos,&value,sizeof(value));
        };
        auto array=[&](const auto& a) {
            put(uint32_t(a.size()));
            auto pos=bytes.size(),n=a.size()*sizeof(a.front());
            if(pos+n>48*1024*1024) throw std::length_error("Replay too large");
            bytes.resize(pos+n);
            if(n) std::memcpy(bytes.data()+pos,a.data(),n);
        };
        put(key);put(width);put(height);put(sight);put(cols);put(rows);put(cell);put(outcome);
        array(grid);array(frames);put(uint32_t(changes.size()));
        for(auto& m:changes) {put(m.tick);array(m.food);}
        return bytes;
    }
    bool Decode(const Bytes& bytes) {
        size_t pos=0;
        auto read=[&](auto& v) {
            if(bytes.size()-pos<sizeof(v)) return false;
            std::memcpy(&v,bytes.data()+pos,sizeof(v));pos+=sizeof(v);return true;
        };
        auto array=[&](auto& a,uint32_t maxCount) {
            uint32_t count;
            if(!read(count)||count>maxCount||count>(bytes.size()-pos)/sizeof(a.front())) return false;
            size_t n=count*sizeof(a.front());
            a.resize(count);
            if(n) std::memcpy(a.data(),bytes.data()+pos,n);
            pos+=n;
            return true;
        };
        Recording rec;
        uint32_t count;
        if(!read(rec.key)||!read(rec.width)||!read(rec.height)||!read(rec.sight)||!read(rec.cols)||
           !read(rec.rows)||!read(rec.cell)||!read(rec.outcome)||rec.outcome<0||rec.outcome>2||
           !(rec.width>0 && rec.width<=100000 && rec.height>0 && rec.height<=100000 &&
             rec.sight>0 && rec.sight<=10000) ||rec.cell<1||rec.cell>100000||rec.cols<=0||rec.rows<=0||
           !array(rec.grid,1000000)||uint64_t(rec.cols)*rec.rows!=rec.grid.size()||
           !array(rec.frames,216001)||rec.frames.size()<2||!read(count)||!count||count>rec.frames.size()) return false;
        for(auto& f:rec.frames) {
            if(!(f.X>=0&&f.X<=rec.width&&f.Y>=0&&f.Y<=rec.height&&std::isfinite(f.Heading))) return false;
            for(float v:f.Inputs) if(!std::isfinite(v)) return false;
        }
        while(count--) {
            MealFrame m;
            if(!read(m.tick)||m.tick>=rec.frames.size() ||
              (rec.changes.empty()?m.tick!=0:m.tick<=rec.changes.back().tick) || !array(m.food,100000)) return false;
            for(auto& item:m.food) if(!(item.X>=0&&item.X<=rec.width&&item.Y>=0&&item.Y<=rec.height)) return false;
            rec.changes.push_back(std::move(m));
        }
        if(pos!=bytes.size()) return false;
        *this=std::move(rec);return true;
    }
};
}
