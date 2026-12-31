#include "client.hpp"

#include <iostream>

Client::Client() : m_Socket(m_IOContext)
{
}

Client::~Client()
{
    Disconnect();
}

bool Client::Connect(const std::string& host, uint16_t port)
{
    try
    {
        asio::ip::tcp::resolver resolver(m_IOContext);
        const auto endpoints = resolver.resolve(host, std::to_string(port));
        asio::connect(m_Socket, endpoints);

        m_Connected = true;
        ReadHeader();

        m_NetworkThread = std::thread([this]()
        {
            m_IOContext.run();
        });

        return true;
    }
    catch (const std::exception& exception)
    {
        std::cerr << "Connection failed: " << exception.what() << "\n";
        return false;
    }
}

void Client::Disconnect()
{
    if (!m_Connected.exchange(false) && !m_NetworkThread.joinable())
        return;

    asio::error_code error;
    m_Socket.shutdown(asio::ip::tcp::socket::shutdown_both, error);
    m_Socket.close(error);
    m_IOContext.stop();

    if (m_NetworkThread.joinable())
        m_NetworkThread.join();
}

bool Client::GetLatestSnapshot(WorldSnapshot& snapshot) const
{
    std::scoped_lock lock(m_SnapshotMutex);
    if (!m_HasSnapshot)
        return false;

    snapshot = m_LatestSnapshot;
    return true;
}

void Client::Pause() { QueuePacket(PacketType::Pause); }
void Client::Resume() { QueuePacket(PacketType::Resume); }
void Client::Save() { QueuePacket(PacketType::Save); }
void Client::DropFood() { QueuePacket(PacketType::DropFood); }
void Client::RequestStatistics() { QueuePacket(PacketType::RequestStatistics); }

bool Client::TakeStatisticsHistory(std::vector<StatisticsSample>& history)
{
    std::scoped_lock lock(m_StatisticsMutex);
    if (!m_HasNewStatistics) return false;
    history = std::move(m_StatisticsHistory);
    m_HasNewStatistics = false;
    return true;
}

void Client::ReadHeader()
{
    asio::async_read(
        m_Socket,
        asio::buffer(&m_ReadHeader, sizeof(m_ReadHeader)),
        [this](const asio::error_code& error, std::size_t)
        {
            if (error)
            {
                m_Connected = false;
                return;
            }

            if (m_ReadHeader.PayloadSize > 64 * 1024 * 1024)
            {
                m_Connected = false;
                return;
            }

            m_ReadPayload.resize(m_ReadHeader.PayloadSize);
            ReadPayload();
        }
    );
}

void Client::ReadPayload()
{
    if (m_ReadPayload.empty())
    {
        ReadHeader();
        return;
    }

    asio::async_read(
        m_Socket,
        asio::buffer(m_ReadPayload.data(), m_ReadPayload.size()),
        [this](const asio::error_code& error, std::size_t)
        {
            if (error)
            {
                m_Connected = false;
                return;
            }

            if (static_cast<PacketType>(m_ReadHeader.Type) == PacketType::WorldSnapshot)
            {
                WorldSnapshot snapshot;
                if (NetworkProtocol::DeserializeWorldSnapshot(m_ReadPayload, snapshot))
                {
                    std::scoped_lock lock(m_SnapshotMutex);
                    m_LatestSnapshot = std::move(snapshot);
                    m_HasSnapshot = true;
                }
            }

            else if (static_cast<PacketType>(m_ReadHeader.Type) == PacketType::CollisionStatus)
            {
                Lab::CollisionStatus incoming;
                if(incoming.Decode(m_ReadPayload)) {
                    std::scoped_lock lock(m_StatisticsMutex);
                    m_Diagnostics=incoming;
                }
            }
            else if (static_cast<PacketType>(m_ReadHeader.Type) == PacketType::IndependentStatus)
            {
                Lab::Independent incoming;
                if(incoming.Decode(m_ReadPayload)) {
                    std::scoped_lock lock(m_StatisticsMutex);
                    m_Independent=std::move(incoming);
                }
            }
            else if (static_cast<PacketType>(m_ReadHeader.Type) == PacketType::ReplayData)
            {
                std::scoped_lock lock(m_StatisticsMutex);
                m_Replay=std::move(m_ReadPayload);
            }
            else if (static_cast<PacketType>(m_ReadHeader.Type) == PacketType::ValidationStatus)
            {
                Lab::Dashboard incoming;
                if (incoming.Decode(m_ReadPayload))
                {
                    std::scoped_lock lock(m_StatisticsMutex);
                    m_Validation = std::move(incoming);
                    m_NewValidation = true;
                }
            }
            else if (static_cast<PacketType>(m_ReadHeader.Type) == PacketType::TrainingTimer)
            {
                TrainingStatus value;
                if (NetworkProtocol::DecodeTimer(m_ReadPayload, value))
                {
                    std::scoped_lock lock(m_SnapshotMutex);
                    m_Timer = value;
                    m_TimerReceived = std::chrono::steady_clock::now();
                }
            }
            else if (static_cast<PacketType>(m_ReadHeader.Type) == PacketType::BrainCatalogue)
            {
                Ancestry::Catalogue incoming;
                if (incoming.Decode(m_ReadPayload))
                {
                    std::scoped_lock lock(m_StatisticsMutex);
                    m_Catalogue = std::move(incoming);
                    m_NewCatalogue = true;
                }
            }
            else if (static_cast<PacketType>(m_ReadHeader.Type) == PacketType::StatisticsHistory)
            {
                std::vector<StatisticsSample> history;
                if (NetworkProtocol::DeserializeStatistics(m_ReadPayload, history))
                {
                    std::scoped_lock lock(m_StatisticsMutex);
                    m_StatisticsHistory = std::move(history);
                    m_HasNewStatistics = true;
                }
            }

            ReadHeader();
        }
    );
}

void Client::QueuePacket(PacketType type,const std::vector<uint8_t>& payload)
{
    if (!m_Connected)
        return;

    auto packet = std::make_shared<std::vector<uint8_t>>(
        NetworkProtocol::MakePacket(type,payload)
    );

    asio::post(m_IOContext, [this, packet]()
    {
        const bool writeInProgress = !m_WriteQueue.empty();
        m_WriteQueue.push_back(packet);
        if (!writeInProgress)
            WriteNext();
    });
}

void Client::WriteNext()
{
    if (m_WriteQueue.empty())
        return;

    auto packet = m_WriteQueue.front();

    asio::async_write(
        m_Socket,
        asio::buffer(packet->data(), packet->size()),
        [this, packet](const asio::error_code& error, std::size_t)
        {
            if (error)
            {
                m_Connected = false;
                return;
            }

            m_WriteQueue.pop_front();
            if (!m_WriteQueue.empty())
                WriteNext();
        }
    );
}
