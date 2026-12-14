/* Werkzeug's file area for every flash size (layout.h). */

#include <stdio.h>
#include "../layout.h"

int main(void) {
    static const struct { uint8_t code; uint32_t fw, ok, off, size; } t[] = {
        { 0x14, 70000, 1, 512u << 10, 512u << 10 },     /* 1MB */
        { 0x15, 70000, 1, 1u << 20, 1u << 20 },         /* 2MB */
        { 0x16, 70000, 1, 2u << 20, 2u << 20 },         /* 4MB: V3C */
        { 0x17, 70000, 1, 6u << 20, 2u << 20 },         /* 8MB */
        { 0x18, 70000, 1, 14u << 20, 2u << 20 },        /* 16MB */
        { 0x00, 70000, 1, 512u << 10, 512u << 10 },     /* unknown: as 1MB */
        { 0xFF, 70000, 1, 512u << 10, 512u << 10 },
        { 0x14, 600000, 0, 0, 0 },      /* firmware into the area: no files */
        { 0x16, 600000, 1, 2u << 20, 2u << 20 },
    };
    int bad = 0;
    for (unsigned i = 0; i < sizeof(t) / sizeof(t[0]); i++) {
        uint32_t off = 0, size = 0;
        int ok = wz_layout(t[i].code, t[i].fw, &off, &size);
        if (ok != (int)t[i].ok || (ok && (off != t[i].off || size != t[i].size))) {
            printf("FAIL code %02x firmware %u: %d %u %u\n", t[i].code, t[i].fw, ok, off, size);
            bad++;
        }
    }

    /* the Toolbelt layout: 128KB to 1MB (WZ_FLASH_1MB: to 256KB) */
    static const struct { uint8_t code; uint32_t fw, ok; } tb[] = {
        { 0x16, 72000, 1 },             /* 4MB */
        { 0x14, 72000, 1 },             /* 1MB */
        { 0x00, 72000, 1 },             /* unknown: as 1MB */
        { 0x16, 131072, 1 },            /* the firmware up to the area */
        { 0x16, 131073, 0 },            /* into it: no files */
    };
    for (unsigned i = 0; i < sizeof(tb) / sizeof(tb[0]); i++) {
        uint32_t off = 0, size = 0;
        int ok = wz_layout_toolbelt(tb[i].code, tb[i].fw, &off, &size);
        if (ok != (int)tb[i].ok || (ok && (off != (128u << 10) || off + size != WZ_TB_FILES_END ||
                                           off % 4096 || size % 4096))) {
            printf("FAIL toolbelt code %02x firmware %u: %d %u %u\n", tb[i].code, tb[i].fw, ok, off, size);
            bad++;
        }
    }

    /* Toolbelt's boot2 (jumps to 0x103E0000 or 0x100E0000), the SDK's (0x10000100) */
    uint8_t b2[256] = { 0 };
    const uint32_t w[] = { 0x10000100u, 0x103E0000u, 0x100E0000u };
    for (int k = 0; k < 3; k++) {
        b2[248] = (uint8_t)w[k]; b2[249] = (uint8_t)(w[k] >> 8);
        b2[250] = (uint8_t)(w[k] >> 16); b2[251] = (uint8_t)(w[k] >> 24);
        if (wz_toolbelt_present(b2) != (k > 0)) { printf("FAIL boot2 %08x\n", w[k]); bad++; }
    }
    puts(bad ? "FAILED" : "layout ok");
    return bad != 0;
}
