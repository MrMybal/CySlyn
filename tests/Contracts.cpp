// SPDX-License-Identifier: MIT
// Copyright (c) 2026 MrMybal CyberAlien
//
// ABI / contract regression: event layout, stable enum values, USB HID scancodes, EventQueue guarantees,
// custom chrome hit testing and the zero-leak rule for public headers (no SDL3 / OS / Vulkan headers or types).
#include "TestHarness.h"

#include <cyslyn/CySlyn.h>
#include <cyslyn/gpu/VulkanSurface.h>

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <type_traits>
#include <vector>

using namespace cyslyn;

namespace {

void layoutContracts() {
    static_assert(sizeof(OsEvent) == 64);
    static_assert(std::is_trivially_copyable_v<OsEvent>);
    static_assert(std::is_standard_layout_v<OsEvent>);
    static_assert(offsetof(OsEvent, type) == 0);
    static_assert(offsetof(OsEvent, flags) == 2 && sizeof(OsEventFlags) == 2);
    static_assert(offsetof(OsEvent, window) == 4);
    static_assert(offsetof(OsEvent, timestampNs) == 8);
    static_assert(offsetof(OsEvent, raw) == 16);
    static_assert(sizeof(WindowPayload) <= 48 && sizeof(KeyPayload) <= 48 && sizeof(TextPayload) <= 48);
    static_assert(sizeof(MouseMotionPayload) <= 48 && sizeof(MouseButtonPayload) <= 48 && sizeof(MouseWheelPayload) <= 48);
    static_assert(sizeof(TouchPayload) <= 48 && sizeof(DropPayload) <= 48 && sizeof(FileDialogPayload) <= 48);
    static_assert(sizeof(HdrPayload) <= 48 && sizeof(DevicePayload) <= 48 && sizeof(ThemePayload) <= 48 && sizeof(PinchPayload) <= 48);
    static_assert(sizeof(WindowId) == 4 && sizeof(MonitorId) == 4 && sizeof(CursorId) == 4);
    static_assert(sizeof(Scancode) == 2 && sizeof(KeyMod) == 2 && sizeof(Keycode) == 4);
    static_assert(sizeof(VulkanSurfaceHandle) == 8, "VkSurfaceKHR is a 64-bit non-dispatchable handle everywhere");
    static_assert(sizeof(VulkanInstanceHandle) == sizeof(void*));

    OsEvent e;
    CYSLYN_CHECK(e.type == OsEventType::None);
    CYSLYN_CHECK(!e.window.isValid());
    for (unsigned char byte : e.raw) CYSLYN_CHECK_EQ(byte, 0);

    // Stable category anchors (ABI): consumers may persist/replay events.
    CYSLYN_CHECK_EQ(static_cast<int>(OsEventType::QuitRequested), 1);
    CYSLYN_CHECK_EQ(static_cast<int>(OsEventType::MonitorAdded), 64);
    CYSLYN_CHECK_EQ(static_cast<int>(OsEventType::WindowShown), 128);
    CYSLYN_CHECK_EQ(static_cast<int>(OsEventType::KeyDown), 192);
    CYSLYN_CHECK_EQ(static_cast<int>(OsEventType::MouseMotion), 256);
    CYSLYN_CHECK_EQ(static_cast<int>(OsEventType::TouchDown), 320);
    CYSLYN_CHECK_EQ(static_cast<int>(OsEventType::DropBegin), 384);
    CYSLYN_CHECK_EQ(static_cast<int>(OsEventType::FileDialogResult), 448);
    CYSLYN_CHECK(isWindowEvent(OsEventType::WindowHdrStateChanged));
    CYSLYN_CHECK(isKeyboardEvent(OsEventType::TextEditing));
    CYSLYN_CHECK(isMouseEvent(OsEventType::MouseWheel));
    CYSLYN_CHECK(isTouchEvent(OsEventType::TouchCancelled));
    CYSLYN_CHECK(isTouchEvent(OsEventType::PinchEnd));
    CYSLYN_CHECK(isKeyboardEvent(OsEventType::ScreenKeyboardHidden));
    CYSLYN_CHECK(std::string(osEventTypeName(OsEventType::PinchUpdate)) == "PinchUpdate");
    CYSLYN_CHECK(std::string(osEventTypeName(OsEventType::WindowPixelSizeChanged)) == "WindowPixelSizeChanged");
    CYSLYN_CHECK(std::string(osEventTypeName(OsEventType::FileDialogPath)) == "FileDialogPath");

    // Values shared with SDL3 / CyPylor.
    CYSLYN_CHECK_EQ(static_cast<int>(MouseButton::Left), 1);
    CYSLYN_CHECK_EQ(static_cast<int>(MouseButton::X2), 5);
    CYSLYN_CHECK_EQ(buttonMask(MouseButton::Left), 1u);
    CYSLYN_CHECK_EQ(buttonMask(MouseButton::Right), 4u);
    CYSLYN_CHECK_EQ(buttonMask(MouseButton::X2), 16u);
    CYSLYN_CHECK_EQ(buttonMask(MouseButton::None), 0u);
    CYSLYN_CHECK_EQ(static_cast<int>(KeyMod::LeftCtrl), 0x0040);
    CYSLYN_CHECK_EQ(static_cast<int>(KeyMod::AltGr), 0x4000);
    CYSLYN_CHECK_EQ(static_cast<int>(KeyMod::Shift), 0x0003);
    CYSLYN_CHECK(hasAny(KeyMod::RightShift | KeyMod::NumLock, KeyMod::Shift));
    CYSLYN_CHECK(!hasAny(KeyMod::NumLock, KeyMod::Ctrl));
    CYSLYN_CHECK_EQ(static_cast<int>(SystemCursor::Pointer), 11);
    CYSLYN_CHECK_EQ(static_cast<int>(SystemCursor::Count), 20);
    CYSLYN_CHECK_EQ(static_cast<int>(HitTestResult::Draggable), 1);
    CYSLYN_CHECK_EQ(static_cast<int>(HitTestResult::ResizeLeft), 9);
    CYSLYN_CHECK_EQ(kKeycodeScancodeMask, 0x40000000u);
}

void scancodeContracts() {
    // USB HID Usage Page 0x07 usage IDs.
    CYSLYN_CHECK_EQ(toUsbHidUsage(Scancode::A), 0x04);
    CYSLYN_CHECK_EQ(toUsbHidUsage(Scancode::Z), 0x1D);
    CYSLYN_CHECK_EQ(toUsbHidUsage(Scancode::W), 0x1A);
    CYSLYN_CHECK_EQ(toUsbHidUsage(Scancode::Digit1), 0x1E);
    CYSLYN_CHECK_EQ(toUsbHidUsage(Scancode::Digit0), 0x27);
    CYSLYN_CHECK_EQ(toUsbHidUsage(Scancode::Return), 0x28);
    CYSLYN_CHECK_EQ(toUsbHidUsage(Scancode::Escape), 0x29);
    CYSLYN_CHECK_EQ(toUsbHidUsage(Scancode::Space), 0x2C);
    CYSLYN_CHECK_EQ(toUsbHidUsage(Scancode::F1), 0x3A);
    CYSLYN_CHECK_EQ(toUsbHidUsage(Scancode::F12), 0x45);
    CYSLYN_CHECK_EQ(toUsbHidUsage(Scancode::Right), 0x4F);
    CYSLYN_CHECK_EQ(toUsbHidUsage(Scancode::KeypadEnter), 0x58);
    CYSLYN_CHECK_EQ(toUsbHidUsage(Scancode::NonUsBackslash), 0x64);
    CYSLYN_CHECK_EQ(toUsbHidUsage(Scancode::F24), 0x73);
    CYSLYN_CHECK_EQ(toUsbHidUsage(Scancode::LeftCtrl), 0xE0);
    CYSLYN_CHECK_EQ(toUsbHidUsage(Scancode::RightGui), 0xE7);
    CYSLYN_CHECK_EQ(toUsbHidUsage(Scancode::MediaPlay), 262);
    CYSLYN_CHECK_EQ(toUsbHidUsage(Scancode::EndCall), 290);
    CYSLYN_CHECK(isUsbHidKeyboardPage(Scancode::A));
    CYSLYN_CHECK(isUsbHidKeyboardPage(Scancode::RightGui));
    CYSLYN_CHECK(!isUsbHidKeyboardPage(Scancode::MediaPlay));
    CYSLYN_CHECK(!isUsbHidKeyboardPage(Scancode::Unknown));
    CYSLYN_CHECK(isModifierScancode(Scancode::LeftShift));
    CYSLYN_CHECK(!isModifierScancode(Scancode::CapsLock));
    CYSLYN_CHECK_EQ(kScancodeTableSize, 247);

    // Names (SDL_GetScancodeName strings) and round trip.
    CYSLYN_CHECK(scancodeName(Scancode::A) == "A");
    CYSLYN_CHECK(scancodeName(Scancode::LeftShift) == "Left Shift");
    CYSLYN_CHECK(scancodeName(Scancode::Keypad1) == "Keypad 1");
    CYSLYN_CHECK(scancodeName(Scancode::Backslash) == "\\");
    CYSLYN_CHECK(scancodeName(Scancode::Unknown).empty());
    CYSLYN_CHECK(scancodeName(static_cast<Scancode>(500)).empty());
    CYSLYN_CHECK(scancodeName(static_cast<Scancode>(60000)).empty());
    CYSLYN_CHECK(scancodeFromName("left shift") == Scancode::LeftShift);
    CYSLYN_CHECK(scancodeFromName("Nope") == Scancode::Unknown);
    CYSLYN_CHECK(scancodeFromName("") == Scancode::Unknown);

    std::set<std::uint16_t> values;
    int named = 0;
#define CYSLYN_SCANCODE_X(enumerator, value, label)                                         \
    CYSLYN_CHECK(values.insert(value).second);                                              \
    CYSLYN_CHECK(isKnownScancode(value));                                                   \
    if (std::string_view(label).size() > 0) {                                               \
        ++named;                                                                            \
        CYSLYN_CHECK(scancodeName(Scancode::enumerator) == std::string_view(label));         \
        const Scancode back = scancodeFromName(label);                                      \
        CYSLYN_CHECK(scancodeName(back) == std::string_view(label));                        \
    }
#include <cyslyn/events/ScancodeList.inl>
#undef CYSLYN_SCANCODE_X
    CYSLYN_CHECK_EQ(static_cast<int>(values.size()), static_cast<int>(kScancodeTableSize));
    CYSLYN_CHECK(named >= 240);
    for (std::uint16_t v : values) CYSLYN_CHECK(v < kScancodeCount);
    CYSLYN_CHECK(!isKnownScancode(1) && !isKnownScancode(3) && !isKnownScancode(130) && !isKnownScancode(165) && !isKnownScancode(511));
}

void statusContracts() {
    Status ok;
    CYSLYN_CHECK(ok.isOk());
    CYSLYN_CHECK(std::string(ok.message()) == "Ok");
    Status bad(StatusCode::NotFound, "missing");
    CYSLYN_CHECK(!bad);
    CYSLYN_CHECK(std::string(bad.message()) == "missing");
    CYSLYN_CHECK(std::string(Status(StatusCode::QueueFull).message()) == "QueueFull");

    Result<std::string> value(std::string("abc"));
    CYSLYN_CHECK(value.isOk() && *value == "abc" && value->size() == 3);
    Result<std::string> error(Status(StatusCode::NotSupported, "nope"));
    CYSLYN_CHECK(!error && error.status().code() == StatusCode::NotSupported);
    CYSLYN_CHECK(error.valueOr("fallback") == "fallback");
    Result<std::string> copy = value;
    Result<std::string> moved = std::move(copy);
    CYSLYN_CHECK(moved.isOk() && moved.value() == "abc");
    moved = error;
    CYSLYN_CHECK(!moved);
    Result<int> fromOk{Status::ok()};
    CYSLYN_CHECK(!fromOk && fromOk.status().code() == StatusCode::InvalidState);
}

void eventQueueContracts() {
    EventQueue queue({4, 17});
    CYSLYN_CHECK_EQ(queue.capacity(), 4u);
    CYSLYN_CHECK_EQ(queue.textCapacity(), 17u);
    CYSLYN_CHECK(queue.empty());

    OsEvent e;
    e.type = OsEventType::TextInput;
    e.window = WindowId{7};
    CYSLYN_CHECK(queue.pushWithText(e, "h\xC3\xA9llo", EventQueue::TextSlot::Text)); // "héllo" 6 bytes
    const OsEvent& stored = queue.events()[0];
    CYSLYN_CHECK(queue.text(stored.text.text) == "h\xC3\xA9llo");
    CYSLYN_CHECK_EQ(queue.textUsed(), 6u);
    CYSLYN_CHECK(!hasFlag(stored.flags, OsEventFlags::TextTruncated));

    // 17-byte arena, 11 bytes left; "\xE2\x82\xAC" (euro, 3 bytes) x4 = 12 bytes -> truncated to 3 whole code points (9 bytes).
    CYSLYN_CHECK(queue.pushWithText(e, "\xE2\x82\xAC\xE2\x82\xAC\xE2\x82\xAC\xE2\x82\xAC", EventQueue::TextSlot::Text));
    CYSLYN_CHECK_EQ(queue.events()[1].text.text.size, 9u);
    CYSLYN_CHECK_EQ(queue.truncatedTexts(), 1u);
    CYSLYN_CHECK(hasFlag(queue.events()[1].flags, OsEventFlags::TextTruncated)); // B1: the event itself says so

    OsEvent drop;
    drop.type = OsEventType::DropFile;
    CYSLYN_CHECK(queue.pushWithText(drop, "ab", EventQueue::TextSlot::DropText));
    CYSLYN_CHECK(queue.text(queue.events()[2].drop.text) == "ab");
    CYSLYN_CHECK(queue.events()[2].flags == OsEventFlags::None);
    OsEvent last;
    last.type = OsEventType::QuitRequested;
    CYSLYN_CHECK(queue.push(last));
    CYSLYN_CHECK(!queue.push(last)); // full
    CYSLYN_CHECK(!queue.pushWithText(e, "x", EventQueue::TextSlot::Text));
    CYSLYN_CHECK_EQ(queue.droppedEvents(), 2u);
    CYSLYN_CHECK_EQ(queue.size(), 4u);
    CYSLYN_CHECK(queue.text(TextRef{100, 5}).empty()); // out of range never reads garbage

    queue.clear();
    CYSLYN_CHECK(queue.empty());
    CYSLYN_CHECK_EQ(queue.textUsed(), 0u);
    CYSLYN_CHECK_EQ(queue.droppedEvents(), 2u); // counters survive clear()
    queue.resetCounters();
    CYSLYN_CHECK_EQ(queue.droppedEvents(), 0u);

    EventQueue movedQueue = std::move(queue);
    CYSLYN_CHECK_EQ(movedQueue.capacity(), 4u);

    CYSLYN_CHECK(truncateUtf8("abc", 10) == "abc");
    CYSLYN_CHECK(truncateUtf8("a\xC3\xA9", 2) == "a");
    CYSLYN_CHECK(truncateUtf8("\xF0\x9F\x98\x80", 3).empty());
}

void chromeContracts() {
    CustomChromeDesc chrome;
    chrome.captionHeight = 30;
    chrome.resizeBorder = 5;
    chrome.clientRegionCount = 1;
    chrome.clientRegions[0] = Rect{700, 0, 100, 30}; // close/min/max buttons
    const Extent2D size{800, 600};
    CYSLYN_CHECK(computeChromeHitTest(chrome, size, {2, 2}) == HitTestResult::ResizeTopLeft);
    CYSLYN_CHECK(computeChromeHitTest(chrome, size, {400, 2}) == HitTestResult::ResizeTop);
    CYSLYN_CHECK(computeChromeHitTest(chrome, size, {400, 15}) == HitTestResult::Draggable);
    CYSLYN_CHECK(computeChromeHitTest(chrome, size, {750, 15}) == HitTestResult::Normal);
    CYSLYN_CHECK(computeChromeHitTest(chrome, size, {750, 2}) == HitTestResult::Normal); // client region wins
    CYSLYN_CHECK(computeChromeHitTest(chrome, size, {400, 300}) == HitTestResult::Normal);
    CYSLYN_CHECK(computeChromeHitTest(chrome, size, {797, 300}) == HitTestResult::ResizeRight);
    CYSLYN_CHECK(computeChromeHitTest(chrome, size, {2, 300}) == HitTestResult::ResizeLeft);
    CYSLYN_CHECK(computeChromeHitTest(chrome, size, {400, 598}) == HitTestResult::ResizeBottom);
    CYSLYN_CHECK(computeChromeHitTest(chrome, size, {798, 598}) == HitTestResult::ResizeBottomRight);
    CYSLYN_CHECK(computeChromeHitTest(chrome, size, {1, 598}) == HitTestResult::ResizeBottomLeft);
    CYSLYN_CHECK(computeChromeHitTest(chrome, size, {798, 1}) == HitTestResult::Normal); // inside client region
    CYSLYN_CHECK(computeChromeHitTest(chrome, size, {400, 2}, /*resizable=*/false) == HitTestResult::Draggable);
    CYSLYN_CHECK(computeChromeHitTest(chrome, size, {-1, 10}) == HitTestResult::Normal);
    CYSLYN_CHECK(computeChromeHitTest(chrome, size, {800, 10}) == HitTestResult::Normal);
    chrome.clientRegionCount = 99; // clamped, never reads out of bounds
    CYSLYN_CHECK(computeChromeHitTest(chrome, size, {400, 15}) == HitTestResult::Draggable);
}

void displayContracts() {
    HdrCapabilities sdr;
    CYSLYN_CHECK(sdr.sdrWhiteNits() == 80.0f);
    CYSLYN_CHECK(sdr.peakNits() == 80.0f);
    sdr.maxLuminanceNits = 270.0f; // SDR desktop on a 270-nit panel: the swapchain still tops out at SDR white
    CYSLYN_CHECK(sdr.peakNits() == 80.0f && sdr.maxLuminanceNits == 270.0f);
    HdrCapabilities hdr;
    hdr.hdrEnabled = true;
    hdr.sdrWhiteLevel = 2.5f; // 200 nits paper white
    hdr.hdrHeadroom = 5.0f;   // 1000 nits
    CYSLYN_CHECK(hdr.sdrWhiteNits() == 200.0f);
    CYSLYN_CHECK(hdr.peakNits() == 1000.0f);
    hdr.maxLuminanceNits = 1400.0f; // EDID/DXGI panel peak wins
    CYSLYN_CHECK(hdr.peakNits() == 1400.0f);

    DisplayMode mode;
    mode.refreshRateMilliHz = 59940;
    CYSLYN_CHECK(mode.refreshRateHz() > 59.93f && mode.refreshRateHz() < 59.95f);
    Rect r{10, 20, 30, 40};
    CYSLYN_CHECK(r.contains({10, 20}) && r.contains({39, 59}) && !r.contains({40, 20}) && !r.contains({9, 20}));
    CYSLYN_CHECK((Extent2D{0, 5}.isEmpty() && !Extent2D{1, 1}.isEmpty()));
    CYSLYN_CHECK(linkedVersion().major == kVersion.major && linkedVersion().minor == kVersion.minor);
}

std::string stripComments(const std::string& src) {
    std::string out;
    out.reserve(src.size());
    for (std::size_t i = 0; i < src.size();) {
        if (src.compare(i, 2, "//") == 0) {
            while (i < src.size() && src[i] != '\n') ++i;
        } else if (src.compare(i, 2, "/*") == 0) {
            const std::size_t end = src.find("*/", i + 2);
            i = end == std::string::npos ? src.size() : end + 2;
        } else if (src[i] == '"') {
            // Keep string literals but skip escaped quotes.
            out += src[i++];
            while (i < src.size() && src[i] != '"') {
                if (src[i] == '\\' && i + 1 < src.size()) out += src[i++];
                out += src[i++];
            }
            if (i < src.size()) out += src[i++];
        } else {
            out += src[i++];
        }
    }
    return out;
}

void zeroLeakContracts() {
    const std::filesystem::path root = std::filesystem::path(CYSLYN_SOURCE_DIR) / "include" / "cyslyn";
    CYSLYN_CHECK(std::filesystem::is_directory(root));
    const char* forbidden[] = {"SDL_", "SDL3/", "<SDL", "windows.h", "Windows.h", "vulkan/", "vulkan.h", "X11/",
                               "wayland-client", "Cocoa/", "AppKit/", "UIKit/", "android/", "jni.h", "dxgi", "HWND",
                               "VkInstance", "VkSurfaceKHR", "objc/", "#import"};
    int files = 0;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(root)) {
        if (!entry.is_regular_file()) continue;
        const auto ext = entry.path().extension().string();
        if (ext != ".h" && ext != ".inl") continue;
        ++files;
        std::ifstream in(entry.path(), std::ios::binary);
        std::stringstream buffer;
        buffer << in.rdbuf();
        const std::string code = stripComments(buffer.str());
        for (const char* token : forbidden) {
            if (code.find(token) != std::string::npos) {
                test::fail(__FILE__, __LINE__, entry.path().string() + " exposes forbidden token '" + token + "'");
            }
        }
        ++test::checkCount();
    }
    CYSLYN_CHECK(files >= 17);
}

} // namespace

void contractsRegression() {
    layoutContracts();
    scancodeContracts();
    statusContracts();
    eventQueueContracts();
    chromeContracts();
    displayContracts();
    zeroLeakContracts();
}
