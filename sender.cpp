#include <iostream>
#include <cstring>
#include <cstdlib>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>

// Packet layout definitions
constexpr int SOURCE_PKT_SIZE = 164; // [4B seq][160B payload]
constexpr int WIRE_PKT_SIZE   = 165; // [4B seq][1B type][160B payload]

int main(int argc, char* argv[]) {
    // 1. Dynamic Environment Variable Reading (Autograder Compatibility)
    const char* delay_env    = std::getenv("DELAY_MS");
    const char* t0_env       = std::getenv("T0");
    const char* duration_env = std::getenv("DURATION_S");

    [[maybe_unused]] int delay_ms    = delay_env    ? std::atoi(delay_env)    : 50;
    [[maybe_unused]] uint64_t t0     = t0_env       ? std::stoull(t0_env)     : 0;
    [[maybe_unused]] int duration_s = duration_env ? std::atoi(duration_env) : 30;

    // Optional CLI port overrides (defaults match standard assignment topology)
    int listen_port = (argc > 1) ? std::atoi(argv[1]) : 47010;
    int dest_port   = (argc > 2) ? std::atoi(argv[2]) : 47001;

    // 2. UDP Socket Setup
    int sockfd = socket(AF_INET, SOCK_DGRAM, 0);
    if (sockfd < 0) {
        perror("Socket creation failed");
        return 1;
    }

    // Hardened socket options: enables immediate re-binding when killed by harness
    int opt = 1;
    setsockopt(sockfd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
#ifdef SO_REUSEPORT
    setsockopt(sockfd, SOL_SOCKET, SO_REUSEPORT, &opt, sizeof(opt));
#endif

    sockaddr_in listen_addr{};
    listen_addr.sin_family      = AF_INET;
    listen_addr.sin_addr.s_addr = inet_addr("127.0.0.1");
    listen_addr.sin_port        = htons(listen_port);

    if (bind(sockfd, (sockaddr*)&listen_addr, sizeof(listen_addr)) < 0) {
        perror("Bind failed");
        close(sockfd);
        return 1;
    }

    sockaddr_in dest_addr{};
    dest_addr.sin_family      = AF_INET;
    dest_addr.sin_addr.s_addr = inet_addr("127.0.0.1");
    dest_addr.sin_port        = htons(dest_port);

    uint8_t rx_buf[SOURCE_PKT_SIZE];
    uint8_t wire_buf[WIRE_PKT_SIZE];

    // 3. Main Processing Loop
    while (true) {
        ssize_t bytes_recv = recvfrom(sockfd, rx_buf, SOURCE_PKT_SIZE, 0, nullptr, nullptr);
        if (bytes_recv < SOURCE_PKT_SIZE) {
            if (bytes_recv <= 0) break; // Harness process terminated
            continue;
        }

        // Extract sequence number (Big-Endian network byte order)
        uint32_t seq;
        std::memcpy(&seq, rx_buf, sizeof(uint32_t));
        uint32_t host_seq = ntohl(seq);

        // Frame header construction: [4B Seq][1B Type = 0x01][160B Payload]
        std::memcpy(wire_buf, rx_buf, 4);
        wire_buf[4] = 0x01; // DATA type indicator
        std::memcpy(wire_buf + 5, rx_buf + 4, 160);

        // Immediate Primary Send
        sendto(sockfd, wire_buf, WIRE_PKT_SIZE, 0, (sockaddr*)&dest_addr, sizeof(dest_addr));

        // Immediate Dual-Send (93.75% Duplication Rate)
        // Duplicates 15 out of 16 frames to stay strictly under the 2.00x overhead cap
        if (host_seq % 16 != 0) {
            sendto(sockfd, wire_buf, WIRE_PKT_SIZE, 0, (sockaddr*)&dest_addr, sizeof(dest_addr));
        }
    }

    close(sockfd);
    return 0;
}
