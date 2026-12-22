// SPDX-License-Identifier: MIT
// Copyright (c) 2026 MrMybal CyberAlien
//
// SDL3 -> OsEvent translation. CySlyn never calls SDL_PollEvent (which would swallow CyPylor's gamepad events):
// it pumps once, takes every queued event in order with SDL_PeepEvents, translates the window/keyboard/mouse/
// touch/drop/display/app events it owns, and puts every other event back (SDL_ADDEVENT, no filter/watch re-run).
#include "Sdl3Backend.h"
#include "../../core/Trace.h"

#include <algorithm>

namespace cyslyn::detail::sdl3 {
namespace {

bool inRange(Uint32 type, Uint32 first, Uint32 last) noexcept { return type >= first && type <= last; }

std::uint32_t clampU32(Sint32 v) noexcept { return v < 0 ? 0u : static_cast<std::uint32_t>(v); }

std::string_view view(const char* text) noexcept { return text ? std::string_view(text) : std::string_view(); }

/// Arena bytes translate() needs for this event.
std::size_t textBytes(const SDL_Event& ev) noexcept {
    switch (ev.type) {
    case SDL_EVENT_TEXT_INPUT: return view(ev.text.text).size();
    case SDL_EVENT_TEXT_EDITING: return view(ev.edit.text).size();
    case SDL_EVENT_DROP_BEGIN:
    case SDL_EVENT_DROP_COMPLETE:
    case SDL_EVENT_DROP_POSITION:
    case SDL_EVENT_DROP_FILE:
    case SDL_EVENT_DROP_TEXT: return view(ev.drop.source).size() + view(ev.drop.data).size();
    default: return 0;
    }
}

OsEvent base(OsEventType type, Uint64 timestamp, SDL_WindowID window = 0) noexcept {
    OsEvent e;
    e.type = type;
    e.timestampNs = timestamp;
    e.window = WindowId{window};
    return e;
}

/// Lifecycle + live-resize expose events forwarded synchronously to the ImmediateEventCallback.
bool translateImmediate(const SDL_Event& ev, OsEvent& out) noexcept {
    OsEventType type = OsEventType::None;
    switch (ev.type) {
    case SDL_EVENT_TERMINATING: type = OsEventType::AppTerminating; break;
    case SDL_EVENT_LOW_MEMORY: type = OsEventType::AppLowMemory; break;
    case SDL_EVENT_WILL_ENTER_BACKGROUND: type = OsEventType::AppWillEnterBackground; break;
    case SDL_EVENT_DID_ENTER_BACKGROUND: type = OsEventType::AppDidEnterBackground; break;
    case SDL_EVENT_WILL_ENTER_FOREGROUND: type = OsEventType::AppWillEnterForeground; break;
    case SDL_EVENT_DID_ENTER_FOREGROUND: type = OsEventType::AppDidEnterForeground; break;
    case SDL_EVENT_WINDOW_EXPOSED:
        if (ev.window.data1 != 1) return false; // only live-resize exposes need an immediate redraw
        out = base(OsEventType::WindowExposed, ev.window.timestamp, ev.window.windowID);
        out.windowData.x = 1;
        return true;
    default: return false;
    }
    out = base(type, ev.common.timestamp);
    return true;
}

} // namespace

bool SDLCALL Sdl3Backend::eventWatch(void* user, SDL_Event* event) {
    auto* self = static_cast<Sdl3Backend*>(user);
    OsEvent out;
    if (!event || !translateImmediate(*event, out)) return true;
    if (self->desc_.immediateCallback) {
        CYSLYN_TRACE_SCOPE("CySlyn.SDL3.immediateCallback");
        self->desc_.immediateCallback(out, self->desc_.immediateUser);
    } else if (out.type == OsEventType::WindowExposed && self->warnFrozen_.exchange(false)) {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                    "CySlyn: the window freezes while it is moved or resized, because the OS keeps pollEvents() from "
                    "returning. Set WindowSystemDesc::immediateCallback and draw a frame on WindowExposed "
                    "(examples/LiveResize.cpp). CYSLYN_DEV_WARNINGS=0 hides this message.");
    }
    return true; // never filter: the event is still queued for pollEvents()
}

bool Sdl3Backend::owns(Uint32 type) const noexcept {
    if (type == wakeEventType_ && wakeEventType_ != 0) return true;
    return inRange(type, SDL_EVENT_QUIT, SDL_EVENT_SYSTEM_THEME_CHANGED) ||
           inRange(type, SDL_EVENT_DISPLAY_FIRST, SDL_EVENT_DISPLAY_LAST) ||
           inRange(type, SDL_EVENT_WINDOW_FIRST, SDL_EVENT_WINDOW_LAST) ||
           inRange(type, SDL_EVENT_KEY_DOWN, SDL_EVENT_KEY_DOWN + 0xFF) ||       // keyboard, text, IME, screen keyboard
           inRange(type, SDL_EVENT_MOUSE_MOTION, SDL_EVENT_MOUSE_MOTION + 0xFF) || // mouse
           inRange(type, SDL_EVENT_FINGER_DOWN, SDL_EVENT_FINGER_DOWN + 0xFF) ||   // touch + pinch
           inRange(type, SDL_EVENT_CLIPBOARD_UPDATE, SDL_EVENT_CLIPBOARD_UPDATE + 0xFF) ||
           inRange(type, SDL_EVENT_DROP_FILE, SDL_EVENT_DROP_FILE + 0xFF) ||
           inRange(type, SDL_EVENT_PEN_PROXIMITY_IN, SDL_EVENT_PEN_PROXIMITY_IN + 0xFF) || // discarded: SDL synthesizes mouse/touch
           type == SDL_EVENT_POLL_SENTINEL;
}

void Sdl3Backend::translate(const SDL_Event& ev, EventQueue& queue) {
    const Uint32 t = ev.type;
    auto pushWindow = [&](OsEventType type) {
        OsEvent e = base(type, ev.window.timestamp, ev.window.windowID);
        e.windowData.x = ev.window.data1;
        e.windowData.y = ev.window.data2;
        queue.push(e);
    };
    auto pushApp = [&](OsEventType type) { queue.push(base(type, ev.common.timestamp)); };
    auto pushMonitor = [&](OsEventType type) {
        OsEvent e = base(type, ev.display.timestamp);
        e.monitor.monitor = MonitorId{ev.display.displayID};
        queue.push(e);
    };

    if (t == wakeEventType_) {
        wakeSeen_ = true;
        return;
    }
    switch (t) {
    // Application ---------------------------------------------------------------------------------
    case SDL_EVENT_QUIT: pushApp(OsEventType::QuitRequested); return;
    case SDL_EVENT_TERMINATING: pushApp(OsEventType::AppTerminating); return;
    case SDL_EVENT_LOW_MEMORY: pushApp(OsEventType::AppLowMemory); return;
    case SDL_EVENT_WILL_ENTER_BACKGROUND: pushApp(OsEventType::AppWillEnterBackground); return;
    case SDL_EVENT_DID_ENTER_BACKGROUND: pushApp(OsEventType::AppDidEnterBackground); return;
    case SDL_EVENT_WILL_ENTER_FOREGROUND: pushApp(OsEventType::AppWillEnterForeground); return;
    case SDL_EVENT_DID_ENTER_FOREGROUND: pushApp(OsEventType::AppDidEnterForeground); return;
    case SDL_EVENT_LOCALE_CHANGED: pushApp(OsEventType::LocaleChanged); return;
    case SDL_EVENT_SYSTEM_THEME_CHANGED: {
        OsEvent e = base(OsEventType::SystemThemeChanged, ev.common.timestamp);
        e.theme.theme = systemTheme();
        queue.push(e);
        return;
    }
    // Displays ------------------------------------------------------------------------------------
    case SDL_EVENT_DISPLAY_ORIENTATION: pushMonitor(OsEventType::MonitorOrientationChanged); return;
    case SDL_EVENT_DISPLAY_ADDED: pushMonitor(OsEventType::MonitorAdded); return;
    case SDL_EVENT_DISPLAY_REMOVED:
        monitorHdr_.erase(ev.display.displayID);
        pushMonitor(OsEventType::MonitorRemoved);
        return;
    case SDL_EVENT_DISPLAY_MOVED:
    case SDL_EVENT_DISPLAY_USABLE_BOUNDS_CHANGED: pushMonitor(OsEventType::MonitorMoved); return;
    case SDL_EVENT_DISPLAY_DESKTOP_MODE_CHANGED:
    case SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED: pushMonitor(OsEventType::MonitorModeChanged); return;
    case SDL_EVENT_DISPLAY_CONTENT_SCALE_CHANGED: pushMonitor(OsEventType::MonitorContentScaleChanged); return;
    // Windows -------------------------------------------------------------------------------------
    case SDL_EVENT_WINDOW_SHOWN: pushWindow(OsEventType::WindowShown); return;
    case SDL_EVENT_WINDOW_HIDDEN: pushWindow(OsEventType::WindowHidden); return;
    case SDL_EVENT_WINDOW_EXPOSED: pushWindow(OsEventType::WindowExposed); return;
    case SDL_EVENT_WINDOW_MOVED: pushWindow(OsEventType::WindowMoved); return;
    case SDL_EVENT_WINDOW_RESIZED:
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED: {
        OsEvent e = base(t == SDL_EVENT_WINDOW_RESIZED ? OsEventType::WindowResized : OsEventType::WindowPixelSizeChanged,
                         ev.window.timestamp, ev.window.windowID);
        e.windowData.width = clampU32(ev.window.data1);
        e.windowData.height = clampU32(ev.window.data2);
        queue.push(e);
        return;
    }
    case SDL_EVENT_WINDOW_MINIMIZED: pushWindow(OsEventType::WindowMinimized); return;
    case SDL_EVENT_WINDOW_MAXIMIZED: pushWindow(OsEventType::WindowMaximized); return;
    case SDL_EVENT_WINDOW_RESTORED: pushWindow(OsEventType::WindowRestored); return;
    case SDL_EVENT_WINDOW_MOUSE_ENTER: pushWindow(OsEventType::WindowMouseEnter); return;
    case SDL_EVENT_WINDOW_MOUSE_LEAVE: pushWindow(OsEventType::WindowMouseLeave); return;
    case SDL_EVENT_WINDOW_FOCUS_GAINED:
    case SDL_EVENT_WINDOW_FOCUS_LOST:
        onFocusChanged();
        pushWindow(t == SDL_EVENT_WINDOW_FOCUS_GAINED ? OsEventType::WindowFocusGained : OsEventType::WindowFocusLost);
        return;
    case SDL_EVENT_WINDOW_CLOSE_REQUESTED: pushWindow(OsEventType::WindowCloseRequested); return;
    case SDL_EVENT_WINDOW_DISPLAY_CHANGED: {
        OsEvent e = base(OsEventType::WindowMonitorChanged, ev.window.timestamp, ev.window.windowID);
        e.windowData.monitor = MonitorId{clampU32(ev.window.data1)};
        queue.push(e);
        return;
    }
    case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED: {
        OsEvent e = base(OsEventType::WindowDisplayScaleChanged, ev.window.timestamp, ev.window.windowID);
        SDL_Window* win = SDL_GetWindowFromID(ev.window.windowID);
        e.windowData.scale = win ? SDL_GetWindowDisplayScale(win) : 1.0f;
        queue.push(e);
        return;
    }
    case SDL_EVENT_WINDOW_SAFE_AREA_CHANGED: {
        OsEvent e = base(OsEventType::WindowSafeAreaChanged, ev.window.timestamp, ev.window.windowID);
        SDL_Rect r{};
        if (SDL_Window* win = SDL_GetWindowFromID(ev.window.windowID); win && SDL_GetWindowSafeArea(win, &r)) {
            e.windowData.x = r.x;
            e.windowData.y = r.y;
            e.windowData.width = clampU32(r.w);
            e.windowData.height = clampU32(r.h);
        }
        queue.push(e);
        return;
    }
    case SDL_EVENT_WINDOW_OCCLUDED: pushWindow(OsEventType::WindowOccluded); return;
    case SDL_EVENT_WINDOW_ENTER_FULLSCREEN: pushWindow(OsEventType::WindowEnterFullscreen); return;
    case SDL_EVENT_WINDOW_LEAVE_FULLSCREEN: pushWindow(OsEventType::WindowLeaveFullscreen); return;
    case SDL_EVENT_WINDOW_DESTROYED: pushWindow(OsEventType::WindowDestroyed); return;
    case SDL_EVENT_WINDOW_HDR_STATE_CHANGED: {
        OsEvent e = base(OsEventType::WindowHdrStateChanged, ev.window.timestamp, ev.window.windowID);
        SDL_Window* win = SDL_GetWindowFromID(ev.window.windowID);
        e.hdr = win ? windowHdr(win) : HdrPayload{false, 1.0f, 1.0f, MonitorId{}};
        queue.push(e);
        return;
    }
    // Keyboard / text -----------------------------------------------------------------------------
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP: {
        OsEvent e = base(ev.key.down ? OsEventType::KeyDown : OsEventType::KeyUp, ev.key.timestamp, ev.key.windowID);
        e.key.scancode = static_cast<Scancode>(ev.key.scancode);
        e.key.mods = static_cast<KeyMod>(ev.key.mod);
        e.key.keycode = ev.key.key;
        e.key.keyboardId = ev.key.which;
        e.key.down = ev.key.down;
        e.key.repeat = ev.key.repeat;
        queue.push(e);
        return;
    }
    case SDL_EVENT_TEXT_INPUT: {
        OsEvent e = base(OsEventType::TextInput, ev.text.timestamp, ev.text.windowID);
        e.text.start = -1;
        e.text.length = -1;
        queue.pushWithText(e, view(ev.text.text), EventQueue::TextSlot::Text);
        return;
    }
    case SDL_EVENT_TEXT_EDITING: {
        OsEvent e = base(OsEventType::TextEditing, ev.edit.timestamp, ev.edit.windowID);
        e.text.start = ev.edit.start;
        e.text.length = ev.edit.length;
        queue.pushWithText(e, view(ev.edit.text), EventQueue::TextSlot::Text);
        return;
    }
    case SDL_EVENT_KEYMAP_CHANGED: pushApp(OsEventType::KeymapChanged); return;
    case SDL_EVENT_KEYBOARD_ADDED:
    case SDL_EVENT_KEYBOARD_REMOVED: {
        OsEvent e = base(t == SDL_EVENT_KEYBOARD_ADDED ? OsEventType::KeyboardAdded : OsEventType::KeyboardRemoved, ev.kdevice.timestamp);
        e.device.deviceId = ev.kdevice.which;
        queue.push(e);
        return;
    }
    case SDL_EVENT_SCREEN_KEYBOARD_SHOWN: pushApp(OsEventType::ScreenKeyboardShown); return;
    case SDL_EVENT_SCREEN_KEYBOARD_HIDDEN: pushApp(OsEventType::ScreenKeyboardHidden); return;
    // Mouse ---------------------------------------------------------------------------------------
    case SDL_EVENT_MOUSE_MOTION: {
        OsEvent e = base(OsEventType::MouseMotion, ev.motion.timestamp, ev.motion.windowID);
        e.motion = {ev.motion.x, ev.motion.y, ev.motion.xrel, ev.motion.yrel, ev.motion.state, ev.motion.which};
        queue.push(e);
        return;
    }
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP: {
        OsEvent e = base(ev.button.down ? OsEventType::MouseButtonDown : OsEventType::MouseButtonUp, ev.button.timestamp, ev.button.windowID);
        e.button = {ev.button.x, ev.button.y, ev.button.which, static_cast<MouseButton>(ev.button.button), ev.button.clicks, ev.button.down};
        queue.push(e);
        return;
    }
    case SDL_EVENT_MOUSE_WHEEL: {
        OsEvent e = base(OsEventType::MouseWheel, ev.wheel.timestamp, ev.wheel.windowID);
        const bool flipped = ev.wheel.direction == SDL_MOUSEWHEEL_FLIPPED;
        const float sign = flipped ? -1.0f : 1.0f;
        e.wheel = {ev.wheel.x * sign,       ev.wheel.y * sign,          ev.wheel.mouse_x, ev.wheel.mouse_y,
                   ev.wheel.integer_x * (flipped ? -1 : 1), ev.wheel.integer_y * (flipped ? -1 : 1), ev.wheel.which, flipped};
        queue.push(e);
        return;
    }
    case SDL_EVENT_MOUSE_ADDED:
    case SDL_EVENT_MOUSE_REMOVED: {
        OsEvent e = base(t == SDL_EVENT_MOUSE_ADDED ? OsEventType::MouseAdded : OsEventType::MouseRemoved, ev.mdevice.timestamp);
        e.device.deviceId = ev.mdevice.which;
        queue.push(e);
        return;
    }
    // Touch ---------------------------------------------------------------------------------------
    case SDL_EVENT_FINGER_DOWN:
    case SDL_EVENT_FINGER_UP:
    case SDL_EVENT_FINGER_MOTION:
    case SDL_EVENT_FINGER_CANCELED: {
        const OsEventType type = t == SDL_EVENT_FINGER_DOWN   ? OsEventType::TouchDown
                                 : t == SDL_EVENT_FINGER_UP   ? OsEventType::TouchUp
                                 : t == SDL_EVENT_FINGER_MOTION ? OsEventType::TouchMotion
                                                                : OsEventType::TouchCancelled;
        OsEvent e = base(type, ev.tfinger.timestamp, ev.tfinger.windowID);
        e.touch = {ev.tfinger.touchID, ev.tfinger.fingerID, ev.tfinger.x, ev.tfinger.y, ev.tfinger.dx, ev.tfinger.dy, ev.tfinger.pressure};
        queue.push(e);
        return;
    }
    case SDL_EVENT_PINCH_BEGIN:
    case SDL_EVENT_PINCH_UPDATE:
    case SDL_EVENT_PINCH_END: {
        const OsEventType type = t == SDL_EVENT_PINCH_BEGIN    ? OsEventType::PinchBegin
                                 : t == SDL_EVENT_PINCH_UPDATE ? OsEventType::PinchUpdate
                                                               : OsEventType::PinchEnd;
        OsEvent e = base(type, ev.pinch.timestamp, ev.pinch.windowID);
        e.pinch.scale = ev.pinch.scale;
        queue.push(e);
        return;
    }
    // Clipboard / drag & drop ---------------------------------------------------------------------
    case SDL_EVENT_CLIPBOARD_UPDATE: pushApp(OsEventType::ClipboardUpdated); return;
    case SDL_EVENT_DROP_BEGIN:
    case SDL_EVENT_DROP_COMPLETE:
    case SDL_EVENT_DROP_POSITION:
    case SDL_EVENT_DROP_FILE:
    case SDL_EVENT_DROP_TEXT: {
        const OsEventType type = t == SDL_EVENT_DROP_BEGIN      ? OsEventType::DropBegin
                                 : t == SDL_EVENT_DROP_COMPLETE ? OsEventType::DropComplete
                                 : t == SDL_EVENT_DROP_POSITION ? OsEventType::DropPosition
                                 : t == SDL_EVENT_DROP_FILE     ? OsEventType::DropFile
                                                                : OsEventType::DropText;
        OsEvent e = base(type, ev.drop.timestamp, ev.drop.windowID);
        e.drop.x = ev.drop.x;
        e.drop.y = ev.drop.y;
        const std::string_view data = view(ev.drop.data);
        const std::string_view source = view(ev.drop.source);
        e.drop.text = queue.storeText(data); // the path first: it matters more than the name of the application
        e.drop.source = queue.storeText(source);
        if (e.drop.text.size != data.size() || e.drop.source.size != source.size()) e.flags = OsEventFlags::TextTruncated;
        queue.push(e);
        return;
    }
    default:
        return; // owned but intentionally not forwarded (pen, IME candidates, sentinel, metal resize...)
    }
}

Status Sdl3Backend::pollEvents(EventQueue& queue) {
    CYSLYN_TRACE_SCOPE("CySlyn.SDL3.pollEvents");
    SDL_PumpEvents();
    // The answer of a dialog that does not fit goes on at the next poll, before newer events: its paths stay together.
    if (!flushDialogs(queue)) {
        leftEvents_ = true;
        return Status::ok();
    }
    // Each owned SDL event produces at most one OsEvent. The first one without room, for itself or for its text,
    // stops the translation: it stays in SDL's queue for the next poll with all that follows (no loss, no cut path).
    bool full = false;
    for (;;) {
        const std::size_t room = queue.capacity() > queue.size() ? queue.capacity() - queue.size() : 0;
        full = full || room == 0;
        if (full) break;
        const int wanted = static_cast<int>(std::min(room, scratch_.size()));
        const int got = SDL_PeepEvents(scratch_.data(), wanted, SDL_GETEVENT, SDL_EVENT_FIRST, SDL_EVENT_LAST);
        if (got <= 0) break;
        for (int i = 0; i < got; ++i) {
            const SDL_Event& ev = scratch_[static_cast<std::size_t>(i)];
            const bool foreignUserEvent = ev.type == wakeEventType_ && ev.user.data1 != this;
            const bool mine = owns(ev.type) && !foreignUserEvent;
            full = full || (mine && !hasRoomFor(queue, textBytes(ev)));
            if (mine && !full && ev.type == SDL_EVENT_WINDOW_HDR_STATE_CHANGED) {
                // The only one that may give two: its monitor first, then the window, at the next poll if need be.
                SDL_Window* win = SDL_GetWindowFromID(ev.window.windowID);
                if (const HdrPayload seen = win ? windowHdr(win) : HdrPayload{}; isMonitorHdrNews(seen)) {
                    monitorHdr_[seen.monitor.value] = seen;
                    OsEvent e = base(OsEventType::MonitorHdrChanged, ev.window.timestamp);
                    e.hdr = seen;
                    queue.push(e);
                    full = !hasRoomFor(queue, 0);
                }
            }
            if (mine && !full) {
                translate(ev, queue);
            } else {
                kept_.push_back(ev);
            }
        }
        if (got < wanted) break;
    }
    leftEvents_ = full || !kept_.empty();
    if (kept_.empty()) return Status::ok();
    // SDL only adds at the end of its queue: what is still there goes through kept_ too, or it would come first.
    while (full) {
        const int got = SDL_PeepEvents(scratch_.data(), static_cast<int>(scratch_.size()), SDL_GETEVENT, SDL_EVENT_FIRST, SDL_EVENT_LAST);
        if (got <= 0) break;
        kept_.insert(kept_.end(), scratch_.begin(), scratch_.begin() + got);
    }
    // The text of an event is owned by SDL and follows it back into the queue.
    SDL_PeepEvents(kept_.data(), static_cast<int>(kept_.size()), SDL_ADDEVENT, SDL_EVENT_FIRST, SDL_EVENT_LAST);
    kept_.clear();
    return Status::ok();
}

Status Sdl3Backend::waitEvents(EventQueue& queue, std::uint32_t timeoutMs) {
    CYSLYN_TRACE_SCOPE("CySlyn.SDL3.waitEvents");
    const std::size_t before = queue.size();
    Status s = pollEvents(queue);
    if (s && queue.size() == before && timeoutMs != 0 && !leftEvents_) {
        // Peek-wait (event pointer null): returns on the first queued event, ours or another client's. Not when the poll
        // has just taken a wake-up out of SDL's queue: nothing would end the wait any more.
        if (!wakeSeen_) {
            CYSLYN_TRACE_SCOPE("CySlyn.SDL3.waitForEvent");
            SDL_WaitEventTimeout(nullptr, timeoutMs > 0x7FFFFFFFu ? 0x7FFFFFFF : static_cast<Sint32>(timeoutMs));
        }
        s = pollEvents(queue);
    }
    wakeSeen_ = false; // answered: the caller has control again
    return s;
}

void Sdl3Backend::wakeUp() noexcept {
    if (wakeEventType_ == 0) return;
    SDL_Event ev{};
    ev.type = wakeEventType_;
    ev.user.data1 = this; // tag: an unrelated client pushing the same raw type is left alone
    SDL_PushEvent(&ev);   // thread-safe; translate() turns it into wakeSeen_
}

} // namespace cyslyn::detail::sdl3
