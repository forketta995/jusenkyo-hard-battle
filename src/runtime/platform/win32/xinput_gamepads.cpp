#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <xinput.h>

#include "xinput_gamepads.h"

namespace {

uint16_t snes_buttons(const XINPUT_GAMEPAD &pad) {
    constexpr struct {
        WORD native;
        uint16_t snes;
    } bindings[] = {
        {XINPUT_GAMEPAD_A, JOYPAD_B}, {XINPUT_GAMEPAD_B, JOYPAD_A},
        {XINPUT_GAMEPAD_X, JOYPAD_Y}, {XINPUT_GAMEPAD_Y, JOYPAD_X},
        {XINPUT_GAMEPAD_LEFT_SHOULDER, JOYPAD_L},
        {XINPUT_GAMEPAD_RIGHT_SHOULDER, JOYPAD_R},
        {XINPUT_GAMEPAD_START, JOYPAD_START}, {XINPUT_GAMEPAD_BACK, JOYPAD_SELECT},
        {XINPUT_GAMEPAD_DPAD_UP, JOYPAD_UP}, {XINPUT_GAMEPAD_DPAD_DOWN, JOYPAD_DOWN},
        {XINPUT_GAMEPAD_DPAD_LEFT, JOYPAD_LEFT}, {XINPUT_GAMEPAD_DPAD_RIGHT, JOYPAD_RIGHT},
    };
    uint16_t mask = 0;
    for (const auto &binding : bindings) {
        if (pad.wButtons & binding.native) {
            mask |= binding.snes;
        }
    }
    constexpr SHORT threshold = 16000;
    if (pad.sThumbLX > threshold) mask |= JOYPAD_RIGHT;
    if (pad.sThumbLX < -threshold) mask |= JOYPAD_LEFT;
    if (pad.sThumbLY > threshold) mask |= JOYPAD_UP;
    if (pad.sThumbLY < -threshold) mask |= JOYPAD_DOWN;
    return mask;
}

} // namespace

void poll_xinput_gamepads(SnesPreviewInput &input) {
    std::array<XINPUT_STATE, XUSER_MAX_COUNT> states{};
    std::array<bool, XUSER_MAX_COUNT> present{};
    for (DWORD id = 0; id < XUSER_MAX_COUNT; ++id) {
        present[id] = XInputGetState(id, &states[id]) == ERROR_SUCCESS;
        if (!present[id]) {
            input.disconnect(id);
        }
    }
    for (DWORD id = 0; id < XUSER_MAX_COUNT; ++id) {
        if (present[id] && input.connect(id)) {
            input.gamepad(id, snes_buttons(states[id].Gamepad));
        }
    }
}
