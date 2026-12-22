// SPDX-License-Identifier: MIT
// Copyright (c) 2026 MrMybal CyberAlien
#include <cyslyn/events/EventQueue.h>
#include "Trace.h"

#include <algorithm>
#include <cstring>
#include <vector>

namespace cyslyn {

struct EventQueue::Storage {
    std::vector<OsEvent> events;
    std::vector<char> arena;
    std::uint32_t eventCount = 0;
    std::uint32_t arenaUsed = 0;
    std::uint64_t dropped = 0;
    std::uint64_t truncated = 0;
};

std::string_view truncateUtf8(std::string_view text, std::size_t maxBytes) noexcept {
    if (text.size() <= maxBytes) return text;
    std::size_t end = maxBytes;
    // Step back over continuation bytes (10xxxxxx) so we never cut a code point in half.
    while (end > 0 && (static_cast<unsigned char>(text[end]) & 0xC0u) == 0x80u) --end;
    return text.substr(0, end);
}

EventQueue::EventQueue(const EventQueueDesc& desc) : storage_(std::make_unique<Storage>()) {
    CYSLYN_TRACE_SCOPE("CySlyn.EventQueue.create");
    storage_->events.resize(std::max<std::uint32_t>(desc.eventCapacity, 1u));
    storage_->arena.resize(desc.textArenaBytes);
}

EventQueue::~EventQueue() = default;
EventQueue::EventQueue(EventQueue&&) noexcept = default;
EventQueue& EventQueue::operator=(EventQueue&&) noexcept = default;

bool EventQueue::push(const OsEvent& event) noexcept {
    Storage& s = *storage_;
    if (s.eventCount >= s.events.size()) {
        ++s.dropped;
        CYSLYN_TRACE_EVENT("CySlyn.EventQueue.full");
        return false;
    }
    s.events[s.eventCount++] = event;
    return true;
}

TextRef EventQueue::storeText(std::string_view text) noexcept {
    Storage& s = *storage_;
    const std::size_t room = s.arena.size() - s.arenaUsed;
    const std::string_view stored = truncateUtf8(text, room);
    if (stored.size() != text.size()) {
        ++s.truncated;
        CYSLYN_TRACE_EVENT("CySlyn.EventQueue.textTruncated");
    }
    TextRef ref{s.arenaUsed, static_cast<std::uint32_t>(stored.size())};
    if (!stored.empty()) std::memcpy(s.arena.data() + s.arenaUsed, stored.data(), stored.size());
    s.arenaUsed += ref.size;
    return ref;
}

bool EventQueue::pushWithText(OsEvent event, std::string_view text, TextSlot slot) noexcept {
    Storage& s = *storage_;
    if (s.eventCount >= s.events.size()) {
        ++s.dropped;
        CYSLYN_TRACE_EVENT("CySlyn.EventQueue.full");
        return false;
    }
    const TextRef ref = storeText(text);
    if (ref.size != text.size()) event.flags = event.flags | OsEventFlags::TextTruncated;
    switch (slot) {
    case TextSlot::Text: event.text.text = ref; break;
    case TextSlot::DropText: event.drop.text = ref; break;
    case TextSlot::DropSource: event.drop.source = ref; break;
    case TextSlot::DialogPath: event.dialog.path = ref; break;
    }
    s.events[s.eventCount++] = event;
    return true;
}

void EventQueue::clear() noexcept {
    CYSLYN_TRACE_SCOPE("CySlyn.EventQueue.clear");
    CYSLYN_TRACE_VALUE(QueueEvents, storage_->eventCount);
    CYSLYN_TRACE_VALUE(QueueTextBytes, storage_->arenaUsed);
    CYSLYN_TRACE_VALUE(QueueDropped, storage_->dropped);
    CYSLYN_TRACE_VALUE(QueueTruncated, storage_->truncated);
    storage_->eventCount = 0;
    storage_->arenaUsed = 0;
}

std::span<const OsEvent> EventQueue::events() const noexcept { return {storage_->events.data(), storage_->eventCount}; }

std::string_view EventQueue::text(TextRef ref) const noexcept {
    const Storage& s = *storage_;
    if (ref.size == 0 || static_cast<std::uint64_t>(ref.offset) + ref.size > s.arenaUsed) return {};
    return {s.arena.data() + ref.offset, ref.size};
}

std::size_t EventQueue::size() const noexcept { return storage_->eventCount; }
std::uint32_t EventQueue::capacity() const noexcept { return static_cast<std::uint32_t>(storage_->events.size()); }
std::uint32_t EventQueue::textCapacity() const noexcept { return static_cast<std::uint32_t>(storage_->arena.size()); }
std::uint32_t EventQueue::textUsed() const noexcept { return storage_->arenaUsed; }
std::uint64_t EventQueue::droppedEvents() const noexcept { return storage_->dropped; }
std::uint64_t EventQueue::truncatedTexts() const noexcept { return storage_->truncated; }
void EventQueue::resetCounters() noexcept {
    storage_->dropped = 0;
    storage_->truncated = 0;
}

} // namespace cyslyn
