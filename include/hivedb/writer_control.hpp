// Copyright (c) 2026 QuanuX
// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include <hivedb/writer_runtime.hpp>

#include <functional>
#include <memory>
#include <optional>

namespace hivedb::plugins {
// One owner thread and process. Supply a dedicated, authenticated stream
// socket and existing D02 files. Ownership of the descriptor transfers on
// construction, including failure. Keep exclusive assignment and a durable
// intent/acknowledgement witness outside this control channel. The callback
// must not re-enter. Reject pending work even if the last head still matches.
class WriterControl final {
public:
  WriterControl(int owned_connected_fd, std::string name, std::uint64_t term,
                std::filesystem::path primary, MirrorHead acknowledged,
                std::optional<MirrorFiles> mirror,
                std::function<bool(std::uint64_t, const MirrorHead &)> authorized);
  ~WriterControl();
  WriterControl(const WriterControl &) = delete;
  WriterControl &operator=(const WriterControl &) = delete;

  // Service read readiness or hangup between batches, before borrowing again.
  // One frame per call with a two-second socket deadline. Filesystem and
  // witness operations are synchronous. False is terminal.
  [[nodiscard]] bool service();

  // No channel I/O. Borrow only for the next batch. Persist its exact intent
  // before dispatch and its receipt before another access. Never retain the
  // pointer across control calls. On uncertainty stop and reconcile offline.
  [[nodiscard]] WriterRuntime *active();

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};
} // namespace hivedb::plugins
