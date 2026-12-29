#pragma once
#include <cmath>
#include <cstdint>
#include <istream>
#include <ostream>

namespace Lab {
// The first seven counters count scan observations, including repeat sightings.
// The last three count distinct genomes in the rolling selection pool.
struct SelectionStats {
    uint64_t world{};
    unsigned young{},meals{},accuracy{},invalid{},duplicate{},eligible{},scans{};
    unsigned elite{},recent{},experimental{},reserve{},admitted{},removed{};
    unsigned unselected{},tooClose{};
    double diversity{},cutoff{};
    unsigned Size() const { return elite+recent+experimental+reserve; }
};
inline std::ostream& operator<<(std::ostream& o,const SelectionStats& s) {
    return o<<s.world<<' '<<s.young<<' '<<s.meals<<' '<<s.accuracy<<' '<<s.invalid<<' '
            <<s.duplicate<<' '<<s.eligible<<' '<<s.scans<<' '<<s.elite<<' '<<s.recent<<' '
            <<s.experimental<<' '<<s.reserve<<' '<<s.admitted<<' '<<s.removed<<' '
            <<s.unselected<<' '<<s.tooClose<<' '<<s.diversity<<' '<<s.cutoff;
}
inline std::istream& operator>>(std::istream& in,SelectionStats& s) {
    in>>s.world>>s.young>>s.meals>>s.accuracy>>s.invalid>>s.duplicate>>s.eligible>>s.scans
      >>s.elite>>s.recent>>s.experimental>>s.reserve>>s.admitted>>s.removed
      >>s.unselected>>s.tooClose>>s.diversity>>s.cutoff;
    if(in && (s.elite>50 || s.recent>30 || s.experimental>20 || s.reserve>100 ||
       s.Size()>100 || s.admitted>s.Size() || s.removed>100 || !std::isfinite(s.diversity) ||
       s.diversity<0 || !std::isfinite(s.cutoff))) in.setstate(std::ios::failbit);
    return in;
}
}
