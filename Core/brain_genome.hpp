#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <locale>
#include <sstream>
#include <stdexcept>
#include <vector>

namespace Ancestry {
inline constexpr unsigned Capacity = 100;
inline constexpr double Interval = 300.0;
inline constexpr double MinRms = 0.025;

struct Record {
    uint64_t id{};
    uint32_t source{};
    double time{}, age{}, fitness{};
    int good{}, bad{};
    double Rate() const { return good / std::max(1.0, double(good) + bad); }
    bool Eligible() const {
        return std::isfinite(time) && time >= 0 && std::isfinite(age) &&
               age >= 500 && std::isfinite(fitness) && good >= 10 &&
               bad >= 0 && Rate() >= 0.95;
    }
};
inline std::ostream& operator<<(std::ostream& o, const Record& r) {
    return o << r.id << ' ' << r.source << ' ' << r.time << ' ' << r.age
             << ' ' << r.fitness << ' ' << r.good << ' ' << r.bad;
}
inline std::istream& operator>>(std::istream& i, Record& r) {
    return i >> r.id >> r.source >> r.time >> r.age >> r.fitness >> r.good >> r.bad;
}
struct BrainGenome {
    Record info;
    // 13-17-3, Eigen native W1,B1,W2,B2 order.
    std::array<float,292> genes{};
    // sight, start speed, acceleration, turning, min/max speed, max energy,
    // basic metabolism, sprint cost, eating speed, eating distance, hunger threshold
    std::array<float,12> body{};
    bool Valid() const {
        auto finite = [](float f){ return std::isfinite(f); };
        return info.Eligible() && std::all_of(genes.begin(), genes.end(), finite)
             && std::all_of(body.begin(), body.end(), finite);
    }
    double Distance(const BrainGenome& b) const {
        double sum = 0;
        for (size_t i=0; i<genes.size(); ++i) {
            double d = double(genes[i]) - b.genes[i];
            sum += d*d;
        }
        return std::sqrt(sum / genes.size());
    }
};
struct Catalogue {
    bool healthy = true;
    std::vector<Record> rows;
    std::vector<uint8_t> Encode() const {
        std::ostringstream out;
        out.imbue(std::locale::classic());
        out << std::setprecision(17) << 1 << ' ' << healthy << ' ' << rows.size() << '\n';
        for (auto& r : rows) out << r << '\n';
        const auto text = out.str();
        return {text.begin(), text.end()};
    }
    bool Decode(const std::vector<uint8_t>& bytes) {
        if (bytes.size()>65536) return false;
        std::istringstream in(std::string(bytes.begin(),bytes.end()));
        in.imbue(std::locale::classic());
        unsigned version,count;
        Catalogue tmp;
        if (!(in >> version >> tmp.healthy >> count) || version!=1 || count>Capacity) return false;
        for (unsigned n=0; n<count; ++n) {
            Record r;
            if (!(in >> r) || !r.Eligible() || !r.id) return false;
            tmp.rows.push_back(r);
        }
        in >> std::ws;
        if (!in.eof()) return false;
        *this = std::move(tmp);
        return true;
    }
};
}
