// --- Custard Engine header v1 ---
// File: Engine/Source/Platform/Window.h
// Author: Nigel
// Created: 2026-12-31
// Modified: 2026-12-31
// Copyright: © 2026 Coding Custard Studios
// SHA-256: 4e7418d5bedf60f79c7eaaa087abd89425651f03502927379bf708381bfc59dd
// --- End Custard Engine header ---

// WindowLifecycle calls this Platform API from its main thread to open one
// window, read its state, wait for changes and request software repaints.
// Returned values belong to the caller. Window alone owns the SDL resources.
#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <variant>

namespace custard::platform {
struct WindowSnapshot {
    std::uint32_t id;          // Identifies this window from creation until destruction.
    bool keyboardFocused;      // Changes when the window gains or loses keyboard focus.
    bool minimised;            // Changes when the window is minimised or restored.
    std::uint32_t displayId;   // Changes when the window moves to another display.
    float displayScale;        // SDL content scale for this window, updated on scale change.
    int clientWidth;           // Observed client width in window coordinates.
    int clientHeight;          // Observed client height in window coordinates.
    int drawableWidth;         // Observed drawable width in pixels, tracked independently.
    int drawableHeight;        // Observed drawable height in pixels, tracked independently.
};

// Identifies the SDL notification carried by a change.
enum class WindowTransition {
    Exposed,
    Resized,
    PixelSizeChanged,
    FocusGained,
    FocusLost,
    Minimised,
    Maximised,
    Restored,
    DisplayChanged,
    ScaleChanged,
    DisplayAdded,
    DisplayRemoved,
    CloseRequested,
    QuitRequested
};

struct WindowChange {
    WindowTransition transition; // Notification delivered in SDL queue order.
    WindowSnapshot snapshot;     // Owned copy of the observed state after this notification.
    std::uint32_t hotplugId;      // Display added or removed, zero for other notifications.
};

struct WindowError {
    std::string operation; // Owned name of the step that failed.
    std::string message;   // Owned error copied before any SDL cleanup.
};

struct WindowSurfaceSize {
    int width;  // Width in pixels of the surface used for this completed paint.
    int height; // Height in pixels of the surface used for this completed paint.
};

// Construct, use and destroy on the main thread. Only one Window can be open.
class Window {
public:
    // Starts empty and performs no SDL work.
    Window();
    // Releases an acquired window and then SDL video. Safe after a failed open.
    ~Window();

    // Ownership stays with this instance through event dispatch and cleanup.
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    // Requests a visible resizable window of the given client dimensions.
    // Returns observed initial state on success. On failure, releases any
    // resources acquired during the attempt and returns the original error.
    // rejectCreation asks SDL to reject a parentless modal for the diagnostic.
    std::variant<WindowSnapshot, WindowError> open(int width, int height, bool rejectCreation = false);

    // After open, blocks until a relevant event or error. Delivers changes
    // in queue order and retains a close or quit request until destruction.
    std::variant<WindowChange, WindowError> waitForChange();

    // Fills and updates the current software surface with the caller's RGB
    // colour. Returns its pixel size, monostate when minimised or stopping,
    // or an owned error if the window is closed or an SDL operation fails.
    std::variant<WindowSurfaceSize, std::monostate, WindowError>
    paintSolidBackground(std::uint8_t red, std::uint8_t green, std::uint8_t blue);

private:
    struct State;
    std::unique_ptr<State> state_; // Owns video, the window and observed state after open.
};
}
