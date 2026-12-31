// Copyright (c) 2026 QuanuX
// SPDX-License-Identifier: AGPL-3.0-only
#include <hivedb/writer_control.hpp>

#include <array>
#include <cerrno>
#include <charconv>
#include <chrono>
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#include <utility>

namespace hivedb::plugins {
namespace {
using Text = std::string_view;
using U = std::uint64_t;
using Path = std::filesystem::path;
using Witness = std::function<bool(U, const MirrorHead &)>;
using Clock = std::chrono::steady_clock;

bool valid_name(Text name) {
  return !name.empty() && name.size() <= 32 &&
         name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-") == Text::npos;
}

bool identifier(Text field, U &value) {
  if (field.empty() || field.front() == '0')
    return false;
  const auto end = field.data() + field.size();
  const auto parsed = std::from_chars(field.data(), end, value);
  return parsed.ec == std::errc{} && parsed.ptr == end;
}

struct Command {
  Text token, name, op;
  U term, stream, epoch, file;

  bool parse(Text line) {
    auto field = [&]() -> Text {
      const auto end = line.find(' ');
      if (end == Text::npos)
        return {};
      const auto word = line.substr(0, end);
      line.remove_prefix(end + 1);
      return word;
    };
    token = field();
    if (token.size() != 32 || token.find_first_not_of("0123456789abcdef") != Text::npos ||
        field() != "writer")
      return false;
    name = field();
    if (!valid_name(name) || !identifier(field(), term) || !identifier(field(), stream) ||
        !identifier(field(), epoch) || !identifier(field(), file))
      return false;
    op = line;
    return op == "status" || op == "start" || op == "drain" || op == "resume" || op == "stop";
  }
};

// Control traffic only. Consume exactly one frame and never read ahead into a
// second command that would then be invisible to the host's readiness loop.
struct Exchange {
  int fd;
  const Clock::time_point deadline = Clock::now() + std::chrono::seconds(2);
  std::array<char, 192> frame{};

  bool ready(short event) const {
    for (;;) {
      const auto ms = std::chrono::ceil<std::chrono::milliseconds>(deadline - Clock::now()).count();
      if (ms <= 0)
        return false;
      pollfd p{fd, event, 0};
      const int n = ::poll(&p, 1, static_cast<int>(ms));
      if (n >= 0 || errno != EINTR)
        return n == 1 && (p.revents & event);
    }
  }

  bool read(Command &cmd) {
    std::size_t used = 0;
    while (used < frame.size() && ready(POLLIN)) {
      const auto n = ::recv(fd, &frame[used], 1, 0);
      if (n < 0 && (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK))
        continue;
      if (n != 1)
        return false;
      if (frame[used] == '\n')
        return cmd.parse({frame.data(), used});
      ++used;
    }
    return false;
  }

  bool send(Text bytes) const {
    while (!bytes.empty() && ready(POLLOUT)) {
      const auto n = ::send(fd, bytes.data(), bytes.size(), MSG_NOSIGNAL);
      if (n < 0 && (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK))
        continue;
      if (n <= 0)
        return false;
      bytes.remove_prefix(static_cast<std::size_t>(n));
    }
    return bytes.empty();
  }
};
} // namespace

struct WriterControl::Impl {
  int fd;
  const std::string name;
  const U term;
  const Path primary;
  MirrorHead acknowledged;
  const std::optional<MirrorFiles> mirror;
  const Witness authorized;
  std::unique_ptr<WriterRuntime> runtime;
  Text state = "stopped";

  Impl(int socket, std::string id, U term, Path path, const MirrorHead &head,
       std::optional<MirrorFiles> files, Witness witness)
      : fd(socket), name(std::move(id)), term(term), primary(std::move(path)), acknowledged(head),
        mirror(std::move(files)), authorized(std::move(witness)) {
    sockaddr_storage peer{};
    int type{};
    socklen_t len = sizeof(peer), size = sizeof(type);
    if (!valid_name(name) || !term || !head.file_id || !head.stream || !head.epoch ||
        head.generation > head.last_seq ||
        (!head.generation && (head.last_seq || head.root != Digest{})) || primary.empty() ||
        !authorized || ::getpeername(fd, reinterpret_cast<sockaddr *>(&peer), &len) ||
        ::getsockopt(fd, SOL_SOCKET, SO_TYPE, &type, &size) || type != SOCK_STREAM ||
        ::fcntl(fd, F_SETFD, FD_CLOEXEC) < 0 || ::fcntl(fd, F_SETFL, O_NONBLOCK) < 0)
      throw Error(Errc::invalid_input, "invalid writer control assignment");
  }

  ~Impl() {
    if (fd >= 0)
      ::close(fd);
  }

  void quiesce() {
    state = "failed";
    runtime.reset();
  }

  void terminate() {
    quiesce();
    if (fd >= 0)
      ::close(std::exchange(fd, -1));
  }

  // A complete command may be queued on a socket already closed by its
  // sender. Never activate from such a frame even when send() still succeeds.
  bool connected() const {
    char ch;
    for (;;) {
      auto n = ::recv(fd, &ch, 1, MSG_PEEK);
      if (n < 0 && errno == EINTR)
        continue;
      return n > 0 || (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK));
    }
  }

  // A runtime head alone cannot prove that the caller persisted the receipt
  // or resolved an interrupted dispatch. Never advance past the external witness.
  bool refresh() try {
    if (state == "failed")
      return false;
    const auto head = runtime ? runtime->head() : acknowledged;
    if (!authorized(term, head))
      return false;
    acknowledged = head;
    return true;
  } catch (...) {
    return false;
  }

  std::string status() const {
    const auto &h = acknowledged;
    return R"({"verified":true,"writer":")" + name + R"(","term":")" + std::to_string(term) +
           R"(","state":")" + std::string(state) + R"(","file_id":")" + std::to_string(h.file_id) +
           R"(","stream":")" + std::to_string(h.stream) + R"(","epoch":")" +
           std::to_string(h.epoch) + R"(","generation":")" + std::to_string(h.generation) +
           R"(","last_seq":")" + std::to_string(h.last_seq) + R"(","root_blake3":")" + hex(h.root) +
           R"("})";
  }

  bool dispatch() {
    Exchange channel{fd};
    Command cmd{};
    if (state == "failed" || !channel.read(cmd) || !connected())
      return false;
    const auto prefix = std::string(cmd.token) + " ";
    auto denied = [&] {
      quiesce();
      channel.send(prefix + R"({"verified":false,"error":"denied"})" + '\n');
      return false;
    };
    if (!refresh() || cmd.name != name || cmd.term != term || cmd.stream != acknowledged.stream ||
        cmd.epoch != acknowledged.epoch || cmd.file != acknowledged.file_id)
      return denied();

    if (cmd.op == "start" && state == "stopped") {
      runtime = std::make_unique<WriterRuntime>(primary, acknowledged, mirror);
      state = "running";
    } else if (cmd.op == "drain" && state == "running") {
      state = "drained";
    } else if (cmd.op == "resume" && state == "drained") {
      state = "running";
    } else if (cmd.op == "stop" && state == "drained") {
      runtime.reset();
      state = "stopped";
    } else if (cmd.op != "status") {
      return channel.send(prefix + R"({"verified":false,"error":"invalid_state"})" + '\n');
    }
    if (cmd.op != "status" && !refresh())
      return denied();
    return channel.send(prefix + status() + '\n');
  }
};

WriterControl::WriterControl(int fd, std::string name, U term, Path primary,
                             MirrorHead acknowledged, std::optional<MirrorFiles> mirror,
                             Witness authorized) try
    : impl_(std::make_unique<Impl>(fd, std::move(name), term, std::move(primary), acknowledged,
                                   std::move(mirror), std::move(authorized))) {
} catch (...) {
  if (fd >= 0)
    ::close(fd);
  throw;
}

WriterControl::~WriterControl() = default;

WriterRuntime *WriterControl::active() {
  if (!impl_->refresh())
    impl_->terminate();
  return impl_->state == "running" ? impl_->runtime.get() : nullptr;
}

bool WriterControl::service() {
  try {
    if (impl_->dispatch() && impl_->connected())
      return true;
  } catch (...) {
    // A lost reply or a failed runtime transition must not trigger a retry.
  }
  impl_->terminate();
  return false;
}
} // namespace hivedb::plugins
