/*
 * Where Werkzeug keeps its files. Kept free of the Pico SDK so the test
 * suite can check it (test/layout_test.c).
 *
 * The Toolbelt layout (the default build, WZ_TOOLBELT): the files sit in
 * the flash right after the firmware, from WZ_TB_FILES_OFF to
 * WZ_TB_FILES_END, inside the area where Werkzeug Toolbelt
 * (machdyne/werkzeug firmware/toolbelt) runs its apps, and the firmware
 * declares them (bi_block_device), so Toolbelt keeps them while other apps
 * run. The same image works without Toolbelt.
 *
 *   default                 896KB at 128KB: Toolbelt on 4MB boards (V3C),
 *                           whose apps get the first 1MB
 *   WZ_FLASH_1MB            128KB at 128KB: Toolbelt on 1MB boards too
 *                           (their apps get the first 256KB)
 *
 * The upper-half layout (the build with WZ_TOOLBELT off, and every build
 * before Toolbelt): the upper half of the flash, at most WZ_FILES_MAX, at
 * its end. Under Toolbelt that is where its drive is, so Toolbelt refuses
 * such a build. A Toolbelt build without Toolbelt on the board still
 * finds files kept there by an earlier build (wz_layout below):
 *
 *   1MB (earlier Werkzeug)   512KB of files at 512KB
 *   2MB                      1MB at 1MB
 *   4MB (Werkzeug V3C)       2MB at 2MB
 *   8MB or more              2MB at the last 2MB
 *
 * An unknown JEDEC capacity code counts as 1MB, the smallest. If the
 * firmware reaches into the file area, there are no files rather than a
 * damaged firmware.
 */

#ifndef WZ_LAYOUT_H
#define WZ_LAYOUT_H

#include <stdint.h>

#define WZ_FILES_MAX (2u << 20)

#define WZ_TB_FILES_OFF (128u << 10)
#ifndef WZ_TB_FILES_END
#ifdef WZ_FLASH_1MB
#define WZ_TB_FILES_END (256u << 10)
#else
#define WZ_TB_FILES_END (1u << 20)
#endif
#endif
#define WZ_TB_FILES_SIZE (WZ_TB_FILES_END - WZ_TB_FILES_OFF)

static inline uint32_t wz_flash_size(uint8_t code) {
    return code >= 20 && code <= 24 ? 1u << code : 1u << 20;
}

/* the upper-half layout: 1 and the files' offset and size, or 0: no room */
static inline int wz_layout(uint8_t code, uint32_t fw_end,
                            uint32_t *offset, uint32_t *size) {
    uint32_t flash = wz_flash_size(code);
    uint32_t files = flash / 2;
    if (files > WZ_FILES_MAX) files = WZ_FILES_MAX;
    if (fw_end > flash - files) return 0;
    *offset = flash - files;
    *size = files;
    return 1;
}

/* the Toolbelt layout: 1 and the files' offset and size, or 0: no room
 * (the firmware reaches into the area, or the flash is too small) */
static inline int wz_layout_toolbelt(uint8_t code, uint32_t fw_end,
                                     uint32_t *offset, uint32_t *size) {
    if (fw_end > WZ_TB_FILES_OFF || wz_flash_size(code) < WZ_TB_FILES_END) return 0;
    *offset = WZ_TB_FILES_OFF;
    *size = WZ_TB_FILES_SIZE;
    return 1;
}

/* 1 if Werkzeug Toolbelt started this firmware: its flash set-up code
 * (the first 256 bytes of the flash, boot2) jumps to Toolbelt at the top
 * of the flash (0x3E0000 on 4MB boards, 0x0E0000 on 1MB boards) instead
 * of to the firmware (0x100) */
static inline int wz_toolbelt_present(const uint8_t *boot2) {
    for (int i = 0; i + 4 <= 256; i += 4) {
        uint32_t w = boot2[i] | boot2[i + 1] << 8 | boot2[i + 2] << 16 |
                     (uint32_t)boot2[i + 3] << 24;
        if (w == 0x103E0000u || w == 0x100E0000u) return 1;
    }
    return 0;
}

#endif
