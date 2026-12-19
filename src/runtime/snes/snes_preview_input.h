#pragma once

#include "cpu_65816.h"

#include <array>
#include <cstddef>
#include <optional>

struct SnesInputBinding {
    std::size_t port = 0;
    uint16_t mask = 0;
};

// Host devices keep their assigned port until disconnected. Keyboard, gamepad
// and scripted input are independent, so releasing one source leaves the others.
class SnesPreviewInput {
public:
    static constexpr std::size_t port_count = 2;
    using DeviceId = uint32_t;

    bool connect(DeviceId device) {
        if (find(device)) {
            return true;
        }
        for (auto &port : ports_) {
            if (!port.device) {
                port.device = device;
                return true;
            }
        }
        return false;
    }

    void disconnect(DeviceId device) {
        if (auto *port = find(device)) {
            port->device.reset();
            port->gamepad = 0;
        }
    }

    bool connected(DeviceId device) const {
        for (const auto &port : ports_) {
            if (port.device == device) {
                return true;
            }
        }
        return false;
    }

    void gamepad(DeviceId device, uint16_t mask) {
        if (auto *port = find(device)) {
            port->gamepad = mask;
        }
    }

    void keyboard(SnesInputBinding binding, bool pressed) {
        auto &mask = ports_[binding.port].keyboard;
        if (pressed) {
            mask |= binding.mask;
        } else {
            mask &= static_cast<uint16_t>(~binding.mask);
        }
    }

    void script(std::size_t port, uint16_t mask) {
        ports_[port].script = mask;
    }

    void clear_keyboard() {
        for (auto &port : ports_) {
            port.keyboard = 0;
        }
    }

    void clear_gamepads() {
        for (auto &port : ports_) {
            port.gamepad = 0;
        }
    }

    void reset() {
        for (auto &port : ports_) {
            port.keyboard = 0;
            port.gamepad = 0;
            port.script = 0;
        }
    }

    void apply(Cpu65816 &cpu) const {
        for (std::size_t index = 0; index < port_count; ++index) {
            const auto &port = ports_[index];
            cpu.joypad_input[index] = port.keyboard | port.gamepad | port.script;
        }
    }

private:
    struct Port {
        std::optional<DeviceId> device;
        uint16_t keyboard = 0;
        uint16_t gamepad = 0;
        uint16_t script = 0;
    };

    Port *find(DeviceId device) {
        for (auto &port : ports_) {
            if (port.device == device) {
                return &port;
            }
        }
        return nullptr;
    }

    std::array<Port, port_count> ports_{};
};
