#include "network_protocol.hpp"
#include <cstring>
#include <iostream>

int main()
{
    WorldSnapshot original;
    original.Tick = 42;
    original.SimulationTime = 2.5;
    original.Width = 1500;
    original.Height = 700;
    original.CellSize = 20;
    original.GridWidth = 2;
    original.GridHeight = 2;
    original.Replacements = 7;
    original.SolidGrid = {0, 1, 1, 0};
    original.Food.push_back({12.0f, 34.0f});
    NeuralingSnapshot creature;
    creature.Id = 8;
    creature.Energy = 51.0f;
    creature.Inputs[10] = 0.25f;
    creature.Outputs[2] = 0.75f;
    original.Neuralings.push_back(creature);

    const auto payload = NetworkProtocol::SerializeWorldSnapshot(original);
    WorldSnapshot decoded;
    if (!NetworkProtocol::DeserializeWorldSnapshot(payload, decoded) ||
        decoded.Tick != original.Tick ||
        decoded.SimulationTime != original.SimulationTime ||
        decoded.Width != original.Width ||
        decoded.Height != original.Height ||
        decoded.CellSize != original.CellSize ||
        decoded.GridWidth != original.GridWidth ||
        decoded.GridHeight != original.GridHeight ||
        decoded.Replacements != original.Replacements ||
        decoded.SolidGrid != original.SolidGrid ||
        decoded.Neuralings.size() != 1 || decoded.Food.size() != 1 ||
        decoded.Neuralings[0].Id != creature.Id ||
        decoded.Neuralings[0].Energy != creature.Energy ||
        decoded.Neuralings[0].Inputs != creature.Inputs ||
        decoded.Neuralings[0].Outputs != creature.Outputs ||
        decoded.Food[0].X != 12.0f || decoded.Food[0].Y != 34.0f)
        return 1;

    auto truncated = payload;
    truncated.pop_back();
    if (NetworkProtocol::DeserializeWorldSnapshot(truncated, decoded))
        return 2;

    const auto command = NetworkProtocol::MakePacket(PacketType::Pause);
    PacketHeader header{};
    if (command.size() != sizeof(header))
        return 3;
    std::memcpy(&header, command.data(), sizeof(header));
    if (header.Type != static_cast<uint32_t>(PacketType::Pause) || header.PayloadSize != 0)
        return 4;

    std::cout << "Network protocol round-trip, truncated payload, and command header: PASS\n";
    return 0;
}
