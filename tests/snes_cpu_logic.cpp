#include "cpu_65816.h"

#include <iostream>

int main() {
    Cpu65816 cpu{};
    cpu_reset(&cpu);
    cpu.emulation = false;
    cpu.direct_page = 0x100;
    cpu.data_bank = 0x7F;
    cpu.work_ram[0x110] = 0x80;
    cpu.work_ram[0x111] = 0xF0;
    cpu.status = CPU_CARRY;
    cpu.accumulator = 0xFF81;
    cpu_and_accumulator_direct(&cpu, 0x10);
    if (cpu.accumulator != 0xF080 || cpu.status != (CPU_CARRY | CPU_NEGATIVE)) {
        std::cerr << "16-bit AND direct must use the direct page and preserve carry.\n";
        return 1;
    }

    cpu.status = CPU_CARRY | CPU_ACCUMULATOR_8;
    cpu.accumulator = 0xAA7F;
    cpu_and_accumulator_direct(&cpu, 0x10);
    if (cpu.accumulator != 0xAA00 || cpu.status != (CPU_CARRY | CPU_ACCUMULATOR_8 | CPU_ZERO)) {
        std::cerr << "8-bit AND direct must preserve the high byte and set zero.\n";
        return 1;
    }
    return 0;
}
