#include "../Server/brain_library.hpp"
#include <cassert>
#include <chrono>
using namespace Ancestry;
int main() {
    auto dir = std::filesystem::temp_directory_path() /
        ("brain-test-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    if (!std::filesystem::create_directory(dir)) return 1;
    auto path = dir/"archive";
    BrainGenome b;
    b.info = {0,13,600,500,100,19,1};
    b.body[0]=100;
    BrainLibrary bank(path);
    b.info.age=499; assert(!bank.Consider(b));
    b.info.age=500; b.info.good=9; b.info.bad=0; assert(!bank.Consider(b));
    b.info.good=18; b.info.bad=1; assert(!bank.Consider(b));
    b.info.good=19; assert(bank.Consider(b)); assert(!bank.Consider(b));
    b.info.fitness=105; assert(bank.Consider(b));
    assert(bank.Entries()[0].info.id==1);
    b.genes.fill(.01f); assert(!bank.Consider(b));
    assert(bank.Save());
    for (int i=1;i<=110;++i) {
        b.genes.fill(i*.04f); b.info.fitness=105+i; assert(bank.Consider(b));
    }
    assert(bank.Entries().size()==Capacity && bank.Save());
    BrainLibrary restored(path);
    assert(restored.Entries().size()==Capacity);
    for (unsigned i=0;i<Capacity;++i) {
        assert(restored.Entries()[i].genes==bank.Entries()[i].genes);
        assert(restored.Entries()[i].body==bank.Entries()[i].body);
    }
    auto bytes=restored.Summary().Encode();
    Catalogue c;
    assert(c.Decode(bytes) && c.rows.size()==100 && c.rows.front().fitness==215);
    bytes.resize(20); assert(!c.Decode(bytes));
    std::ofstream(path)<<"corrupt";
    BrainLibrary broken(path);
    assert(!broken.Summary().healthy && !broken.Save() && std::filesystem::file_size(path)==7);
    std::filesystem::remove(path);
    BrainLibrary fallback(path);
    assert(fallback.Entries().size()==1);
    std::filesystem::remove_all(dir);
    std::cout<<"Archive tests passed\n";
}
