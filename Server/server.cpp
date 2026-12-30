#include "server.hpp"

#include <algorithm>
#include <array>
#include <iostream>

class Server::ClientSession : public std::enable_shared_from_this<Server::ClientSession>
{
public:
    ClientSession(asio::ip::tcp::socket socket, Server& owner) :
        m_Socket(std::move(socket)),
        m_Owner(owner)
    {
    }

    void Start()
    {
        ReadHeader();
    }

    void Send(std::shared_ptr<std::vector<uint8_t>> packet)
    {
        asio::post(
            m_Socket.get_executor(),
            [self = shared_from_this(), packet = std::move(packet)]()
            {
                // Never keep an unbounded backlog for a suspended laptop.
                if (!self->m_Socket.is_open()) return;
                if (self->m_WriteQueue.size() >= 120) {
                    self->m_Owner.RemoveClient(self);
                    return;
                }
                const bool writeInProgress = !self->m_WriteQueue.empty();
                self->m_WriteQueue.push_back(packet);
                if (!writeInProgress)
                    self->WriteNext();
            }
        );
    }

    void Close()
    {
        asio::error_code error;
        m_Socket.shutdown(asio::ip::tcp::socket::shutdown_both, error);
        m_Socket.close(error);
    }

private:
    void ReadHeader()
    {
        auto self = shared_from_this();

        asio::async_read(
            m_Socket,
            asio::buffer(&m_ReadHeader, sizeof(m_ReadHeader)),
            [self](const asio::error_code& error, std::size_t)
            {
                if (error)
                {
                    self->m_Owner.RemoveClient(self);
                    return;
                }

                if (self->m_ReadHeader.PayloadSize > 1024 * 1024)
                {
                    self->m_Owner.RemoveClient(self);
                    return;
                }

                self->m_ReadPayload.resize(self->m_ReadHeader.PayloadSize);
                self->ReadPayload();
            }
        );
    }

    void ReadPayload()
    {
        auto self = shared_from_this();

        if (m_ReadPayload.empty())
        {
            HandlePacket();
            ReadHeader();
            return;
        }

        asio::async_read(
            m_Socket,
            asio::buffer(m_ReadPayload.data(), m_ReadPayload.size()),
            [self](const asio::error_code& error, std::size_t)
            {
                if (error)
                {
                    self->m_Owner.RemoveClient(self);
                    return;
                }

                self->HandlePacket();
                self->ReadHeader();
            }
        );
    }

    void HandlePacket()
    {
        const PacketType type = static_cast<PacketType>(m_ReadHeader.Type);

        if (type==PacketType::ReplayRequest && m_Owner.m_ReplayHandler)
        {
            m_Owner.m_ReplayHandler(m_ReadPayload,[weak=weak_from_this()](std::vector<uint8_t> bytes) {
                if(auto self=weak.lock())
                    self->Send(std::make_shared<std::vector<uint8_t>>(NetworkProtocol::MakePacket(PacketType::ReplayData,bytes)));
            });
            return;
        }
        Server::CommandHandler handler;
        {
            std::scoped_lock lock(m_Owner.m_HandlerMutex);
            handler = m_Owner.m_CommandHandler;
        }

        if (handler)
            handler(type);
    }

    void WriteNext()
    {
        if (m_WriteQueue.empty())
            return;

        auto packet = m_WriteQueue.front();
        auto self = shared_from_this();

        asio::async_write(
            m_Socket,
            asio::buffer(packet->data(), packet->size()),
            [self, packet](const asio::error_code& error, std::size_t)
            {
                if (error)
                {
                    self->m_Owner.RemoveClient(self);
                    return;
                }

                self->m_WriteQueue.pop_front();
                if (!self->m_WriteQueue.empty())
                    self->WriteNext();
            }
        );
    }

private:
    asio::ip::tcp::socket m_Socket;
    Server& m_Owner;

    PacketHeader m_ReadHeader{};
    std::vector<uint8_t> m_ReadPayload;

    std::deque<std::shared_ptr<std::vector<uint8_t>>> m_WriteQueue;
};

Server::Server(uint16_t port) :
    m_Acceptor(
        m_IOContext,
        asio::ip::tcp::endpoint(asio::ip::tcp::v4(), port), false
    )
{

}

Server::~Server()
{
    Stop();
}

void Server::Start()
{
    if (m_Running.exchange(true))
        return;

    AcceptClient();

    m_NetworkThread = std::thread([this]()
    {
        std::cout << "Network thread started on port "
                  << m_Acceptor.local_endpoint().port() << "\n";
        m_IOContext.run();
    });
}

void Server::Stop()
{
    if (!m_Running.exchange(false))
        return;

    asio::post(m_IOContext, [this]()
    {
        asio::error_code error;
        m_Acceptor.close(error);

        std::vector<std::shared_ptr<ClientSession>> clients;
        {
            std::scoped_lock lock(m_ClientsMutex);
            clients = m_Clients;
            m_Clients.clear();
        }

        for (auto& client : clients)
            client->Close();
    });

    m_IOContext.stop();

    if (m_NetworkThread.joinable())
        m_NetworkThread.join();
}

void Server::AcceptClient()
{
    m_Acceptor.async_accept(
        [this](const asio::error_code& error, asio::ip::tcp::socket socket)
        {
            if (!error)
            {
                auto client = std::make_shared<ClientSession>(std::move(socket), *this);

                {
                    std::scoped_lock lock(m_ClientsMutex);
                    m_Clients.push_back(client);
                }

                std::cout << "Viewer connected. Clients: " << GetClientCount() << "\n";
                client->Start();
            }

            if (m_Running && m_Acceptor.is_open())
                AcceptClient();
        }
    );
}

void Server::RemoveClient(const std::shared_ptr<ClientSession>& client)
{
    client->Close();

    std::scoped_lock lock(m_ClientsMutex);
    std::erase(m_Clients, client);
    std::cout << "Viewer disconnected. Clients: " << m_Clients.size() << "\n";
}

void Server::BroadcastSnapshot(const WorldSnapshot& snapshot)
{
    BroadcastPacket(PacketType::WorldSnapshot, NetworkProtocol::SerializeWorldSnapshot(snapshot));
}

void Server::BroadcastStatistics(const std::vector<StatisticsSample>& history)
{
    BroadcastPacket(PacketType::StatisticsHistory, NetworkProtocol::SerializeStatistics(history));
}

void Server::BroadcastPacket(PacketType type, const std::vector<uint8_t>& payload)
{
    auto packet = std::make_shared<std::vector<uint8_t>>(
        NetworkProtocol::MakePacket(type, payload)
    );

    std::vector<std::shared_ptr<ClientSession>> clients;
    {
        std::scoped_lock lock(m_ClientsMutex);
        clients = m_Clients;
    }

    for (auto& client : clients)
        client->Send(packet);
}

void Server::SetCommandHandler(CommandHandler handler)
{
    std::scoped_lock lock(m_HandlerMutex);
    m_CommandHandler = std::move(handler);
}

std::size_t Server::GetClientCount() const
{
    std::scoped_lock lock(m_ClientsMutex);
    return m_Clients.size();
}
