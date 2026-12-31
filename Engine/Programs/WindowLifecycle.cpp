// --- Custard Engine header v1 ---
// File: Engine/Programs/WindowLifecycle.cpp
// Author: Nigel
// Created: 2026-12-31
// Modified: 2026-12-31
// Copyright: © 2026 Coding Custard Studios
// SHA-256: 28d71ff5699fe52681328a793af87021378bdb1298fa72a2b5e24b5cb5ef12ab
// --- End Custard Engine header ---

// Nigel runs this standalone console program to inspect a single SDL window.
// It requests a solid background through Platform and prints window changes
// and completed repaints. Leaving scope releases the Platform window.
#include "Platform/Window.h"

#include <iostream>
#include <string_view>

namespace {
using namespace custard::platform;

int reportError(const WindowError& error) {
    std::cerr << error.operation << " failed: " << error.message << '\n';
    return 1;
}

void printInitial(const WindowSnapshot& state) {
    std::cout << "Opened window " << state.id
              << " | keyboard focus " << (state.keyboardFocused ? "yes" : "no")
              << " | " << (state.minimised ? "minimised" : "restored")
              << " | display " << state.displayId << " | scale " << state.displayScale
              << " | client " << state.clientWidth << 'x' << state.clientHeight
              << " | drawable " << state.drawableWidth << 'x' << state.drawableHeight << " px\n";
}

bool printChange(const WindowChange& change) {
    const auto& state = change.snapshot;
    switch (change.transition) {
    case WindowTransition::Exposed: std::cout << "Exposed\n"; break;
    case WindowTransition::Resized:
        std::cout << "Resized | client " << state.clientWidth << 'x' << state.clientHeight << '\n';
        break;
    case WindowTransition::PixelSizeChanged:
        std::cout << "Pixel size changed | drawable " << state.drawableWidth << 'x'
                  << state.drawableHeight << " px\n";
        break;
    case WindowTransition::FocusGained: std::cout << "Keyboard focus gained\n"; break;
    case WindowTransition::FocusLost: std::cout << "Keyboard focus lost\n"; break;
    case WindowTransition::Minimised: std::cout << "Minimised\n"; break;
    case WindowTransition::Maximised: std::cout << "Maximised\n"; break;
    case WindowTransition::Restored: std::cout << "Restored\n"; break;
    case WindowTransition::DisplayChanged: std::cout << "Window moved to display " << state.displayId << '\n'; break;
    case WindowTransition::ScaleChanged: std::cout << "Window scale changed | scale " << state.displayScale << '\n'; break;
    case WindowTransition::DisplayAdded: std::cout << "Display added | display " << change.hotplugId << '\n'; break;
    case WindowTransition::DisplayRemoved: std::cout << "Display removed | display " << change.hotplugId << '\n'; break;
    case WindowTransition::CloseRequested: std::cout << "Window close requested\n"; return false;
    case WindowTransition::QuitRequested: std::cout << "Application quit requested\n"; return false;
    }
    return true;
}

std::string_view repaintReason(WindowTransition transition) {
    switch (transition) {
    case WindowTransition::Exposed: return "exposed";
    case WindowTransition::Resized: return "resized";
    case WindowTransition::PixelSizeChanged: return "pixel size changed";
    case WindowTransition::Maximised: return "maximised";
    case WindowTransition::Restored: return "restored";
    default: return {};
    }
}

int repaint(Window& window, std::string_view reason) {
    // Slate blue makes any unpainted areas easy to spot during this test.
    auto result = window.paintSolidBackground(0x46, 0x59, 0x81);
    if (auto* error = std::get_if<WindowError>(&result)) {
        return reportError(*error);
    }
    if (auto* size = std::get_if<WindowSurfaceSize>(&result)) {
        std::cout << "Repainted | " << reason << " | surface "
                  << size->width << 'x' << size->height << " px\n";
    }
    return 0;
}

int run(bool rejectCreation) {
    Window window;
    auto opened = window.open(800, 600, rejectCreation);
    if (auto* error = std::get_if<WindowError>(&opened)) {
        return reportError(*error);
    }
    if (rejectCreation) {
        std::cerr << "Controlled failure check: SDL unexpectedly accepted the parentless modal\n";
        return 2;
    }
    printInitial(std::get<WindowSnapshot>(opened));
    if (repaint(window, "opened") != 0) {
        return 1;
    }
    for (;;) {
        auto result = window.waitForChange();
        if (auto* error = std::get_if<WindowError>(&result)) {
            return reportError(*error);
        }
        const auto& change = std::get<WindowChange>(result);
        if (!printChange(change)) {
            return 0;
        }
        const auto reason = repaintReason(change.transition);
        if (!reason.empty() && repaint(window, reason) != 0) {
            return 1;
        }
    }
}
}

int main(int argc, char* argv[]) {
    const bool rejectCreation = argc == 2 && std::string_view(argv[1]) == "--fail-create";
    if (argc != 1 && !rejectCreation) {
        std::cerr << "Usage: WindowLifecycle [--fail-create]\n";
        return 2;
    }
    std::cout << std::unitbuf;
    const int result = run(rejectCreation);
    if (result == 0) {
        std::cout << "Window destroyed and SDL shut down\n";
    }
    return result;
}
