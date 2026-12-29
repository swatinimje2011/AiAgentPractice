#pragma once
#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <mutex>
#include <thread>

#include "Communication/ICommInterface.h"

/// For tests: a minimal PLC on this computer (own thread, free port). Something has to answer, or connect() fails.
class FakePlc {
 public:
  FakePlc() {
    server_ = ::socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    socklen_t len = sizeof a;
    ::bind(server_, reinterpret_cast<sockaddr*>(&a), len);
    ::listen(server_, 4);
    ::getsockname(server_, reinterpret_cast<sockaddr*>(&a), &len);
    port_ = ntohs(a.sin_port);
    thread_ = std::thread([this] { run(); });
  }
  ~FakePlc() {
    stop_ = true;
    thread_.join();
    ::close(server_);
  }
  int port() const { return port_; }
  void send(const wm::TelegramBytes& b) { std::lock_guard<std::mutex> l(m_); out_ = b; }
  wm::TelegramBytes received() const { std::lock_guard<std::mutex> l(m_); return in_; }

 private:
  void run() {
    int client = -1;
    std::size_t have = 0;
    wm::TelegramBytes part{};
    while (!stop_) {
      pollfd p{client < 0 ? server_ : client, POLLIN, 0};
      if (::poll(&p, 1, 10) > 0) {
        if (client < 0) {
          client = ::accept(server_, nullptr, nullptr);
          have = 0;
        } else {
          const ssize_t n = ::recv(client, part.data() + have, part.size() - have, 0);
          if (n <= 0) { ::close(client); client = -1; continue; }
          have += static_cast<std::size_t>(n);
          if (have == part.size()) { std::lock_guard<std::mutex> l(m_); in_ = part; have = 0; }
        }
      }
      if (client >= 0) {
        std::lock_guard<std::mutex> l(m_);
        ::send(client, out_.data(), out_.size(), MSG_NOSIGNAL);
      }
    }
    if (client >= 0) ::close(client);
  }

  int server_ = -1, port_ = 0;
  std::atomic<bool> stop_{false};
  mutable std::mutex m_;
  wm::TelegramBytes out_{}, in_{};
  std::thread thread_;
};
