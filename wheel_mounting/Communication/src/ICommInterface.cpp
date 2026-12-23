#include "Communication/ICommInterface.h"

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <chrono>
#include <cstring>

namespace wm {

ICommInterface::~ICommInterface() { stopThread(); }

bool ICommInterface::setHost(const std::string& ipv4) {
  in_addr a{};
  if (inet_pton(AF_INET, ipv4.c_str(), &a) != 1) return false;
  host_ = ipv4;
  return true;
}

void ICommInterface::clearImages() {   // no stale commands or results after a reconnect
  input_ = output_ = handled_ = TelegramBytes{};
  pending_.clear();
}

void ICommInterface::setInput(const TelegramBytes& b) {
  if (!connected_) return;
  std::lock_guard<std::mutex> l(imageMutex_);
  if (b == input_) return;
  input_ = b;
  if (pending_.size() < 64) pending_.push_back(b);
  else pending_.back() = b;
}

void ICommInterface::setOutput(const TelegramBytes& b) {
  if (!connected_) return;
  std::lock_guard<std::mutex> l(imageMutex_);
  output_ = b;
}

TelegramBytes ICommInterface::nextInput() {
  std::lock_guard<std::mutex> l(imageMutex_);
  if (!pending_.empty()) {
    handled_ = pending_.front();
    pending_.pop_front();
  }
  return handled_;
}

bool ICommInterface::connect() {
  if (connected_) return true;
  stopThread();   // of a connection that was lost
  std::string why;
  const bool ok = openSocket(why);
  {
    std::lock_guard<std::mutex> l(imageMutex_);
    clearImages();
    linkError_ = why;
  }
  if (!ok) return false;
  connected_ = true;
  thread_ = std::thread([this] { exchange(); });
  return true;
}

void ICommInterface::disconnect() {
  stopThread();
  connected_ = false;
  std::lock_guard<std::mutex> l(imageMutex_);
  clearImages();
  linkError_.clear();
}

void ICommInterface::stopThread() {
  stop_ = true;
  if (thread_.joinable()) thread_.join();
  stop_ = false;
  if (socket_ >= 0) ::close(socket_);
  socket_ = -1;
}

bool ICommInterface::openSocket(std::string& why) {
  const std::string where = host_ + ":" + std::to_string(port_);
  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(static_cast<std::uint16_t>(port_));
  inet_pton(AF_INET, host_.c_str(), &addr.sin_addr);

  socket_ = ::socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
  int err = socket_ < 0 ? errno : 0;
  if (!err && ::connect(socket_, reinterpret_cast<sockaddr*>(&addr), sizeof addr) != 0) {
    err = errno;
    if (err == EINPROGRESS) {
      pollfd p{socket_, POLLOUT, 0};
      socklen_t len = sizeof err;
      if (::poll(&p, 1, kConnectTimeoutMs) <= 0) err = ETIMEDOUT;
      else if (::getsockopt(socket_, SOL_SOCKET, SO_ERROR, &err, &len) != 0) err = errno;
    }
  }
  if (!err) {   // nobody listens, but Linux can connect a local socket to itself: that is not a PLC
    sockaddr_in self{};
    socklen_t len = sizeof self;
    if (::getsockname(socket_, reinterpret_cast<sockaddr*>(&self), &len) == 0 && self.sin_port == addr.sin_port &&
        self.sin_addr.s_addr == addr.sin_addr.s_addr)
      err = ECONNREFUSED;
  }
  if (err) {
    why = "No PLC / robot answers at " + where + " (" + std::strerror(err) + ")";
    if (socket_ >= 0) ::close(socket_);
    socket_ = -1;
    return false;
  }
  const int on = 1;
  ::setsockopt(socket_, IPPROTO_TCP, TCP_NODELAY, &on, sizeof on);   // telegrams are small: send them at once
  return true;
}

void ICommInterface::exchange() {
  using Clock = std::chrono::steady_clock;
  const auto since = [](Clock::time_point t) {
    return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - t).count();
  };
  std::string lost;
  TelegramBytes in{}, sent{};
  std::size_t have = 0;                      // bytes of `in` received so far
  bool first = true;
  auto lastSent = Clock::now(), lastReceived = Clock::now();

  while (!stop_ && lost.empty()) {
    pollfd p{socket_, POLLIN, 0};
    if (::poll(&p, 1, 10) > 0) {
      for (;;) {                             // TCP is a stream: cut it into telegrams
        const ssize_t n = ::recv(socket_, in.data() + have, in.size() - have, 0);
        if (n > 0) {
          have += static_cast<std::size_t>(n);
          if (have == in.size()) {
            have = 0;
            lastReceived = Clock::now();
            setInput(in);
          }
          continue;
        }
        if (n == 0) lost = "Connection closed by the PLC / robot";
        else if (errno == EINTR) continue;
        else if (errno != EAGAIN && errno != EWOULDBLOCK) lost = std::string("Connection lost (") + std::strerror(errno) + ")";
        break;
      }
    }
    if (lost.empty() && since(lastReceived) > kSilenceMs) lost = "Connection lost (no data from the PLC / robot)";

    const TelegramBytes out = output();
    if (lost.empty() && (first || out != sent || since(lastSent) >= kSendMs)) {
      std::size_t done = 0;
      while (done < out.size() && lost.empty() && !stop_) {
        const ssize_t n = ::send(socket_, out.data() + done, out.size() - done, MSG_NOSIGNAL);
        if (n > 0) { done += static_cast<std::size_t>(n); continue; }
        if (n < 0 && errno == EINTR) continue;
        pollfd w{socket_, POLLOUT, 0};
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK) && since(lastReceived) <= kSilenceMs) { ::poll(&w, 1, 10); continue; }
        lost = "Connection lost while sending";
      }
      sent = out;
      first = false;
      lastSent = Clock::now();
    }
  }
  if (!lost.empty()) {
    std::lock_guard<std::mutex> l(imageMutex_);
    linkError_ = lost;
    clearImages();
    connected_ = false;
  }
}

}  // namespace wm
