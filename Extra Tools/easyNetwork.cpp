// ─────────────────────────────────────────────────────────────────────────────
//  easyNetwork.cpp
// ─────────────────────────────────────────────────────────────────────────────

#define ENET_IMPLEMENTATION
#include "easyNetwork.h"
#include <enet.h>

#include <cstring>
#include <chrono>
#include <thread>

// ── Platform socket includes ─────────────────────────────────────────────────
#ifdef _WIN32
  #ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
  #endif
  #include <winsock2.h>
  #include <ws2tcpip.h>
  #pragma comment(lib, "ws2_32.lib")
  using SocketHandle = SOCKET;
  #define INVALID_SOCK INVALID_SOCKET
  #define CLOSE_SOCK(s) closesocket(s)
  #define SOCK_ERR SOCKET_ERROR
#else
  #include <sys/socket.h>
  #include <netinet/in.h>
  #include <arpa/inet.h>
  #include <unistd.h>
  #include <fcntl.h>
  #include <errno.h>
  using SocketHandle = int;
  #define INVALID_SOCK (-1)
  #define CLOSE_SOCK(s) ::close(s)
  #define SOCK_ERR (-1)
#endif

// ─────────────────────────────────────────────────────────────────────────────
//  Internal state definitions
// ─────────────────────────────────────────────────────────────────────────────

namespace EN_Internal {

    _ENetHost* enetHost   = nullptr;
    _ENetPeer* serverPeer = nullptr;

    bool hostMode   = false;
    bool clientMode = false;
    int  myUserID   = -1;
    int  maxClients = 0;
    int  nextUserID = 1;

    std::unordered_map<int,       _ENetPeer*>                              peerMap;
    std::unordered_map<_ENetPeer*, int>                                    peerIDMap;
    std::unordered_map<int,       PacketQueue>                             clientIncoming;
    std::unordered_map<int, std::unordered_map<int, PacketQueue>>          hostIncoming;

    // ── Stored host info (client side) ───────────────────────────────────────
    Host connectedHostInfo;

    // ── Wire helpers ─────────────────────────────────────────────────────────

    std::vector<char> buildPayload(int packetID, const void* data, int dataSize) {
        std::vector<char> buf(sizeof(EN_WireHeader) + dataSize);
        EN_WireHeader hdr{ packetID, dataSize };
        std::memcpy(buf.data(), &hdr, sizeof(hdr));
        if (data && dataSize > 0)
            std::memcpy(buf.data() + sizeof(hdr), data, dataSize);
        return buf;
    }

    bool sendRaw(_ENetPeer* peer, int packetID, const void* data, int dataSize, bool reliable) {
        if (!peer) return false;
        auto payload = buildPayload(packetID, data, dataSize);
        enet_uint32 flags = reliable ? ENET_PACKET_FLAG_RELIABLE : 0;
        ENetPacket* pkt = enet_packet_create(payload.data(), payload.size(), flags);
        if (!pkt) return false;
        return enet_peer_send(peer, 0, pkt) == 0;
    }

} // namespace EN_Internal

// ─────────────────────────────────────────────────────────────────────────────
//  Callbacks (user-assignable)
// ─────────────────────────────────────────────────────────────────────────────

std::function<void()>    onClientConnect;
std::function<void(int)> onClientConnectAsHost;
std::function<void()>    onClientDisconnect;
std::function<void(int)> onClientDisconnectAsHost;

// ─────────────────────────────────────────────────────────────────────────────
//  LAN Discovery
//
//  Protocol (plain UDP on EN_DISCOVERY_PORT):
//    Ping  → "ENPING:<game-port>"          (broadcast)
//    Pong  → "ENPONG:<name>:<clients>:<max>:<game-port>"  (unicast reply)
// ─────────────────────────────────────────────────────────────────────────────

std::vector<Host> findHosts(float searchDurationMs, int port) {
    std::vector<Host> results;

#ifdef _WIN32
    WSADATA wsa; WSAStartup(MAKEWORD(2,2), &wsa);
#endif

    SocketHandle sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sock == INVALID_SOCK) return results;

    int yes = 1;
    setsockopt(sock, SOL_SOCKET, SO_BROADCAST, (char*)&yes, sizeof(yes));
    setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, (char*)&yes, sizeof(yes));

    // Set receive timeout to 50 ms so we can loop
#ifdef _WIN32
    DWORD tv = 50;
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, (char*)&tv, sizeof(tv));
#else
    timeval tv{ 0, 50000 };
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
#endif

    // Bind so we receive replies
    sockaddr_in bindAddr{};
    bindAddr.sin_family      = AF_INET;
    bindAddr.sin_port        = htons(EN_DISCOVERY_PORT);
    bindAddr.sin_addr.s_addr = INADDR_ANY;
    bind(sock, (sockaddr*)&bindAddr, sizeof(bindAddr));

    // Broadcast the ping
    char pingMsg[64];
    snprintf(pingMsg, sizeof(pingMsg), "ENPING:%d", port);

    sockaddr_in bcastAddr{};
    bcastAddr.sin_family      = AF_INET;
    bcastAddr.sin_port        = htons(EN_DISCOVERY_PORT);
    bcastAddr.sin_addr.s_addr = INADDR_BROADCAST;
    sendto(sock, pingMsg, (int)strlen(pingMsg), 0, (sockaddr*)&bcastAddr, sizeof(bcastAddr));

    // Collect replies until timeout
    auto start = std::chrono::steady_clock::now();
    while (true) {
        auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - start).count();
        if (elapsed >= (long long)searchDurationMs) break;

        char buf[256]{};
        sockaddr_in sender{};
        socklen_t   slen = sizeof(sender);
        int n = (int)recvfrom(sock, buf, sizeof(buf)-1, 0, (sockaddr*)&sender, &slen);
        if (n <= 0) continue;

        buf[n] = '\0';
        // Parse "ENPONG:<name>:<clients>:<max>:<game-port>"
        if (strncmp(buf, "ENPONG:", 7) != 0) continue;
        char* p = buf + 7;

        char  nameBuf[128]{};
        int   clients = 0, maxC = 0, gport = 0;
        // Name may contain no colons (kept simple)
        char* c1 = strrchr(p, ':');           if (!c1) continue;
        gport = atoi(c1 + 1); *c1 = '\0';
        char* c2 = strrchr(p, ':');           if (!c2) continue;
        maxC = atoi(c2 + 1);  *c2 = '\0';
        char* c3 = strrchr(p, ':');           if (!c3) continue;
        clients = atoi(c3 + 1); *c3 = '\0';
        strncpy(nameBuf, p, sizeof(nameBuf)-1);

        char addrBuf[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, &sender.sin_addr, addrBuf, sizeof(addrBuf));

        // Deduplicate by address+port
        bool dup = false;
        for (auto& h : results)
            if (h.address == addrBuf && h.port == gport) { dup = true; break; }
        if (!dup)
            results.push_back({ nameBuf, addrBuf, gport, clients, maxC });
    }

    CLOSE_SOCK(sock);
#ifdef _WIN32
    WSACleanup();
#endif
    return results;
}

// ─────────────────────────────────────────────────────────────────────────────
//  Host setup — also starts a discovery responder socket
// ─────────────────────────────────────────────────────────────────────────────

// Discovery socket (host side) — non-blocking, polled in pollNetwork()
static SocketHandle  g_discoverySock = INVALID_SOCK;
static std::string   g_hostName;
static int           g_gamePort = EN_DEFAULT_PORT;

static void openDiscoverySocket(const std::string& name, int maxC, int gamePort) {
    g_hostName  = name;
    g_gamePort  = gamePort;

#ifdef _WIN32
    WSADATA wsa; WSAStartup(MAKEWORD(2,2), &wsa);
#endif

    g_discoverySock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (g_discoverySock == INVALID_SOCK) return;

    int yes = 1;
    setsockopt(g_discoverySock, SOL_SOCKET, SO_REUSEADDR, (char*)&yes, sizeof(yes));

    sockaddr_in addr{};
    addr.sin_family      = AF_INET;
    addr.sin_port        = htons(EN_DISCOVERY_PORT);
    addr.sin_addr.s_addr = INADDR_ANY;
    bind(g_discoverySock, (sockaddr*)&addr, sizeof(addr));

    // Non-blocking
#ifdef _WIN32
    u_long mode = 1;
    ioctlsocket(g_discoverySock, FIONBIO, &mode);
#else
    int flags = fcntl(g_discoverySock, F_GETFL, 0);
    fcntl(g_discoverySock, F_SETFL, flags | O_NONBLOCK);
#endif
}

static void pollDiscoverySocket() {
    if (g_discoverySock == INVALID_SOCK) return;

    char buf[128]{};
    sockaddr_in sender{};
    socklen_t   slen = sizeof(sender);
    int n = (int)recvfrom(g_discoverySock, buf, sizeof(buf)-1, 0, (sockaddr*)&sender, &slen);
    if (n <= 0) return;
    buf[n] = '\0';

    // Only respond to our port's pings
    char expected[64];
    snprintf(expected, sizeof(expected), "ENPING:%d", g_gamePort);
    if (strncmp(buf, expected, strlen(expected)) != 0) return;

    int cur = (int)EN_Internal::peerMap.size();
    char pong[256];
    snprintf(pong, sizeof(pong), "ENPONG:%s:%d:%d:%d",
             g_hostName.c_str(), cur, EN_Internal::maxClients, g_gamePort);

    sendto(g_discoverySock, pong, (int)strlen(pong), 0,
           (sockaddr*)&sender, sizeof(sender));
}

void becomeHost(const std::string& name, int maxClients, int port) {
    if (EN_Internal::hostMode || EN_Internal::clientMode) return;
    if (enet_initialize() != 0) return;

    ENetAddress addr{};
    addr.host = ENET_HOST_ANY;
    addr.port = (enet_uint16)port;

    EN_Internal::enetHost = enet_host_create(&addr, (size_t)maxClients, 2, 0, 0);
    if (!EN_Internal::enetHost) { enet_deinitialize(); return; }

    EN_Internal::hostMode   = true;
    EN_Internal::maxClients = maxClients;
    EN_Internal::nextUserID = 1;

    openDiscoverySocket(name, maxClients, port);
}

// ─────────────────────────────────────────────────────────────────────────────
//  Shared
// ─────────────────────────────────────────────────────────────────────────────

bool isHost()   { return EN_Internal::hostMode;   }
bool isClient() { return EN_Internal::clientMode; }

int connectedUsers() {
    if (EN_Internal::hostMode)   return (int)EN_Internal::peerMap.size();
    if (EN_Internal::clientMode) return (EN_Internal::serverPeer != nullptr) ? 1 : 0;
    return 0;
}

// ─────────────────────────────────────────────────────────────────────────────
//  Client API
// ─────────────────────────────────────────────────────────────────────────────

void joinHost(Host host) {
    if (EN_Internal::hostMode || EN_Internal::clientMode) return;
    if (enet_initialize() != 0) return;

    EN_Internal::enetHost = enet_host_create(nullptr, 1, 2, 0, 0);
    if (!EN_Internal::enetHost) { enet_deinitialize(); return; }

    ENetAddress addr{};
    enet_address_set_host(&addr, host.address.c_str());
    addr.port = (enet_uint16)host.port;

    EN_Internal::serverPeer = enet_host_connect(EN_Internal::enetHost, &addr, 2, 0);
    if (!EN_Internal::serverPeer) {
        enet_host_destroy(EN_Internal::enetHost);
        EN_Internal::enetHost = nullptr;
        enet_deinitialize();
        return;
    }

    EN_Internal::clientMode       = true;
    EN_Internal::connectedHostInfo = host;
}

void disconnect() {
    if (!EN_Internal::clientMode || !EN_Internal::serverPeer) return;
    enet_peer_disconnect(EN_Internal::serverPeer, 0);
    // Give ENet a moment to send the disconnect
    ENetEvent ev;
    for (int i = 0; i < 10; ++i) {
        if (enet_host_service(EN_Internal::enetHost, &ev, 30) > 0 &&
            ev.type == ENET_EVENT_TYPE_DISCONNECT) break;
    }
    enet_host_destroy(EN_Internal::enetHost);
    enet_deinitialize();

    EN_Internal::enetHost    = nullptr;
    EN_Internal::serverPeer  = nullptr;
    EN_Internal::clientMode  = false;
    EN_Internal::myUserID    = -1;
    EN_Internal::clientIncoming.clear();
}

int  getMyUserID() { return EN_Internal::myUserID; }
Host getHostInfo() { return EN_Internal::connectedHostInfo; }

int clientPendingPacketCount(int packetID) {
    int count = 0;
    if (packetID == -1) {
        for (auto& [pid, q] : EN_Internal::clientIncoming) count += (int)q.size();
    } else {
        auto it = EN_Internal::clientIncoming.find(packetID);
        if (it != EN_Internal::clientIncoming.end()) count = (int)it->second.size();
    }
    return count;
}

// ─────────────────────────────────────────────────────────────────────────────
//  Host API
// ─────────────────────────────────────────────────────────────────────────────

void endHosting() {
    if (!EN_Internal::hostMode) return;

    // Disconnect all peers gracefully
    for (auto& [id, peer] : EN_Internal::peerMap)
        enet_peer_disconnect(peer, 0);

    ENetEvent ev;
    for (int i = 0; i < 20; ++i)
        enet_host_service(EN_Internal::enetHost, &ev, 30);

    enet_host_destroy(EN_Internal::enetHost);
    enet_deinitialize();

    if (g_discoverySock != INVALID_SOCK) {
        CLOSE_SOCK(g_discoverySock);
        g_discoverySock = INVALID_SOCK;
    }
#ifdef _WIN32
    WSACleanup();
#endif

    EN_Internal::enetHost   = nullptr;
    EN_Internal::hostMode   = false;
    EN_Internal::peerMap.clear();
    EN_Internal::peerIDMap.clear();
    EN_Internal::hostIncoming.clear();
    EN_Internal::nextUserID = 1;
}

void kickClient(int userID) {
    auto it = EN_Internal::peerMap.find(userID);
    if (it == EN_Internal::peerMap.end()) return;
    enet_peer_disconnect(it->second, 0);
    // Cleanup happens in pollNetwork on DISCONNECT event
}

int hostPendingPacketCount(int packetID, int userID) {
    int count = 0;
    for (auto& [uid, pidMap] : EN_Internal::hostIncoming) {
        if (userID != -1 && uid != userID) continue;
        for (auto& [pid, q] : pidMap) {
            if (packetID != -1 && pid != packetID) continue;
            count += (int)q.size();
        }
    }
    return count;
}

// ─────────────────────────────────────────────────────────────────────────────
//  Special internal packet IDs (reserved, never exposed to the user)
// ─────────────────────────────────────────────────────────────────────────────

// Host → client: assigns the client their userID immediately on connect
constexpr int EN_PKT_ASSIGN_ID = -1000;

// ─────────────────────────────────────────────────────────────────────────────
//  pollNetwork  —  call once per frame
// ─────────────────────────────────────────────────────────────────────────────

void pollNetwork() {
    if (!EN_Internal::enetHost) return;

    // Poll discovery pongs if hosting
    if (EN_Internal::hostMode) pollDiscoverySocket();

    ENetEvent ev;
    // Drain all pending events this frame (timeout=0 → non-blocking)
    while (enet_host_service(EN_Internal::enetHost, &ev, 0) > 0) {

        // ── CONNECT ──────────────────────────────────────────────────────────
        if (ev.type == ENET_EVENT_TYPE_CONNECT) {

            if (EN_Internal::hostMode) {
                int uid = EN_Internal::nextUserID++;
                EN_Internal::peerMap[uid]       = ev.peer;
                EN_Internal::peerIDMap[ev.peer] = uid;
                ev.peer->data = (void*)(intptr_t)uid;

                // Send the new client its assigned userID
                int assignedID = uid;
                EN_Internal::sendRaw(ev.peer, EN_PKT_ASSIGN_ID, &assignedID, sizeof(int));

                if (onClientConnectAsHost) onClientConnectAsHost(uid);

            } else {
                // Client connected — wait for ID assignment packet (handled in RECEIVE)
                if (onClientConnect) onClientConnect();
            }
        }

        // ── DISCONNECT ───────────────────────────────────────────────────────
        else if (ev.type == ENET_EVENT_TYPE_DISCONNECT) {

            if (EN_Internal::hostMode) {
                auto it = EN_Internal::peerIDMap.find(ev.peer);
                if (it != EN_Internal::peerIDMap.end()) {
                    int uid = it->second;
                    EN_Internal::peerMap.erase(uid);
                    EN_Internal::peerIDMap.erase(it);
                    EN_Internal::hostIncoming.erase(uid);
                    if (onClientDisconnectAsHost) onClientDisconnectAsHost(uid);
                }
            } else {
                EN_Internal::serverPeer = nullptr;
                EN_Internal::clientMode = false;
                EN_Internal::myUserID   = -1;
                EN_Internal::clientIncoming.clear();
                if (onClientDisconnect) onClientDisconnect();
            }
        }

        // ── RECEIVE ──────────────────────────────────────────────────────────
        else if (ev.type == ENET_EVENT_TYPE_RECEIVE) {

            // Parse wire header
            if (ev.packet->dataLength < sizeof(EN_WireHeader)) {
                enet_packet_destroy(ev.packet);
                continue;
            }
            EN_WireHeader hdr;
            std::memcpy(&hdr, ev.packet->data, sizeof(hdr));

            const char* dataPtr  = (const char*)ev.packet->data + sizeof(hdr);
            int         dataSize = (int)ev.packet->dataLength - (int)sizeof(hdr);

            if (dataSize != hdr.dataSize || dataSize < 0) {
                enet_packet_destroy(ev.packet);
                continue;
            }

            // ── Client receives host packet ───────────────────────────────
            if (EN_Internal::clientMode) {
                if (hdr.packetID == EN_PKT_ASSIGN_ID && dataSize == sizeof(int)) {
                    std::memcpy(&EN_Internal::myUserID, dataPtr, sizeof(int));
                } else {
                    EN_Internal::EN_RawPacket raw;
                    raw.packetID    = hdr.packetID;
                    raw.fromID      = 0;
                    raw.fromAddress = EN_Internal::connectedHostInfo.address;
                    raw.data.assign(dataPtr, dataPtr + dataSize);
                    EN_Internal::clientIncoming[hdr.packetID].push_back(std::move(raw));
                }
            }

            // ── Host receives client packet ───────────────────────────────
            else if (EN_Internal::hostMode) {
                auto pidIt = EN_Internal::peerIDMap.find(ev.peer);
                if (pidIt != EN_Internal::peerIDMap.end()) {
                    int uid = pidIt->second;

                    char addrBuf[64] = "unknown";
                    // ENet stores the address in ev.peer->address
                    enet_address_get_host_ip(&ev.peer->address, addrBuf, sizeof(addrBuf));

                    EN_Internal::EN_RawPacket raw;
                    raw.packetID    = hdr.packetID;
                    raw.fromID      = uid;
                    raw.fromAddress = addrBuf;
                    raw.data.assign(dataPtr, dataPtr + dataSize);
                    EN_Internal::hostIncoming[uid][hdr.packetID].push_back(std::move(raw));
                }
            }

            enet_pack