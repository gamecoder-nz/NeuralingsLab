#pragma once

#ifndef ASIO_STANDALONE
#define ASIO_STANDALONE
#endif
#include <asio.hpp>

#include <atomic>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#include "../Networking/network_protocol.hpp"

class Server
{
public:
    using ReplayHandler = std::function<void(const std::vector<uint8_t>&,std::function<void(std::vector<uint8_t>)>)>;
    // Install once, before Start().
    void SetReplayHandler(ReplayHandler handler) { m_ReplayHandler=std::move(handler); }
    void BroadcastDiagnostics(const std::vector<uint8_t>& data) { BroadcastPacket(PacketType::CollisionStatus,data); }
    void BroadcastIndependent(const std::vector<uint8_t>& data) { BroadcastPacket(PacketType::IndependentStatus,data); }
    using CommandHandler = std::function<void(PacketType)>;

    explicit Server(uint16_t port);
    ~Server();

    void Start();
    void Stop();

    void BroadcastSnapshot(const WorldSnapshot& snapshot);
    void BroadcastStatistics(const std::vector<StatisticsSample>& history);
    void BroadcastValidation(const std::vector<uint8_t>& payload)
    {
        BroadcastPacket(PacketType::ValidationStatus, payload);
    }
    void BroadcastTimer(const TrainingStatus& status)
    {
        BroadcastPacket(PacketType::TrainingTimer, NetworkProtocol::EncodeTimer(status));
    }
    void BroadcastBrains(const std::vector<uint8_t>& payload)
    {
        BroadcastPacket(PacketType::BrainCatalogue, payload);
    }
    void SetCommandHandler(CommandHandler handler);

    std::size_t GetClientCount() const;

private:
    class ClientSession;

    void BroadcastPacket(PacketType type, const std::vector<uint8_t>& payload);
    void AcceptClient();
    void RemoveClient(const std::shared_ptr<ClientSession>& client);

private:
    asio::io_context m_IOContext;
    asio::ip::tcp::acceptor m_Acceptor;
    std::thread m_NetworkThread;

    mutable std::mutex m_ClientsMutex;
    std::vector<std::shared_ptr<ClientSession>> m_Clients;

    std::mutex m_HandlerMutex;
    CommandHandler m_CommandHandler;
    ReplayHandler m_ReplayHandler;

    std::atomic<bool> m_Running = false;
};
