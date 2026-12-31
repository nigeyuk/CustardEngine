// --- Custard Engine header v1 ---
// File: Engine/Source/Platform/Window.cpp
// Author: Nigel
// Created: 2026-12-31
// Modified: 2026-12-31
// Copyright: © 2026 Coding Custard Studios
// SHA-256: 5c39b69283a31c3f3252ba5b52a21694d006f47152263820d35aed88b3f34563
// --- End Custard Engine header ---

// WindowLifecycle enters here on the main thread to initialise SDL video,
// create its window, wait for notifications and paint its software surface
// on request. State releases the window before SDL shuts down, including
// when open fails partway through.
#include "Window.h"

#include <SDL3/SDL.h>
#define SDL_MAIN_HANDLED
#include <SDL3/SDL_main.h>

#include <cassert>
#include <utility>

namespace custard::platform {
namespace {
WindowError sdlError(const char* operation) {
    return {operation, SDL_GetError()};
}
}

struct Window::State {
    bool videoStarted = false; // Enables SDL shutdown once initialisation succeeds.
    SDL_Window* window = nullptr; // Owned after creation, released before SDL shutdown.
    WindowSnapshot snapshot{}; // Initial queries fill it, then events update individual fields.
    std::optional<WindowTransition> pendingStop; // Retains the first close or quit request.
    bool softwareSurfaceEnabled = false; // Set before the first diagnostic surface request.

    ~State() {
        if (window) {
            SDL_DestroyWindow(window);
        }
        if (videoStarted) {
            SDL_Quit();
            // This diagnostic owns SDL outright. Check the same cleanup
            // invariant after a normal close and a failed creation.
            assert(SDL_WasInit(SDL_INIT_VIDEO) == 0);
        }
    }
};

Window::Window() = default;
Window::~Window() = default;

std::variant<WindowSnapshot, WindowError> Window::open(int width, int height, bool rejectCreation) {
    if (state_) {
        return WindowError{"Open window", "This owner already has an open window"};
    }
    auto opening = std::make_unique<State>();
    // The diagnostic uses an ordinary console main. SDL's entry point
    // wrapper would normally perform this notification.
    SDL_SetMainReady();
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        return sdlError("SDL_Init(SDL_INIT_VIDEO)");
    }
    opening->videoStarted = true;
    SDL_WindowFlags flagsToCreate = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
    if (rejectCreation) {
        // SDL requires a parent for modal windows. This call supplies none,
        // so it exercises SDL's own creation error after video is acquired.
        flagsToCreate |= SDL_WINDOW_MODAL;
    }
    opening->window = SDL_CreateWindow("Custard Window Lifecycle", width, height, flagsToCreate);
    if (!opening->window) {
        return sdlError("SDL_CreateWindow");
    }

    SDL_Window* window = opening->window;
    auto& observed = opening->snapshot;
    observed.id = SDL_GetWindowID(window);
    if (observed.id == 0) {
        return sdlError("SDL_GetWindowID");
    }
    const auto flags = SDL_GetWindowFlags(window);
    observed.keyboardFocused = (flags & SDL_WINDOW_INPUT_FOCUS) != 0;
    observed.minimised = (flags & SDL_WINDOW_MINIMIZED) != 0;
    observed.displayId = SDL_GetDisplayForWindow(window);
    if (observed.displayId == 0) {
        return sdlError("SDL_GetDisplayForWindow");
    }
    observed.displayScale = SDL_GetWindowDisplayScale(window);
    if (observed.displayScale == 0.0f) {
        return sdlError("SDL_GetWindowDisplayScale");
    }
    if (!SDL_GetWindowSize(window, &observed.clientWidth, &observed.clientHeight)) {
        return sdlError("SDL_GetWindowSize");
    }
    if (!SDL_GetWindowSizeInPixels(window, &observed.drawableWidth, &observed.drawableHeight)) {
        return sdlError("SDL_GetWindowSizeInPixels");
    }
    state_ = std::move(opening);
    return observed;
}

std::variant<WindowChange, WindowError> Window::waitForChange() {
    if (!state_) {
        return WindowError{"Wait for window change", "This owner has no open window"};
    }
    auto& observed = state_->snapshot;
    auto& pendingStop = state_->pendingStop;
    if (pendingStop) {
        return WindowChange{*pendingStop, observed, 0};
    }

    SDL_Event event;
    while (SDL_WaitEvent(&event)) {
        switch (event.type) {
        case SDL_EVENT_QUIT:
            pendingStop = WindowTransition::QuitRequested;
            return WindowChange{*pendingStop, observed, 0};
        case SDL_EVENT_DISPLAY_ADDED:
            return WindowChange{WindowTransition::DisplayAdded, observed, event.display.displayID};
        case SDL_EVENT_DISPLAY_REMOVED:
            return WindowChange{WindowTransition::DisplayRemoved, observed, event.display.displayID};
        default:
            break;
        }
        if (event.type < SDL_EVENT_WINDOW_FIRST || event.type > SDL_EVENT_WINDOW_LAST ||
            event.window.windowID != observed.id) {
            continue;
        }

        // Size and display IDs come from SDL's event payloads. Querying
        // current sizes here could skip earlier changes already in the queue.
        switch (event.type) {
        case SDL_EVENT_WINDOW_EXPOSED:
            return WindowChange{WindowTransition::Exposed, observed, 0};
        case SDL_EVENT_WINDOW_RESIZED:
            observed.clientWidth = event.window.data1;
            observed.clientHeight = event.window.data2;
            return WindowChange{WindowTransition::Resized, observed, 0};
        case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
            observed.drawableWidth = event.window.data1;
            observed.drawableHeight = event.window.data2;
            return WindowChange{WindowTransition::PixelSizeChanged, observed, 0};
        case SDL_EVENT_WINDOW_FOCUS_GAINED:
            observed.keyboardFocused = true;
            return WindowChange{WindowTransition::FocusGained, observed, 0};
        case SDL_EVENT_WINDOW_FOCUS_LOST:
            observed.keyboardFocused = false;
            return WindowChange{WindowTransition::FocusLost, observed, 0};
        case SDL_EVENT_WINDOW_MINIMIZED:
            observed.minimised = true;
            return WindowChange{WindowTransition::Minimised, observed, 0};
        case SDL_EVENT_WINDOW_MAXIMIZED:
            observed.minimised = false;
            return WindowChange{WindowTransition::Maximised, observed, 0};
        case SDL_EVENT_WINDOW_RESTORED:
            observed.minimised = false;
            return WindowChange{WindowTransition::Restored, observed, 0};
        case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
            observed.displayId = static_cast<std::uint32_t>(event.window.data1);
            return WindowChange{WindowTransition::DisplayChanged, observed, 0};
        case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED: {
            // SDL sends a notification without a scale payload. Read the
            // currently available scale when we receive that notification.
            const float scale = SDL_GetWindowDisplayScale(state_->window);
            if (scale == 0.0f) {
                return sdlError("SDL_GetWindowDisplayScale");
            }
            observed.displayScale = scale;
            return WindowChange{WindowTransition::ScaleChanged, observed, 0};
        }
        case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
            pendingStop = WindowTransition::CloseRequested;
            return WindowChange{*pendingStop, observed, 0};
        default:
            break;
        }
    }
    return sdlError("SDL_WaitEvent");
}

std::variant<WindowSurfaceSize, std::monostate, WindowError>
Window::paintSolidBackground(std::uint8_t red, std::uint8_t green, std::uint8_t blue) {
    if (!state_) {
        return WindowError{"Paint window background", "This owner has no open window"};
    }
    SDL_Window* window = state_->window;
    // SDL can process several native messages before delivering their queued
    // notifications. Check live minimisation as well as the delivered state.
    if (state_->pendingStop || state_->snapshot.minimised ||
        (SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED) != 0) {
        return std::monostate{};
    }
    if (!state_->softwareSurfaceEnabled) {
        if (!SDL_SetHintWithPriority(SDL_HINT_FRAMEBUFFER_ACCELERATION, "0", SDL_HINT_OVERRIDE)) {
            return sdlError("SDL_SetHintWithPriority(SDL_HINT_FRAMEBUFFER_ACCELERATION)");
        }
        state_->softwareSurfaceEnabled = true;
    }

    // SDL owns the surface and invalidates it on resize. Fetch it afresh
    // and fill its full extent, even if the queued event describes an older size.
    SDL_Surface* surface = SDL_GetWindowSurface(window);
    if (!surface) {
        return sdlError("SDL_GetWindowSurface");
    }
    const auto pixel = SDL_MapSurfaceRGB(surface, red, green, blue);
    if (!SDL_FillSurfaceRect(surface, nullptr, pixel)) {
        return sdlError("SDL_FillSurfaceRect");
    }
    const WindowSurfaceSize paintedSize{surface->w, surface->h};
    if (!SDL_UpdateWindowSurface(window)) {
        return sdlError("SDL_UpdateWindowSurface");
    }
    return paintedSize;
}
}
