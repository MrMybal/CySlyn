// SPDX-License-Identifier: MIT
// Copyright (c) 2026 MrMybal CyberAlien
#pragma once

#include <cyslyn/events/OsEvent.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string_view>

namespace cyslyn {

struct EventQueueDesc {
    std::uint32_t eventCapacity = 4096;          ///< Max events between two clear() calls.
    std::uint32_t textArenaBytes = 64u * 1024u;  ///< UTF-8 storage for text input, drops, dialog paths.
};

/// Pre-allocated, frame-scoped list of raw OS events. All memory is reserved by the constructor:
/// push()/pushWithText()/clear() never allocate. Single-threaded (owned by the main/event thread).
///
/// Typical frame:
///   queue.clear();
///   windows.pollEvents(queue);
///   for (const OsEvent& e : queue.events()) { ... queue.text(e.text.text) ... }
///
/// pollEvents()/waitEvents() never overfill it: an OS event without room for itself or for its whole text waits for
/// the next call, in order. Only a text larger than the whole arena is cut, on a UTF-8 code point boundary; its event
/// says so (OsEventFlags::TextTruncated). Direct push*() calls on a full queue drop the event (droppedEvents()) or
/// cut its text (truncatedTexts(), same flag).
class EventQueue {
public:
    explicit EventQueue(const EventQueueDesc& desc = {});
    ~EventQueue();
    EventQueue(EventQueue&&) noexcept;
    EventQueue& operator=(EventQueue&&) noexcept;
    EventQueue(const EventQueue&) = delete;
    EventQueue& operator=(const EventQueue&) = delete;

    /// Appends an event. Returns false (and counts a drop) when the queue is full.
    bool push(const OsEvent& event) noexcept;

    /// Copies `text` into the arena and stores its TextRef into the payload slot selected by `slot`. Text that does
    /// not fit is cut and the event gets OsEventFlags::TextTruncated.
    enum class TextSlot : std::uint8_t { Text, DropText, DropSource, DialogPath };
    bool pushWithText(OsEvent event, std::string_view text, TextSlot slot) noexcept;

    /// Stores UTF-8 bytes in the arena without pushing an event (for multi-text payloads). Cut when the returned
    /// size is smaller than text.size().
    [[nodiscard]] TextRef storeText(std::string_view text) noexcept;

    void clear() noexcept;

    [[nodiscard]] std::span<const OsEvent> events() const noexcept;
    [[nodiscard]] std::string_view text(TextRef ref) const noexcept;
    [[nodiscard]] std::size_t size() const noexcept;
    [[nodiscard]] bool empty() const noexcept { return size() == 0; }
    [[nodiscard]] std::uint32_t capacity() const noexcept;
    [[nodiscard]] std::uint32_t textCapacity() const noexcept;
    [[nodiscard]] std::uint32_t textUsed() const noexcept;

    /// Counters since construction (not reset by clear()).
    [[nodiscard]] std::uint64_t droppedEvents() const noexcept;
    [[nodiscard]] std::uint64_t truncatedTexts() const noexcept;
    void resetCounters() noexcept;

private:
    struct Storage;
    std::unique_ptr<Storage> storage_;
};

/// Truncates `text` to at most `maxBytes` without splitting a UTF-8 sequence.
[[nodiscard]] std::string_view truncateUtf8(std::string_view text, std::size_t maxBytes) noexcept;

} // namespace cyslyn
