#pragma once

#include <iostream>
#include <string>
#include <sstream>
#include <sys/epoll.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <fcntl.h>
#include <cerrno>
#include <cstring>

#include "macros.h"
#include "common/logger.h"

namespace Common {
    struct SocketCfg {
        std::string ip_;
        std::string iface_;
        int  port_              = -1;
        bool is_udp_            = false;
        bool is_listening_      = false;
        bool needs_so_timestamp_ = false;

        auto toString() const {
            std::stringstream ss;
            ss << "SocketCfg[ip:" << ip_
               << " iface:" << iface_
               << " port:" << port_
               << " is_udp:" << is_udp_
               << " is_listening:" << is_listening_
               << " needs_SO_timestamp:" << needs_so_timestamp_ << "]";
            return ss.str();
        }
    };

    constexpr int MaxTCPServerBacklog = 1024;

    inline auto getIfaceIP(const std::string& iface) -> std::string {
        char buf[NI_MAXHOST] = {'\0'};
        ifaddrs* ifaddr = nullptr;
        if (getifaddrs(&ifaddr) != -1) {
            for (ifaddrs* ifa = ifaddr; ifa; ifa = ifa->ifa_next) {
                if (ifa->ifa_addr && ifa->ifa_addr->sa_family == AF_INET && iface == ifa->ifa_name) {
                    getnameinfo(ifa->ifa_addr, sizeof(sockaddr_in), buf, sizeof(buf), nullptr, 0, NI_NUMERICHOST);
                    break;
                }
            }
            freeifaddrs(ifaddr);
        }
        return buf;
    }

    inline auto setNonBlocking(int fd) -> bool {
        const auto flags = fcntl(fd, F_GETFL, 0);
        if (flags & O_NONBLOCK) return true;
        return (fcntl(fd, F_SETFL, flags | O_NONBLOCK) != -1);
    }

    inline auto disableNagle(int fd) -> bool {
        int one = 1;
        return (setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one)) != -1);
    }

    inline auto setSOTimestamp(int fd) -> bool {
        int one = 1;
        return (setsockopt(fd, SOL_SOCKET, SO_TIMESTAMP, &one, sizeof(one)) != -1);
    }

    inline auto join(int fd, const std::string& ip) -> bool {
        const ip_mreq mreq{{inet_addr(ip.c_str())}, {htonl(INADDR_ANY)}};
        return (setsockopt(fd, IPPROTO_IP, IP_ADD_MEMBERSHIP, &mreq, sizeof(mreq)) != -1);
    }

    [[nodiscard]] inline auto createSocket(quill::Logger* logger, const SocketCfg& cfg) -> int {
        const auto ip = cfg.ip_.empty() ? getIfaceIP(cfg.iface_) : cfg.ip_;
        LOG_DEBUG(logger, "createSocket cfg:{}", cfg.toString());

        const int input_flags = (cfg.is_listening_ ? AI_PASSIVE : 0) | AI_NUMERICHOST | AI_NUMERICSERV;
        const addrinfo hints{input_flags, AF_INET,
                             cfg.is_udp_ ? SOCK_DGRAM  : SOCK_STREAM,
                             cfg.is_udp_ ? IPPROTO_UDP : IPPROTO_TCP,
                             0, 0, nullptr, nullptr};

        addrinfo* result = nullptr;
        const auto rc = getaddrinfo(ip.c_str(), std::to_string(cfg.port_).c_str(), &hints, &result);
        ASSERT(!rc, "getaddrinfo() failed. error:" + std::string(gai_strerror(rc)) + " errno:" + strerror(errno));

        int socket_fd = -1;
        int one = 1;
        for (addrinfo* rp = result; rp; rp = rp->ai_next) {
            ASSERT((socket_fd = socket(rp->ai_family, rp->ai_socktype, rp->ai_protocol)) != -1,
                   "socket() failed. errno:" + std::string(strerror(errno)));
            ASSERT(setNonBlocking(socket_fd),
                   "setNonBlocking() failed. errno:" + std::string(strerror(errno)));

            if (!cfg.is_udp_)
                ASSERT(disableNagle(socket_fd), "disableNagle() failed. errno:" + std::string(strerror(errno)));

            if (!cfg.is_listening_) {
                // For non-blocking sockets connect() returns EINPROGRESS — not an error.
                const int crc = connect(socket_fd, rp->ai_addr, rp->ai_addrlen);
                ASSERT(crc >= 0 || errno == EINPROGRESS,
                       "connect() failed. errno:" + std::string(strerror(errno)));
            }

            if (cfg.is_listening_) {
                ASSERT(setsockopt(socket_fd, SOL_SOCKET, SO_REUSEADDR,
                                  reinterpret_cast<const char*>(&one), sizeof(one)) == 0,
                       "SO_REUSEADDR failed. errno:" + std::string(strerror(errno)));
                const sockaddr_in addr{AF_INET, htons(cfg.port_), {htonl(INADDR_ANY)}, {}};
                ASSERT(bind(socket_fd,
                            cfg.is_udp_ ? reinterpret_cast<const struct sockaddr*>(&addr) : rp->ai_addr,
                            sizeof(addr)) == 0,
                       "bind() failed. errno:" + std::string(strerror(errno)));
            }

            if (!cfg.is_udp_ && cfg.is_listening_)
                ASSERT(listen(socket_fd, MaxTCPServerBacklog) == 0,
                       "listen() failed. errno:" + std::string(strerror(errno)));

            if (cfg.needs_so_timestamp_)
                ASSERT(setSOTimestamp(socket_fd),
                       "setSOTimestamp() failed. errno:" + std::string(strerror(errno)));
        }
        freeaddrinfo(result);
        return socket_fd;
    }
}
