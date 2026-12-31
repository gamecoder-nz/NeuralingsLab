#pragma once
#include "training_clock.hpp"

#include <cstdint>
#include <vector>

#include "../Core/world_snapshot.hpp"
#include "../Core/statistics.hpp"

enum class PacketType : uint32_t
{
    WorldSnapshot = 1,
    Pause = 2,
    Resume = 3,
    Save = 4,
    DropFood = 5,
    Ping = 6,
    RequestStatistics = 7,
    StatisticsHistory = 8,
    BrainCatalogue = 9,
    TrainingTimer = 10,
    ValidationStatus = 11,
    IndependentStatus = 12,
    ReplayRequest = 13,
    ReplayData = 14,
    CollisionStatus = 15
};

struct PacketHeader
{
    uint32_t Type = 0;
    uint32_t PayloadSize = 0;
};

namespace NetworkProtocol
{
    std::vector<uint8_t> EncodeTimer(const TrainingStatus& status);
    bool DecodeTimer(const std::vector<uint8_t>& data, TrainingStatus& status);
    std::vector<uint8_t> SerializeWorldSnapshot(const WorldSnapshot& snapshot);
    bool DeserializeWorldSnapshot(const std::vector<uint8_t>& data, WorldSnapshot& snapshot);

    std::vector<uint8_t> SerializeStatistics(const std::vector<StatisticsSample>& history);
    bool DeserializeStatistics(const std::vector<uint8_t>& data, std::vector<StatisticsSample>& history);

    std::vector<uint8_t> MakePacket(PacketType type, const std::vector<uint8_t>& payload = {});
}
