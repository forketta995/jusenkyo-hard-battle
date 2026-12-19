#include "sdl_gamepads.h"

namespace {

uint16_t snes_buttons(SDL_Gamepad *pad) {
    constexpr struct {
        SDL_GamepadButton native;
        uint16_t snes;
    } bindings[] = {
        {SDL_GAMEPAD_BUTTON_START, JOYPAD_START},
        {SDL_GAMEPAD_BUTTON_BACK, JOYPAD_SELECT},
        {SDL_GAMEPAD_BUTTON_DPAD_UP, JOYPAD_UP},
        {SDL_GAMEPAD_BUTTON_DPAD_DOWN, JOYPAD_DOWN},
        {SDL_GAMEPAD_BUTTON_DPAD_LEFT, JOYPAD_LEFT},
        {SDL_GAMEPAD_BUTTON_DPAD_RIGHT, JOYPAD_RIGHT},
        {SDL_GAMEPAD_BUTTON_SOUTH, JOYPAD_B}, {SDL_GAMEPAD_BUTTON_EAST, JOYPAD_A},
        {SDL_GAMEPAD_BUTTON_WEST, JOYPAD_Y}, {SDL_GAMEPAD_BUTTON_NORTH, JOYPAD_X},
        {SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, JOYPAD_L},
        {SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, JOYPAD_R},
    };
    uint16_t mask = 0;
    for (const auto &binding : bindings) {
        if (SDL_GetGamepadButton(pad, binding.native)) {
            mask |= binding.snes;
        }
    }
    constexpr Sint16 threshold = 16000;
    const auto x = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX);
    const auto y = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY);
    if (x > threshold) mask |= JOYPAD_RIGHT;
    if (x < -threshold) mask |= JOYPAD_LEFT;
    if (y < -threshold) mask |= JOYPAD_UP;
    if (y > threshold) mask |= JOYPAD_DOWN;
    return mask;
}

} // namespace

SdlGamepads::~SdlGamepads() {
    for (auto &device : devices_) {
        if (device.handle) {
            SDL_CloseGamepad(device.handle);
        }
    }
}

void SdlGamepads::refresh(SnesPreviewInput &input) {
    for (auto &device : devices_) {
        if (device.handle && !SDL_GamepadConnected(device.handle)) {
            input.disconnect(device.id);
            SDL_CloseGamepad(device.handle);
            device = {};
        }
    }
    int count = 0;
    auto *ids = SDL_GetGamepads(&count);
    if (!ids) {
        return;
    }
    for (int index = 0; index < count; ++index) {
        const auto id = ids[index];
        if (input.connected(id)) {
            continue;
        }
        for (auto &device : devices_) {
            if (!device.handle) {
                if (auto *handle = SDL_OpenGamepad(id)) {
                    if (input.connect(id)) {
                        device = {id, handle};
                    } else {
                        SDL_CloseGamepad(handle);
                    }
                }
                break;
            }
        }
    }
    SDL_free(ids);
}

void SdlGamepads::poll(SnesPreviewInput &input) const {
    for (const auto &device : devices_) {
        if (device.handle) {
            input.gamepad(device.id, snes_buttons(device.handle));
        }
    }
}
