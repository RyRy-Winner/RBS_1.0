#pragma once

// ─────────────────────────────────────────────────────────────────────────────
//  easyNetwork.h  —  Simple LAN networking for Raylib/ScrEngine projects
//
//  Backend: ENet (zpl-c fork) for reliable UDP connections
//           Raw UDP socket for LAN host discovery
//
//  Serialization: T must be trivially copyable (plain structs, ints, floats).
//                 Do NOT put std::string / std::vector inside T.
//
//  Threading: Single-threaded. Call pollNetwork() once per frame.
// ─────────────────────────────────────────────────────────────────────────────

#include <string>
#include <vector>
#include <optional>
#include <functional>
#include <deque>
#include <unordered_map>
#include <cstring>
#include <cassert>
#include <type_traits>

// Forward-declare ENet types so users don't need enet.h themselves
struct _ENetHost;
struct _ENetPeer;

// ─── Constants ───────────────────────────────────────────────────────────────

constexpr int   EN_DEFAULT_PORT      = 7777;
constexpr int   EN_DISCOVERY_PORT    = 7778; // UDP broadcast port for findHosts()
constexpr float EN_DEFAULT_SEARCH_MS = 1000.0f;

// ─── Public Structs ──────────────────────────────────────────────────────────

struct Host {
    std::string name;
    std::string address;
    int         port;
    int         currentLinked;
    int         maxLinked;
};

// What the CLIENT constructs to send to the host
template <typename T>
struct OutboundPacket {
    static_assert(std::is_trivially_copyable<T>::value,
        "[easyNetwork] Packet data type T must be trivially copyable. "
        "Remove std::string / std::vector / pointers from your packet struct.");
    int packetID;
    T   data;
};

// What the HOST receives from a client
template <typename T>
struct ClientPacket {
    static_assert(std::is_trivially_copyable<T>::value,
        "[easyNetwork] Packet data type T must be trivially copyable.");
    std::string fromAddress;
    int         fromID;
    int         packetID;
    T           data;
};

// What the CLIENT receives from the host
template <typename T>
struct HostPacket {
    static_assert(std::is_trivially_copyable<T>::value,
        "[easyNetwork] Packet data type T must be trivially copyable.");
    int packetID;
    T   data;
};

// ─────────────────────────────────────────────────────────────────────────────
//  Internal wire format (users never touch this directly)
// ─────────────────────────────────────────────────────────────────────────────

// Every ENet packet payload starts with this header
struct EN_WireHeader {
    int packetID;
    int dataSize;   // bytes of payload that follow
};

// Internal queued packet (type-erased, stored as raw bytes)
struct EN_RawPacket {
    int              packetID;
    int              fromID;      // 0 when coming from host; userID when from client
    std::string      fromAddress;
    std::vector<char> data;       // raw bytes of T
};

// ─────────────────────────────────────────────────────────────────────────────
//  Internal state (defined in easyNetwork.cpp, not for user use)
// ─────────────────────────────────────────────────────────────────────────────

namespace EN_Internal {
    // Indexed by userID → queue of raw incoming packets from that user
    using PacketQueue = std::deque<EN_RawPacket>;

    extern _ENetHost* enetHost;       // ENet host object (host or client side)
    extern _ENetPeer* serverPeer;     // Non-null on client: the server peer

    extern bool hostMode;
    extern bool clientMode;
    extern int  myUserID;             // Assigned by host on connect
    extern int  maxClients;

    // Host: maps userID → ENetPeer*
    extern std::unordered_map<int, _ENetPeer*> peerMap;

    // Host: maps ENetPeer* → userID
    extern std::unordered_map<_ENetPeer*, int> peerIDMap;

    // Incoming packet queues
    // For client: keyed by packetID
    extern std::unordered_map<int, PacketQueue> clientIncoming;
    // For host: keyed by userID → (packetID → queue)
    extern std::unordered_map<int, std::unordered_map<int, PacketQueue>> hostIncoming;

    extern int nextUserID;

    // Sends a raw ENet packet (used internally by templated functions)
    bool sendRaw(_ENetPeer* peer, int packetID, const void* data, int dataSize, bool reliable = true);

    // Builds a wire-format payload: [EN_WireHeader][data bytes]
    std::vector<char> buildPayload(int packetID, const void* data, int dataSize);
}

// ─────────────────────────────────────────────────────────────────────────────
//  Discovery & Setup
// ─────────────────────────────────────────────────────────────────────────────

// Broadcasts a LAN discovery ping and collects responses for searchDurationMs.
// Returns all hosts that replied.
std::vector<Host> findHosts(float searchDurationMs = EN_DEFAULT_SEARCH_MS,
                             int   port             = EN_DEFAULT_PORT);

// Start hosting. Blocks until ENet is ready, then returns.
void becomeHost(const std::string& name, int maxClients, int port = EN_DEFAULT_PORT);

// ─────────────────────────────────────────────────────────────────────────────
//  Shared
// ─────────────────────────────────────────────────────────────────────────────

bool isHost();
bool isClient();
int  connectedUsers();

// Call once per frame (in UserUpdate). Drives all ENet events & callbacks.
void pollNetwork();

// ─────────────────────────────────────────────────────────────────────────────
//  Client API
// ─────────────────────────────────────────────────────────────────────────────

void joinHost(Host host);
void disconnect();
int  getMyUserID();
Host getHostInfo();

template <typename T>
bool clientSendPacket(OutboundPacket<T> packet) {
    if (!EN_Internal::clientMode || !EN_Internal::serverPeer) return false;
    return EN_Internal::sendRaw(
        EN_Internal::serverPeer,
        packet.packetID,
        &packet.data,
        sizeof(T)
    );
}

// Returns the oldest un-checked packet with the given packetID, or nullopt.
// Packets are queued; each call pops one.
template <typename T>
std::optional<HostPacket<T>> clientGetPacket(int packetID) {
    static_assert(std::is_trivially_copyable<T>::value,
        "[easyNetwork] T must be trivially copyable.");
    if (!EN_Internal::clientMode) return std::nullopt;

    auto& queues = EN_Internal::clientIncoming;
    auto  it     = queues.find(packetID);
    if (it == queues.end() || it->second.empty()) return std::nullopt;

    EN_RawPacket raw = it->second.front();
    it->second.pop_front();

    if ((int)raw.data.size() != sizeof(T)) return std::nullopt; // size mismatch guard

    HostPacket<T> out;
    out.packetID = raw.packetID;
    std::memcpy(&out.data, raw.data.data(), sizeof(T));
    return out;
}

// Total pending packets for client. packetID = -1 means across all IDs.
int clientPendingPacketCount(int packetID = -1);

// ─────────────────────────────────────────────────────────────────────────────
//  Host API
// ─────────────────────────────────────────────────────────────────────────────

void endHosting();
void kickClient(int userID);

// userID = -1 broadcasts to all connected clients
template <typename T>
bool hostSendPacket(HostPacket<T> packet, int userID = -1) {
    if (!EN_Internal::hostMode) return false;

    if (userID == -1) {
        bool ok = true;
        for (auto& [id, peer] : EN_Internal::peerMap) {
            ok &= EN_Internal::sendRaw(peer, packet.packetID, &packet.data, sizeof(T));
        }
        return ok;
    }

    auto it = EN_Internal::peerMap.find(userID);
    if (it == EN_Internal::peerMap.end()) return false;
    return EN_Internal::sendRaw(it->second, packet.packetID, &packet.data, sizeof(T));
}

// packetID = -1: accept any packetID. userID = -1: accept from any user.
// Returns the oldest matching un-checked packet, or nullopt.
template <typename T>
std::optional<ClientPacket<T>> hostGetPacket(int packetID = -1, int userID = -1) {
    static_assert(std::is_trivially_copyable<T>::value,
        "[easyNetwork] T must be trivially copyable.");
    if (!EN_Internal::hostMode) return std::nullopt;

    // Iterate over users
    for (auto& [uid, pidMap] : EN_Internal::hostIncoming) {
        if (userID != -1 && uid != userID) continue;

        for (auto& [pid, queue] : pidMap) {
            if (packetID != -1 && pid != packetID) continue;
            if (queue.empty()) continue;

            EN_RawPacket raw = queue.front();
            queue.pop_front();

            if ((int)raw.data.size() != sizeof(T)) continue;

            ClientPacket<T> out;
            out.fromAddress = raw.fromAddress;
            out.fromID      = raw.fromID;
            out.packetID    = raw.packetID;
            std::memcpy(&out.data, raw.data.data(), sizeof(T));
            return out;
        }
    }
    return std::nullopt;
}

// packetID = -1: total across all IDs. userID = -1: total across all users.
int hostPendingPacketCount(int packetID = -1, int userID = -1);

// ─────────────────────────────────────────────────────────────────────────────
//  Callbacks  —  assign these before calling pollNetwork()
// ─────────────────────────────────────────────────────────────────────────────

extern std::function<void()>      onClientConnect;             // fires on the client when connected
extern std::function<void(int)>   onClientConnectAsHost;       // fires on the host when a client joins (int = userID)
extern std::function<void()>      onClientDisconnect;          // fires on the client when disconnected
extern std::function<void(int)>   onClientDisconnectAsHost;    // fires on the host when a client leaves (int = userID)