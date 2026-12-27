#include "network_protocol.hpp"

#include <cstring>
#include <cmath>
#include <utility>
#include <limits>
#include <type_traits>

namespace
{
    template <typename T>
    void Write(std::vector<uint8_t>& output, const T& value)
    {
        static_assert(std::is_trivially_copyable_v<T>);
        const std::size_t oldSize = output.size();
        output.resize(oldSize + sizeof(T));
        std::memcpy(output.data() + oldSize, &value, sizeof(T));
    }

    template <typename T>
    bool Read(const std::vector<uint8_t>& input, std::size_t& offset, T& value)
    {
        static_assert(std::is_trivially_copyable_v<T>);
        if (offset + sizeof(T) > input.size())
            return false;
        std::memcpy(&value, input.data() + offset, sizeof(T));
        offset += sizeof(T);
        return true;
    }

    template <typename T>
    void WriteVector(std::vector<uint8_t>& output, const std::vector<T>& values)
    {
        const uint32_t count = static_cast<uint32_t>(values.size());
        Write(output, count);
        for (const T& value : values)
            Write(output, value);
    }

    template <typename T>
    bool ReadVector(const std::vector<uint8_t>& input, std::size_t& offset, std::vector<T>& values)
    {
        uint32_t count = 0;
        if (!Read(input, offset, count))
            return false;

        if (count > 10'000'000u)
            return false;

        values.resize(count);
        for (T& value : values)
        {
            if (!Read(input, offset, value))
                return false;
        }
        return true;
    }
}

std::vector<uint8_t> NetworkProtocol::SerializeWorldSnapshot(const WorldSnapshot& snapshot)
{
    std::vector<uint8_t> data;

    Write(data, snapshot.Tick);
    Write(data, snapshot.SimulationTime);
    Write(data, snapshot.Width);
    Write(data, snapshot.Height);
    Write(data, snapshot.CellSize);
    Write(data, snapshot.GridWidth);
    Write(data, snapshot.GridHeight);
    Write(data, snapshot.Replacements);

    WriteVector(data, snapshot.SolidGrid);
    WriteVector(data, snapshot.Neuralings);
    WriteVector(data, snapshot.Food);

    return data;
}

bool NetworkProtocol::DeserializeWorldSnapshot(
    const std::vector<uint8_t>& data,
    WorldSnapshot& snapshot
)
{
    std::size_t offset = 0;

    if (!Read(data, offset, snapshot.Tick) ||
        !Read(data, offset, snapshot.SimulationTime) ||
        !Read(data, offset, snapshot.Width) ||
        !Read(data, offset, snapshot.Height) ||
        !Read(data, offset, snapshot.CellSize) ||
        !Read(data, offset, snapshot.GridWidth) ||
        !Read(data, offset, snapshot.GridHeight) ||
        !Read(data, offset, snapshot.Replacements) ||
        !ReadVector(data, offset, snapshot.SolidGrid) ||
        !ReadVector(data, offset, snapshot.Neuralings) ||
        !ReadVector(data, offset, snapshot.Food))
    {
        return false;
    }

    return offset == data.size();
}

std::vector<uint8_t> NetworkProtocol::MakePacket(
    PacketType type,
    const std::vector<uint8_t>& payload
)
{
    PacketHeader header;
    header.Type = static_cast<uint32_t>(type);
    header.PayloadSize = static_cast<uint32_t>(payload.size());

    std::vector<uint8_t> packet;
    packet.reserve(sizeof(PacketHeader) + payload.size());
    Write(packet, header);
    packet.insert(packet.end(), payload.begin(), payload.end());
    return packet;
}

// Serialize individual fields rather than sending struct padding.
std::vector<uint8_t> NetworkProtocol::SerializeStatistics(const std::vector<StatisticsSample>& history)
{
    std::vector<uint8_t> data;
    const auto count = static_cast<uint32_t>(std::min(history.size(), MAX_STATISTICS_SAMPLES));
    Write(data, count);
    for (std::size_t i = history.size() - count; i < history.size(); ++i)
    {
        const auto& s = history[i];
        Write(data, s.SimulationTime); Write(data, s.Population);
        Write(data, s.AverageFitness); Write(data, s.MaxFitness);
        Write(data, s.AverageAge); Write(data, s.MaxAge);
        Write(data, s.AverageEnergy); Write(data, s.AverageSpeed);
        Write(data, s.GoodFoodCount); Write(data, s.BadFoodCount); Write(data, s.Replacements);
    }
    return data;
}

bool NetworkProtocol::DeserializeStatistics(const std::vector<uint8_t>& data, std::vector<StatisticsSample>& history)
{
    std::size_t offset = 0;
    uint32_t count = 0;
    constexpr std::size_t wireSize = 7 * sizeof(double) + sizeof(uint32_t) + 3 * sizeof(uint64_t);
    if (!Read(data, offset, count) || count > MAX_STATISTICS_SAMPLES ||
        data.size() - offset != count * wireSize)
        return false;
    std::vector<StatisticsSample> decoded;
    decoded.reserve(count);
    for (uint32_t i = 0; i < count; ++i)
    {
        StatisticsSample s;
        if (!Read(data, offset, s.SimulationTime) || !Read(data, offset, s.Population) ||
            !Read(data, offset, s.AverageFitness) || !Read(data, offset, s.MaxFitness) ||
            !Read(data, offset, s.AverageAge) || !Read(data, offset, s.MaxAge) ||
            !Read(data, offset, s.AverageEnergy) || !Read(data, offset, s.AverageSpeed) ||
            !Read(data, offset, s.GoodFoodCount) || !Read(data, offset, s.BadFoodCount) ||
            !Read(data, offset, s.Replacements)) return false;
        if (!std::isfinite(s.SimulationTime) || s.SimulationTime < 0 ||
            !std::isfinite(s.AverageFitness) || !std::isfinite(s.MaxFitness) ||
            !std::isfinite(s.AverageAge) || !std::isfinite(s.MaxAge) ||
            !std::isfinite(s.AverageEnergy) || !std::isfinite(s.AverageSpeed) ||
            (!decoded.empty() && s.SimulationTime <= decoded.back().SimulationTime))
            return false;
        decoded.push_back(s);
    }
    history = std::move(decoded);
    return true;
}

std::vector<uint8_t> NetworkProtocol::EncodeTimer(const TrainingStatus& s)
{
    std::vector<uint8_t> bytes;
    Write(bytes, s.environment);
    Write(bytes, s.remaining);
    Write(bytes, s.speed);
    Write(bytes, static_cast<uint8_t>(s.paused));
    return bytes;
}

bool NetworkProtocol::DecodeTimer(const std::vector<uint8_t>& data, TrainingStatus& status)
{
    std::size_t offset = 0;
    TrainingStatus s;
    uint8_t paused = 0;
    if (!Read(data,offset,s.environment) || !Read(data,offset,s.remaining) ||
        !Read(data,offset,s.speed) || !Read(data,offset,paused) || offset != data.size() ||
        paused > 1 || !s.environment || !std::isfinite(s.remaining) || s.remaining < 0 ||
        !std::isfinite(s.speed) || s.speed < 0) return false;
    s.paused = paused != 0;
    status = s;
    return true;
}
