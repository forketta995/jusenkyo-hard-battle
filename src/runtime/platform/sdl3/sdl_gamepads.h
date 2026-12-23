#pragma once

#include "snes_preview_input.h"

#include <SDL3/SDL.h>

class SdlGamepads {
public:
    SdlGamepads() = default;
    ~SdlGamepads();
    SdlGamepads(const SdlGamepads &) = delete;
    SdlGamepads &operator=(const SdlGamepads &) = delete;

    void refresh(SnesPreviewInput &input);
    void poll(SnesPreviewInput &input) const;

private:
    struct Device {
        SDL_JoystickID id = 0;
        SDL_Gamepad *handle = nullptr;
    };
    std::array<Device, SnesPreviewInput::port_count> devices_{};
};
