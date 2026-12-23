#pragma once

typedef enum {
    BOOT_CHECKPOINT,
    BOOT_UNKNOWN_BLOCK,
    BOOT_UNMAPPED_ACCESS,
    BOOT_AUDIO_FAULT,
    BOOT_STEP_LIMIT,
    BOOT_FRAME,
    // Internal to run_blocks() in the generated code; the boot entry points never return it.
    BOOT_CONTINUE,
} BootResult;
