// SPDX-License-Identifier: MIT
// Copyright (c) 2026 MrMybal CyberAlien
#pragma once

#include <cstdint>
#include <new>
#include <type_traits>
#include <utility>

namespace cyslyn {

/// Error category returned by every fallible CySlyn call. Values are stable (ABI contract).
enum class StatusCode : std::uint8_t {
    Ok = 0,
    InvalidArgument = 1,
    NotSupported = 2,       ///< Feature not available on this backend/platform (never fatal).
    NotFound = 3,           ///< Unknown WindowId, MonitorId, CursorId...
    BackendUnavailable = 4, ///< Backend not compiled in, or the OS video subsystem failed to start.
    OutOfMemory = 5,
    PlatformError = 6,      ///< OS/backend call failed; see Status::message().
    InvalidState = 7,       ///< Wrong thread, already initialised, window destroyed...
    Cancelled = 8,
    QueueFull = 9,
};

/// Lightweight status: a code plus a pointer to a static (or backend-owned, thread-local) message.
/// The message pointer stays valid until the next failing CySlyn call on the same thread.
class Status {
public:
    constexpr Status() noexcept = default;
    constexpr Status(StatusCode code, const char* message = nullptr) noexcept : code_(code), message_(message) {}

    [[nodiscard]] static constexpr Status ok() noexcept { return {}; }

    [[nodiscard]] constexpr StatusCode code() const noexcept { return code_; }
    [[nodiscard]] constexpr bool isOk() const noexcept { return code_ == StatusCode::Ok; }
    [[nodiscard]] constexpr explicit operator bool() const noexcept { return isOk(); }
    [[nodiscard]] const char* message() const noexcept { return message_ ? message_ : statusCodeName(code_); }

    [[nodiscard]] static constexpr const char* statusCodeName(StatusCode code) noexcept {
        switch (code) {
        case StatusCode::Ok: return "Ok";
        case StatusCode::InvalidArgument: return "InvalidArgument";
        case StatusCode::NotSupported: return "NotSupported";
        case StatusCode::NotFound: return "NotFound";
        case StatusCode::BackendUnavailable: return "BackendUnavailable";
        case StatusCode::OutOfMemory: return "OutOfMemory";
        case StatusCode::PlatformError: return "PlatformError";
        case StatusCode::InvalidState: return "InvalidState";
        case StatusCode::Cancelled: return "Cancelled";
        case StatusCode::QueueFull: return "QueueFull";
        }
        return "Unknown";
    }

private:
    StatusCode code_ = StatusCode::Ok;
    const char* message_ = nullptr;
};

/// Value-or-status (C++20 stand-in for std::expected). Accessing value() on an error is a contract violation.
template <class T>
class Result {
public:
    Result(T value) noexcept(std::is_nothrow_move_constructible_v<T>) : status_(), hasValue_(true) {
        ::new (static_cast<void*>(&value_)) T(std::move(value));
    }
    Result(Status status) noexcept
        : status_(status.isOk() ? Status(StatusCode::InvalidState, "Result built from Ok status without value") : status) {}
    Result(const Result& other) : status_(other.status_), hasValue_(other.hasValue_) {
        if (hasValue_) ::new (static_cast<void*>(&value_)) T(other.value_);
    }
    Result(Result&& other) noexcept(std::is_nothrow_move_constructible_v<T>) : status_(other.status_), hasValue_(other.hasValue_) {
        if (hasValue_) ::new (static_cast<void*>(&value_)) T(std::move(other.value_));
    }
    Result& operator=(Result other) noexcept(std::is_nothrow_move_constructible_v<T>) {
        reset();
        status_ = other.status_;
        if (other.hasValue_) {
            ::new (static_cast<void*>(&value_)) T(std::move(other.value_));
            hasValue_ = true;
        }
        return *this;
    }
    ~Result() { reset(); }

    [[nodiscard]] bool isOk() const noexcept { return hasValue_; }
    [[nodiscard]] explicit operator bool() const noexcept { return hasValue_; }
    [[nodiscard]] Status status() const noexcept { return status_; }

    [[nodiscard]] T& value() & noexcept { return value_; }
    [[nodiscard]] const T& value() const& noexcept { return value_; }
    [[nodiscard]] T&& value() && noexcept { return std::move(value_); }
    [[nodiscard]] T* operator->() noexcept { return &value_; }
    [[nodiscard]] const T* operator->() const noexcept { return &value_; }
    [[nodiscard]] T& operator*() noexcept { return value_; }
    [[nodiscard]] const T& operator*() const noexcept { return value_; }

    template <class U>
    [[nodiscard]] T valueOr(U&& fallback) const& {
        return hasValue_ ? value_ : static_cast<T>(std::forward<U>(fallback));
    }

private:
    void reset() noexcept {
        if (hasValue_) {
            value_.~T();
            hasValue_ = false;
        }
    }

    Status status_;
    bool hasValue_ = false;
    union {
        T value_;
    };
};

} // namespace cyslyn
