#include <cstdint>
#include <cstdio>
#include <cstring>
#include "network_compat.h"
#include "xnet_compat.h"

int main() {
    if (XWSACleanup() != SOCKET_ERROR ||
        WSAGetLastError() != WSANOTINITIALISED)
        return 34;

    XNetStartupParams params{};
    params.cfgSizeOfStruct = sizeof(params);
    params.cfgKeyRegMax = 1;
    params.cfgSockMaxDgramSockets = 1;
    params.cfgSockMaxStreamSockets = 2;
    // Non-default values prove the transport applies the configured buffers.
    params.cfgSockDefaultRecvBufsizeInK = 24;
    params.cfgSockDefaultSendBufsizeInK = 32;
    if (XNetStartup(&params) != 0) return 1;

    // Ethernet status must expose only documented flags. Link-speed classes
    // are mutually exclusive, and wireless/speed details require an active link.
    const DWORD ethernetStatus = XNetGetEthernetLinkStatus();
    constexpr DWORD ethernetKnownFlags = XNET_ETHERNET_LINK_ACTIVE |
        XNET_ETHERNET_LINK_100MBPS | XNET_ETHERNET_LINK_10MBPS |
        XNET_ETHERNET_LINK_FULL_DUPLEX | XNET_ETHERNET_LINK_HALF_DUPLEX |
        XNET_ETHERNET_LINK_WIRELESS;
    if ((ethernetStatus & ~ethernetKnownFlags) ||
        ((ethernetStatus & XNET_ETHERNET_LINK_100MBPS) &&
         (ethernetStatus & XNET_ETHERNET_LINK_10MBPS)) ||
        ((ethernetStatus & (XNET_ETHERNET_LINK_100MBPS |
            XNET_ETHERNET_LINK_10MBPS | XNET_ETHERNET_LINK_WIRELESS)) &&
         !(ethernetStatus & XNET_ETHERNET_LINK_ACTIVE)))
        return 57;

    // A nested startup must not replace the first caller's quota configuration.
    XNetStartupParams nestedParams{};
    nestedParams.cfgSizeOfStruct = sizeof(nestedParams);
    nestedParams.cfgSockMaxDgramSockets = 8;
    nestedParams.cfgSockMaxStreamSockets = 32;
    if (XNetStartup(&nestedParams) != 0 || XNetCleanup() != 0)
        return 51;

    // XNetStartupParams socket quotas apply to all guest sockets, including accepts.
    const uint32_t quotaUdp = XboxNetSocketCreate(2);
    if (!quotaUdp || XboxNetSocketCreate(2) != 0 ||
        WSAGetLastError() != WSAENOBUFS ||
        XboxNetSocketClose(quotaUdp) != 0)
        return 44;
    const uint32_t quotaTcpA = XboxNetSocketCreate(1);
    const uint32_t quotaTcpB = XboxNetSocketCreate(1);
    if (!quotaTcpA || !quotaTcpB || XboxNetSocketCreate(1) != 0 ||
        WSAGetLastError() != WSAENOBUFS ||
        XboxNetSocketClose(quotaTcpA) != 0 ||
        XboxNetSocketClose(quotaTcpB) != 0)
        return 45;

    const SOCKET bufferProbe = XSocketCreate(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    int actualReceiveBuffer = 0, actualSendBuffer = 0;
    int optionLength = sizeof(int);
    if (bufferProbe == INVALID_SOCKET ||
        XSocketGetSockOpt(bufferProbe, SOL_SOCKET, SO_RCVBUF,
            reinterpret_cast<char*>(&actualReceiveBuffer), &optionLength) != 0 ||
        actualReceiveBuffer < 24 * 1024 ||
        XSocketGetSockOpt(bufferProbe, SOL_SOCKET, SO_SNDBUF,
            reinterpret_cast<char*>(&actualSendBuffer), &optionLength) != 0 ||
        actualSendBuffer < 32 * 1024) {
        if (bufferProbe != INVALID_SOCKET) XSocketClose(bufferProbe);
        XNetCleanup();
        return 53;
    }
    XSocketClose(bufferProbe);

    // Accepted TCP sockets consume the same stream-socket quota as created sockets.
    const SOCKET quotaListener = XSocketCreate(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    const SOCKET quotaClient = XSocketCreate(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    sockaddr_in quotaAddress{};
    quotaAddress.sin_family = AF_INET;
    quotaAddress.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    int quotaAddressLength = sizeof(quotaAddress);
    if (quotaListener == INVALID_SOCKET || quotaClient == INVALID_SOCKET ||
        XSocketBind(quotaListener, reinterpret_cast<sockaddr*>(&quotaAddress),
            sizeof(quotaAddress)) != 0 ||
        XSocketListen(quotaListener, 1) != 0 ||
        XSocketGetSockName(quotaListener, reinterpret_cast<sockaddr*>(&quotaAddress),
            &quotaAddressLength) != 0 ||
        XSocketConnect(quotaClient, reinterpret_cast<sockaddr*>(&quotaAddress),
            sizeof(quotaAddress)) != 0 ||
        XSocketAccept(quotaListener, nullptr, nullptr) != INVALID_SOCKET ||
        XSocketGetLastError() != WSAENOBUFS) {
        if (quotaClient != INVALID_SOCKET) XSocketClose(quotaClient);
        if (quotaListener != INVALID_SOCKET) XSocketClose(quotaListener);
        return 49;
    }
    XSocketClose(quotaClient);
    XSocketClose(quotaListener);

    // A zeroed startup structure must select the documented safe defaults.
    if (XNetCleanup() != 0) return 46;
    XNetStartupParams defaults{};
    defaults.cfgSizeOfStruct = sizeof(defaults);
    if (XNetStartup(&defaults) != 0) return 47;
    uint32_t defaultUdp[8]{};
    uint32_t defaultTcp[32]{};
    bool defaultsOk = true;
    for (auto& socket : defaultUdp) {
        socket = XboxNetSocketCreate(2);
        if (!socket) { defaultsOk = false; break; }
    }
    if (defaultsOk && (XboxNetSocketCreate(2) != 0 ||
        WSAGetLastError() != WSAENOBUFS)) defaultsOk = false;
    for (auto& socket : defaultUdp) if (socket) XboxNetSocketClose(socket);
    if (defaultsOk) {
        for (auto& socket : defaultTcp) {
            socket = XboxNetSocketCreate(1);
            if (!socket) { defaultsOk = false; break; }
        }
    }
    if (defaultsOk && (XboxNetSocketCreate(1) != 0 ||
        WSAGetLastError() != WSAENOBUFS)) defaultsOk = false;
    for (auto& socket : defaultTcp) if (socket) XboxNetSocketClose(socket);
    // The remaining loopback checks need a receiver and a sender at once.
    // The one-socket quota was already verified above; raise it for this phase.
    params.cfgSockMaxDgramSockets = 2;
    params.cfgSockMaxStreamSockets = 3;
    if (XNetCleanup() != 0 || !defaultsOk || XNetStartup(&params) != 0)
        return 48;

    WSADATA startupData{};
    if (XWSAStartup(MAKEWORD(2, 2), &startupData) != 0 ||
        startupData.wVersion != MAKEWORD(2, 2)) {
        XNetCleanup();
        return 28;
    }
    WSAEVENT eventProbe = XWSACreateEvent();
    if (!eventProbe || !XWSASetEvent(eventProbe) ||
        XWSAWaitForMultipleEvents(1, &eventProbe, TRUE, 0, FALSE) != WSA_WAIT_EVENT_0 ||
        !XWSAResetEvent(eventProbe) ||
        XWSAWaitForMultipleEvents(1, &eventProbe, TRUE, 0, FALSE) != WSA_WAIT_TIMEOUT ||
        !XWSACloseEvent(eventProbe)) {
        if (eventProbe) XWSACloseEvent(eventProbe);
        XWSACleanup();
        XNetCleanup();
        return 29;
    }

    BYTE randomBytes[32]{};
    if (XNetRandom(nullptr, sizeof(randomBytes)) != WSAEFAULT ||
        XNetRandom(randomBytes, sizeof(randomBytes)) != 0)
        return 11;
    bool randomHasData = false;
    for (BYTE value : randomBytes) randomHasData = randomHasData || value != 0;
    if (!randomHasData) return 12;

    XNKID firstId{}, secondId{};
    XNKEY firstKey{}, secondKey{};
    if (XNetCreateKey(&firstId, &firstKey) != 0 ||
        XNetCreateKey(&secondId, &secondKey) != 0 ||
        (firstId.ab[0] & 0xF0u) != 0 ||
        XNetRegisterKey(&firstId, &firstKey) != 0 ||
        XNetRegisterKey(&firstId, &firstKey) != WSAEALREADY ||
        XNetRegisterKey(&secondId, &secondKey) != WSAENOMORE ||
        XNetUnregisterKey(&firstId) != 0 ||
        XNetUnregisterKey(&firstId) != WSAEINVAL)
        return 13;

    WSAEVENT dnsEvent = WSACreateEvent();
    XNDNS* dns = nullptr;
    if (!dnsEvent || XNetDnsLookup("localhost", dnsEvent, &dns) != 0 ||
        !dns || dns->iStatus != WSAEINPROGRESS ||
        WSAWaitForMultipleEvents(1, &dnsEvent, TRUE, 5000, FALSE) != WSA_WAIT_EVENT_0 ||
        dns->iStatus != 0 || dns->cina == 0) {
        if (dns) XNetDnsRelease(dns);
        if (dnsEvent) WSACloseEvent(dnsEvent);
        XNetCleanup();
        return 1;
    }
    XNetDnsRelease(dns);
    WSACloseEvent(dnsEvent);

    // Server-address conversion is a byte-order compatibility shim; it
    // must validate startup, service IDs, and null output pointers.
    IN_ADDR serverAddress{}, mappedAddress{}, roundTripServerAddress{};
    serverAddress.s_addr = 0x0100007Fu; // host-order 127.0.0.1
    if (XNetServerToInAddr(serverAddress, 1, &mappedAddress) != 0 ||
        mappedAddress.s_addr != htonl(serverAddress.s_addr) ||
        XNetInAddrToServer(mappedAddress, &roundTripServerAddress) != 0 ||
        roundTripServerAddress.s_addr != serverAddress.s_addr ||
        XNetServerToInAddr(serverAddress, 0, &mappedAddress) != WSAEINVAL ||
        WSAGetLastError() != WSAEINVAL ||
        XNetServerToInAddr(serverAddress, 1, nullptr) != WSAEFAULT ||
        WSAGetLastError() != WSAEFAULT ||
        XNetInAddrToServer(mappedAddress, nullptr) != WSAEFAULT ||
        WSAGetLastError() != WSAEFAULT) {
        XNetCleanup();
        return 27;
    }

    // QoS listener control-plane lifecycle is implemented. The wire-level
    // authenticated Xbox probe responder remains deliberately unsupported.
    XNKID qosKey{};
    XNKEY qosSessionKey{};
    if (XNetCreateKey(&qosKey, &qosSessionKey) != 0 ||
        XNetRegisterKey(&qosKey, &qosSessionKey) != 0)
        return 52;
    BYTE qosData[] = {0x51, 0x4F, 0x53, 0x21};
    BYTE oversizedQosData[257]{};
    if (XNetQosListen(&qosKey, oversizedQosData, sizeof(oversizedQosData),
            0, XNET_QOS_LISTEN_ENABLE | XNET_QOS_LISTEN_SET_DATA) != WSAEMSGSIZE ||
        XNetQosListen(&qosKey, qosData, sizeof(qosData), 64000,
            XNET_QOS_LISTEN_ENABLE | XNET_QOS_LISTEN_SET_DATA |
            XNET_QOS_LISTEN_SET_BITSPERSEC) != 0)
        return 56;
    XNQOSLISTENSTATS qosStats{};
    qosStats.dwSizeOfStruct = sizeof(qosStats);
    if (XNetQosGetListenStats(&qosKey, &qosStats) != 0 ||
        qosStats.dwSizeOfStruct != sizeof(qosStats) ||
        XNetQosListen(&qosKey, nullptr, 0, 0, XNET_QOS_LISTEN_DISABLE) != 0 ||
        XNetQosListen(&qosKey, nullptr, 0, 0, XNET_QOS_LISTEN_RELEASE) != 0 ||
        XNetQosGetListenStats(&qosKey, &qosStats) != WSAEINVAL ||
        XNetUnregisterKey(&qosKey) != 0)
        return 54;
    XNQOS* qosResult = reinterpret_cast<XNQOS*>(1);
    XNQOS qosStorage{};
    if (XNetQosListen(&qosKey, nullptr, 0, 0, XNET_QOS_LISTEN_ENABLE) != WSAEINVAL ||
        XNetQosLookup(0, nullptr, nullptr, nullptr, 0, nullptr, nullptr,
            0, 0, 0, nullptr, &qosResult) != WSAEOPNOTSUPP ||
        qosResult != nullptr || WSAGetLastError() != WSAEOPNOTSUPP ||
        XNetQosServiceLookup(0, nullptr, &qosResult) != WSAEOPNOTSUPP ||
        qosResult != nullptr || WSAGetLastError() != WSAEOPNOTSUPP ||
        XNetQosRelease(&qosStorage) != WSAEOPNOTSUPP ||
        WSAGetLastError() != WSAEOPNOTSUPP) {
        XNetCleanup();
        return 55;
    }

    if (XSocketInet_Addr("127.0.0.1") != htonl(INADDR_LOOPBACK) ||
        XSocketInet_Addr("not-an-ip") != INADDR_NONE ||
        WSAGetLastError() != WSAEINVAL) {
        XNetCleanup();
        return 33;
    }

    char addressText[16]{};
    IN_ADDR loopbackAddress{};
    loopbackAddress.s_addr = htonl(INADDR_LOOPBACK);
    if (XNetInAddrToString(loopbackAddress, addressText, sizeof(addressText)) != 0 ||
        std::strcmp(addressText, "127.0.0.1") != 0 ||
        XNetInAddrToString(loopbackAddress, addressText, 2) == 0) {
        XNetCleanup();
        return 23;
    }

    XNADDR localTitleAddress{};
    DWORD localTitleFlags = XNetGetTitleXnAddr(&localTitleAddress);
    DWORD localPlatform = 0;
    XNADDR debugAddress{};
    WORD systemLinkPort = 0;
    if (!(localTitleFlags & XNET_GET_XNADDR_ETHERNET) ||
        !(localTitleFlags & (XNET_GET_XNADDR_STATIC | XNET_GET_XNADDR_DHCP)) ||
        XNetGetXnAddrPlatform(&localTitleAddress, &localPlatform) != 0 ||
        localPlatform != XNET_XNADDR_PLATFORM_WINPC ||
        XNetGetDebugXnAddr(&debugAddress) != XNET_GET_XNADDR_NONE ||
        XNetGetBroadcastVersionStatus(FALSE) != 0 ||
        XNetGetSystemLinkPort(&systemLinkPort) != 0 || systemLinkPort != 3074 ||
        XNetSetSystemLinkPort(3075) != WSAEOPNOTSUPP ||
        WSAGetLastError() != WSAEOPNOTSUPP) {
        XNetCleanup();
        return 43;
    }

    XNKID mappingKeyId{};
    XNKEY mappingKey{};
    XNADDR peerXnAddr{};
    peerXnAddr.ina.s_addr = htonl(INADDR_LOOPBACK);
    peerXnAddr.inaOnline.s_addr = htonl(INADDR_LOOPBACK);
    peerXnAddr.abEnet[0] = 0x02;
    peerXnAddr.abEnet[5] = 0x42;
    IN_ADDR peerInAddr{};
    XNADDR roundTripXnAddr{};
    XNKID roundTripKeyId{};
    if (XNetCreateKey(&mappingKeyId, &mappingKey) != 0 ||
        XNetRegisterKey(&mappingKeyId, &mappingKey) != 0 ||
        XNetXnAddrToInAddr(&peerXnAddr, &mappingKeyId, &peerInAddr) != 0 ||
        peerInAddr.s_addr != htonl(INADDR_LOOPBACK) ||
        XNetTsAddrToInAddr(&peerXnAddr, 1, &mappingKeyId, &peerInAddr) != 0 ||
        XNetInAddrToXnAddr(peerInAddr, &roundTripXnAddr, &roundTripKeyId) != 0 ||
        std::memcmp(&roundTripXnAddr, &peerXnAddr, sizeof(peerXnAddr)) != 0 ||
        std::memcmp(&roundTripKeyId, &mappingKeyId, sizeof(mappingKeyId)) != 0) {
        XNetCleanup();
        return 41;
    }

    uint32_t loopback = 0;
    if (XboxNetResolveIPv4("localhost", &loopback) != 0 || loopback == 0) {
        XNetCleanup();
        return 2;
    }
    // Invalid guest tokens must report a useful Winsock error, not just -1.
    if (XboxNetSocketSend(0xFFFFFFFFu, "x", 1, 0) != SOCKET_ERROR ||
        WSAGetLastError() != WSAENOTSOCK) {
        XNetCleanup();
        return 14;
    }
    if (XSocketSend(static_cast<SOCKET>(0xFFFFFFFEu), "x", 1, 0) != SOCKET_ERROR ||
        WSAGetLastError() != WSAENOTSOCK ||
        XSocketCreate(AF_INET, SOCK_RAW, IPPROTO_RAW) != INVALID_SOCKET ||
        WSAGetLastError() != WSAESOCKTNOSUPPORT) {
        XNetCleanup();
        return 24;
    }
    XSocketSetLastError(WSAEINTR);
    if (XSocketGetLastError() != WSAEINTR) {
        XNetCleanup();
        return 25;
    }
    const uint32_t tcp = XboxNetSocketCreate(1);
    const uint32_t udp = XboxNetSocketCreate(2);
    if (!tcp || !udp || tcp == udp) {
        if (tcp) XboxNetSocketClose(tcp);
        if (udp) XboxNetSocketClose(udp);
        XboxNetCleanup();
        return 3;
    }
    if (XboxNetSocketSetNonBlocking(udp, 1) != 0) { XboxNetSocketClose(tcp); XboxNetSocketClose(udp); XboxNetCleanup(); return 4; }
    XboxNetSocketClose(tcp);
    XboxNetSocketClose(udp);

    // Exercise the XSocket-facing token ABI with a real UDP loopback datagram.
    const SOCKET receiver = XSocketCreate(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    const SOCKET sender = XSocketCreate(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (receiver == INVALID_SOCKET || sender == INVALID_SOCKET) {
        if (receiver != INVALID_SOCKET) XSocketClose(receiver);
        if (sender != INVALID_SOCKET) XSocketClose(sender);
        XNetCleanup();
        return 5;
    }
    DWORD timeout = 2000;
    WSAEVENT udpEvent = XWSACreateEvent();
    if (!udpEvent || XWSAEventSelect(receiver, udpEvent, FD_READ) != 0) {
        if (udpEvent) XWSACloseEvent(udpEvent);
        XSocketClose(receiver); XSocketClose(sender); XNetCleanup(); return 30;
    }
    if (XSocketSetSockOpt(receiver, SOL_SOCKET, SO_RCVTIMEO,
            reinterpret_cast<const char*>(&timeout), sizeof(timeout)) != 0) {
        XSocketClose(receiver); XSocketClose(sender); XNetCleanup(); return 6;
    }
    sockaddr_in local{};
    local.sin_family = AF_INET;
    local.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (XSocketBind(receiver, reinterpret_cast<sockaddr*>(&local), sizeof(local)) != 0) {
        XSocketClose(receiver); XSocketClose(sender); XNetCleanup(); return 7;
    }
    int localLength = sizeof(local);
    if (XSocketGetSockName(receiver, reinterpret_cast<sockaddr*>(&local), &localLength) != 0) {
        XSocketClose(receiver); XSocketClose(sender); XNetCleanup(); return 8;
    }
    const char payload[] = "insignia-xnet-smoke";
    sockaddr_in mappedTarget = local;
    mappedTarget.sin_addr = peerInAddr;
    if (XSocketSendTo(sender, payload, sizeof(payload), 0,
            reinterpret_cast<sockaddr*>(&mappedTarget), sizeof(mappedTarget)) != sizeof(payload)) {
        XSocketClose(receiver); XSocketClose(sender); XNetCleanup(); return 9;
    }
    if (XWSAWaitForMultipleEvents(1, &udpEvent, TRUE, 2000, FALSE) != WSA_WAIT_EVENT_0) {
        XWSACloseEvent(udpEvent); XSocketClose(receiver); XSocketClose(sender); XNetCleanup(); return 31;
    }
    char received[64]{};
    sockaddr_in peer{};
    int peerLength = sizeof(peer);
    const int bytes = XSocketRecvFrom(receiver, received, sizeof(received), 0,
        reinterpret_cast<sockaddr*>(&peer), &peerLength);
    if (bytes != sizeof(payload) || std::memcmp(received, payload, sizeof(payload)) != 0) {
        XSocketClose(receiver); XSocketClose(sender); XNetCleanup(); return 10;
    }
    if (XNetUnregisterInAddr(peerInAddr) != 0 ||
        XNetInAddrToXnAddr(peerInAddr, &roundTripXnAddr, &roundTripKeyId) != WSAEINVAL ||
        XNetUnregisterKey(&mappingKeyId) != 0) {
        XWSACloseEvent(udpEvent); XSocketClose(receiver); XSocketClose(sender); XNetCleanup(); return 42;
    }
    XWSACloseEvent(udpEvent);
    XSocketClose(receiver);
    XSocketClose(sender);

    // Exercise the TCP listen/connect/accept/send/receive path on loopback.
    const SOCKET listener = XSocketCreate(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    const SOCKET client = XSocketCreate(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (listener == INVALID_SOCKET || client == INVALID_SOCKET) {
        if (listener != INVALID_SOCKET) XSocketClose(listener);
        if (client != INVALID_SOCKET) XSocketClose(client);
        XNetCleanup();
        return 15;
    }
    sockaddr_in listenAddress{};
    listenAddress.sin_family = AF_INET;
    listenAddress.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (XSocketBind(listener, reinterpret_cast<sockaddr*>(&listenAddress), sizeof(listenAddress)) != 0 ||
        XSocketListen(listener, 4) != 0) {
        XSocketClose(listener); XSocketClose(client); XNetCleanup(); return 16;
    }
    int listenLength = sizeof(listenAddress);
    if (XSocketGetSockName(listener, reinterpret_cast<sockaddr*>(&listenAddress), &listenLength) != 0 ||
        XSocketConnect(client, reinterpret_cast<sockaddr*>(&listenAddress), sizeof(listenAddress)) != 0) {
        XSocketClose(listener); XSocketClose(client); XNetCleanup(); return 17;
    }
    fd_set readable{};
    FD_ZERO(&readable);
    FD_SET(listener, &readable);
    timeval selectTimeout{};
    selectTimeout.tv_sec = 2;
    const int selected = XSocketSelect(0, &readable, nullptr, nullptr, &selectTimeout);
    if (selected != 1 || !FD_ISSET(listener, &readable) ||
        !XWSAFDIsSet(listener, &readable)) {
        XSocketClose(listener); XSocketClose(client); XNetCleanup(); return 26;
    }
    const SOCKET accepted = XSocketAccept(listener, nullptr, nullptr);
    if (accepted == INVALID_SOCKET) {
        XSocketClose(listener); XSocketClose(client); XNetCleanup(); return 18;
    }
    const char tcpPayload[] = "xnet-tcp-loopback";
    if (XSocketSend(client, tcpPayload, sizeof(tcpPayload), 0) != sizeof(tcpPayload)) {
        XSocketClose(accepted); XSocketClose(listener); XSocketClose(client); XNetCleanup(); return 19;
    }
    char tcpReceived[64]{};
    if (XSocketRecv(accepted, tcpReceived, sizeof(tcpReceived), 0) != sizeof(tcpPayload) ||
        std::memcmp(tcpReceived, tcpPayload, sizeof(tcpPayload)) != 0) {
        XSocketClose(accepted); XSocketClose(listener); XSocketClose(client); XNetCleanup(); return 20;
    }
    WSAEVENT recvEvent = XSocketWSACreateEvent();
    WSAEVENT sendEvent = XSocketWSACreateEvent();
    WSAOVERLAPPED recvOv{};
    WSAOVERLAPPED sendOv{};
    recvOv.hEvent = recvEvent;
    sendOv.hEvent = sendEvent;
    char asyncBuffer[64]{};
    WSABUF recvBuf{static_cast<ULONG>(sizeof(asyncBuffer)), asyncBuffer};
    WSABUF sendBuf{static_cast<ULONG>(sizeof(tcpPayload)), const_cast<char*>(tcpPayload)};
    DWORD asyncFlags = 0, asyncReceived = 0, asyncSent = 0;
    if (!recvEvent || !sendEvent ||
        XSocketWSARecv(accepted, &recvBuf, 1, nullptr, &asyncFlags, &recvOv, nullptr) != SOCKET_ERROR ||
        XSocketWSAGetLastError() != WSA_IO_PENDING ||
        XSocketWSASend(client, &sendBuf, 1, &asyncSent, 0, &sendOv, nullptr) != 0 ||
        XSocketWSAWaitForMultipleEvents(1, &recvEvent, TRUE, 2000, FALSE) != WSA_WAIT_EVENT_0 ||
        !XSocketWSAGetOverlappedResult(accepted, &recvOv, &asyncReceived, FALSE, &asyncFlags) ||
        asyncReceived != sizeof(tcpPayload) ||
        std::memcmp(asyncBuffer, tcpPayload, sizeof(tcpPayload)) != 0 ||
        XSocketWSAWaitForMultipleEvents(1, &sendEvent, TRUE, 2000, FALSE) != WSA_WAIT_EVENT_0 ||
        !XSocketWSAGetOverlappedResult(client, &sendOv, &asyncSent, FALSE, &asyncFlags) ||
        asyncSent != sizeof(tcpPayload)) {
        if (recvEvent) XSocketWSACloseEvent(recvEvent);
        if (sendEvent) XSocketWSACloseEvent(sendEvent);
        XSocketClose(accepted); XSocketClose(listener); XSocketClose(client); XNetCleanup(); return 34;
    }
    XSocketWSACloseEvent(recvEvent);
    XSocketWSACloseEvent(sendEvent);

    const SOCKET udpReceiver = XSocketCreate(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    const SOCKET udpSender = XSocketCreate(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    WSAEVENT udpOverlappedEvent = XSocketWSACreateEvent();
    sockaddr_in udpAddress{};
    udpAddress.sin_family = AF_INET;
    udpAddress.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (udpReceiver == INVALID_SOCKET || udpSender == INVALID_SOCKET || !udpOverlappedEvent ||
        XSocketBind(udpReceiver, reinterpret_cast<sockaddr*>(&udpAddress), sizeof(udpAddress)) != 0) {
        if (udpOverlappedEvent) XSocketWSACloseEvent(udpOverlappedEvent);
        if (udpReceiver != INVALID_SOCKET) XSocketClose(udpReceiver);
        if (udpSender != INVALID_SOCKET) XSocketClose(udpSender);
        XSocketClose(accepted); XSocketClose(listener); XSocketClose(client); XNetCleanup(); return 35;
    }
    int udpAddressLength = sizeof(udpAddress);
    if (XSocketGetSockName(udpReceiver, reinterpret_cast<sockaddr*>(&udpAddress), &udpAddressLength) != 0) {
        XSocketWSACloseEvent(udpOverlappedEvent); XSocketClose(udpReceiver); XSocketClose(udpSender);
        XSocketClose(accepted); XSocketClose(listener); XSocketClose(client); XNetCleanup(); return 36;
    }
    WSAOVERLAPPED udpOv{};
    udpOv.hEvent = udpOverlappedEvent;
    char udpBuffer[64]{};
    WSABUF udpRecvBuf{static_cast<ULONG>(sizeof(udpBuffer)), udpBuffer};
    sockaddr_in udpPeer{};
    int udpPeerLength = sizeof(udpPeer);
    DWORD udpFlags = 0, udpReceived = 0, udpSent = 0;
    const char udpPayload[] = "xnet-overlapped-udp";
    WSABUF udpSendBuf{static_cast<ULONG>(sizeof(udpPayload)), const_cast<char*>(udpPayload)};
    if (XSocketWSARecvFrom(udpReceiver, &udpRecvBuf, 1, nullptr, &udpFlags,
            reinterpret_cast<sockaddr*>(&udpPeer), &udpPeerLength, &udpOv, nullptr) != SOCKET_ERROR ||
        XSocketWSAGetLastError() != WSA_IO_PENDING ||
        XSocketWSASendTo(udpSender, &udpSendBuf, 1, &udpSent, 0,
            reinterpret_cast<sockaddr*>(&udpAddress), sizeof(udpAddress), nullptr, nullptr) != 0 ||
        XSocketWSAWaitForMultipleEvents(1, &udpOverlappedEvent, TRUE, 2000, FALSE) != WSA_WAIT_EVENT_0 ||
        !XSocketWSAGetOverlappedResult(udpReceiver, &udpOv, &udpReceived, FALSE, &udpFlags) ||
        udpReceived != sizeof(udpPayload) ||
        std::memcmp(udpBuffer, udpPayload, sizeof(udpPayload)) != 0 ||
        udpPeer.sin_family != AF_INET || udpPeer.sin_addr.s_addr != htonl(INADDR_LOOPBACK)) {
        XSocketWSACloseEvent(udpOverlappedEvent); XSocketClose(udpReceiver); XSocketClose(udpSender);
        XSocketClose(accepted); XSocketClose(listener); XSocketClose(client); XNetCleanup(); return 37;
    }
    // Verify explicit cancellation completes a pending overlapped receive.
    WSAResetEvent(udpOverlappedEvent);
    WSAOVERLAPPED cancelOv{};
    cancelOv.hEvent = udpOverlappedEvent;
    char cancelBuffer[8]{};
    WSABUF cancelBuf{static_cast<ULONG>(sizeof(cancelBuffer)), cancelBuffer};
    sockaddr_in cancelPeer{};
    int cancelPeerLength = sizeof(cancelPeer);
    DWORD cancelFlags = 0, cancelBytes = 0;
    if (XSocketWSARecvFrom(udpReceiver, &cancelBuf, 1, nullptr, &cancelFlags,
            reinterpret_cast<sockaddr*>(&cancelPeer), &cancelPeerLength, &cancelOv, nullptr) != SOCKET_ERROR ||
        XSocketWSAGetLastError() != WSA_IO_PENDING ||
        XSocketWSACancelOverlappedIO(udpReceiver) != 0 ||
        XSocketWSAWaitForMultipleEvents(1, &udpOverlappedEvent, TRUE, 2000, FALSE) != WSA_WAIT_EVENT_0 ||
        XSocketWSAGetOverlappedResult(udpReceiver, &cancelOv, &cancelBytes, FALSE, &cancelFlags) != FALSE ||
        XSocketWSAGetLastError() != WSA_OPERATION_ABORTED) {
        XSocketWSACloseEvent(udpOverlappedEvent); XSocketClose(udpReceiver); XSocketClose(udpSender);
        XSocketClose(accepted); XSocketClose(listener); XSocketClose(client); XNetCleanup(); return 38;
    }
    XSocketWSACloseEvent(udpOverlappedEvent);
    XSocketClose(udpReceiver);
    XSocketClose(udpSender);
    XSocketClose(accepted);
    XSocketClose(listener);
    XSocketClose(client);

    if (XWSACleanup() != 0) {
        XNetCleanup();
        return 32;
    }

    // Final cleanup must not tear Winsock down while a DNS worker is active.
    WSAEVENT cleanupDnsEvent = WSACreateEvent();
    XNDNS* cleanupDns = nullptr;
    if (!cleanupDnsEvent || XNetDnsLookup("localhost", cleanupDnsEvent, &cleanupDns) != 0 ||
        !cleanupDns) {
        if (cleanupDns) XNetDnsRelease(cleanupDns);
        if (cleanupDnsEvent) WSACloseEvent(cleanupDnsEvent);
        XNetCleanup();
        return 21;
    }
    XNetCleanup();
    if (WSAWaitForMultipleEvents(1, &cleanupDnsEvent, TRUE, 5000, FALSE) != WSA_WAIT_EVENT_0 ||
        cleanupDns->iStatus != 0 || cleanupDns->cina == 0) {
        XNetDnsRelease(cleanupDns);
        WSACloseEvent(cleanupDnsEvent);
        return 22;
    }
    XNetDnsRelease(cleanupDns);
    WSACloseEvent(cleanupDnsEvent);
    if (XboxNetSocketCreate(1) != 0 ||
        WSAGetLastError() != WSANOTINITIALISED)
        return 50;
    std::puts("network_smoke: async DNS, TCP/UDP loopback, socket quotas, and cleanup checks passed");
    return 0;
}
