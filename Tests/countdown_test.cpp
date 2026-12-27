#include "../Networking/network_protocol.hpp"
#include <cassert>
using namespace std::chrono_literals;
int main()
{
    TrainingClock clock;
    auto t = std::chrono::steady_clock::time_point{};
    auto& s = clock.status;
    assert(clock.Sample(t, 234567, 13, 902, false));
    assert(s.Countdown()=="Measuring speed...");
    assert(!clock.Sample(t+100ms,234567.4,13,901.6,false));
    assert(clock.Sample(t+500ms,234569,13,900,false));
    assert(s.Countdown()=="00:03:45");
    TrainingStatus received;
    auto bytes = NetworkProtocol::EncodeTimer(s);
    assert(NetworkProtocol::DecodeTimer(bytes,received));
    assert(received.environment==13 && received.Countdown()=="00:03:45");
    bytes.pop_back();
    assert(!NetworkProtocol::DecodeTimer(bytes,received));
    assert(clock.Sample(t+600ms,234569,13,900,true));
    assert(s.Countdown()=="Paused");
    assert(clock.Sample(t+10s,234569,13,900,false));
    assert(clock.Sample(t+11s,234570,13,899,false));
    assert(s.Countdown()=="00:14:59");
    assert(clock.Sample(t+910s,235469,14,1800,false));
    assert(s.environment==14 && s.Countdown()=="00:30:00");
    assert(clock.Sample(t+911s,235473,14,1796,false));
    assert(s.speed>1 && s.speed<4);
}
