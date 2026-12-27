#pragma once
#include "../Networking/validation_status.hpp"

#ifndef ASIO_STANDALONE
#define ASIO_STANDALONE
#endif
#include <asio.hpp>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "../Networking/network_protocol.hpp"
#include "../Core/brain_genome.hpp"

class Client
{
public:
    Client();
    ~Client();

    bool Connect(const std::string& host, uint16_t port);
    void Disconnect();

    bool IsConnected() const { return m_Connected; }

    bool GetLatestSnapshot(WorldSnapshot& snapshot) const;

    bool GetTrainingStatus(TrainingStatus& result) const
    {
        std::scoped_lock lock(m_SnapshotMutex);
        if (!m_Timer.environment || std::chrono::steady_clock::now() - m_TimerReceived >
            std::chrono::seconds(3)) return false;
        result = m_Timer;
        return true;
    }
    bool TakeValidation(Lab::Dashboard& result)
    {
        std::scoped_lock lock(m_StatisticsMutex);
        if (!m_NewValidation) return false;
        result = std::move(m_Validation);
        m_NewValidation = false;
        return true;
    }
    void Pause();
    void Resume();
    void Save();
    void DropFood();
    void RequestStatistics();
    bool TakeBrainCatalogue(Ancestry::Catalogue& result)
    {
        std::scoped_lock lock(m_StatisticsMutex);
        if (!m_NewCatalogue) return false;
        result = std::move(m_Catalogue);
        m_NewCatalogue = false;
        return true;
    }
    bool TakeStatisticsHistory(std::vector<StatisticsSample>& history);

private:
    void ReadHeader();
    void ReadPayload();
    void QueuePacket(PacketType type);
    void WriteNext();

private:
    asio::io_context m_IOContext;
    asio::ip::tcp::socket m_Socket;
    std::thread m_NetworkThread;

    std::atomic<bool> m_Connected = false;

    PacketHeader m_ReadHeader{};
    std::vector<uint8_t> m_ReadPayload;

    mutable std::mutex m_SnapshotMutex;
    TrainingStatus m_Timer;
    std::chrono::steady_clock::time_point m_TimerReceived{};
    WorldSnapshot m_LatestSnapshot;
    bool m_HasSnapshot = false;

    std::mutex m_StatisticsMutex;
    std::vector<StatisticsSample> m_StatisticsHistory;
    bool m_HasNewStatistics = false;
    Ancestry::Catalogue m_Catalogue;
    bool m_NewCatalogue = false;
    Lab::Dashboard m_Validation;
    bool m_NewValidation = false;

    std::deque<std::shared_ptr<std::vector<uint8_t>>> m_WriteQueue;
};
