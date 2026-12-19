// fstore: the LS30's files in its FRAM.
//
// FRAM is written a byte or a word at a time, at once, with no erase, so
// files are simply bytes in the main FRAM between the end of the firmware
// (__storage, from the linker) and the vectors (0xFF80), packed at the
// top, with a directory in the information FRAM:
//
//   0x1804  'F' 'S': formatted (a blank module formats itself)
//   0x1806  the move journal (below)
//   0x1810  8 entries of 20 bytes: name (13, zero-padded, so always
//           zero-terminated), the address and length of the file, its
//           generation (0: free). At most 7 files: one entry is always
//           free for a file being replaced.
//
// Addresses are absolute and files sit at the top, so the space a
// firmware leaves may change from one build to the next: an update only
// touches files if the new firmware reaches into them, and those are then
// dropped at start-up.
//
// One file is open at a time, written at the bottom of the free space.
// FS_WRITE: when it is closed its entry is written, with a generation
// above every other (only then does it replace a file of the same name,
// whose entry is freed after). If the space runs out while it is written,
// the file it replaces is dropped first, to make room. FS_APPEND: the file
// is copied to the bottom of the free space (the copy replaces it) and
// grows there, its length written after every write, so that every write
// is kept, as in the module filesystem. At close, and at start-up, the
// files are packed at the top again.
//
// Power cuts: a word written to FRAM is taken as written or not. At start-
// up, of two entries with one name the newer stays (a cut between writing
// one and freeing the other), and a move cut short is finished: moves are
// journalled, copying from the top down in pieces no larger than the
// distance moved, with the progress kept after every piece. Every write to
// FRAM is a STORE, in order (test/fstore_test.c cuts the power before each).

#include <stdint.h>
#include "fstore.h"

#ifdef FST_HOST
#include "fstore_host.h"            // the test's memory, LO and cuts
#define wp_off()
#define wp_on()
#else
#include "fr2433.h"
extern uint8_t __storage[];         // the linker script: end of the firmware
#define LO          ((uint16_t)__storage)
#define MEM(a)      (*(uint8_t *)(a))
#define FRAM(a)     ((void *)(a))
#define STORE(lv, v) do { (lv) = (v); barrier(); } while (0)
#define barrier()   __asm__ volatile ("" ::: "memory")
static void wp_off(void) { barrier(); SYSCFG0 = FRWPPW; barrier(); }
static void wp_on(void) { barrier(); SYSCFG0 = FRWPPW | PFWP | DFWP; barrier(); }
#endif

#define HI          0xFF80u

typedef struct {
    uint8_t active, slot;           // a move in progress: which entry
    uint16_t src, dst, len, done;   // dst > src; done: bytes moved (the top ones)
} journal_t;

typedef struct {
    char name[14];
    uint16_t addr, len, gen;
} entry_t;

#define INFO    ((uint8_t *)FRAM(0x1800))
#define J       ((journal_t *)FRAM(0x1806))
#define DIR     ((entry_t *)FRAM(0x1810))
#define END     (DIR + FST_FILES)

static uint8_t mode;
static entry_t *cur, *old;          // the open file's entry; the one replaced
static uint16_t pos, wlen, lim, gen_top;
static char wname[14];

static uint8_t same_name(const entry_t *e, const char *n) {
    uint8_t k = 0;
    while (e->name[k] == n[k] && n[k]) k++;
    return e->name[k] == n[k];
}

// the entry of a file (NULL if none); with n NULL, a free entry; *nfree:
// how many entries are free
static entry_t *find(const char *n, uint8_t *nfree) {
    entry_t *r = 0;
    uint8_t f = 0;
    for (entry_t *e = DIR; e < END; e++) {
        if (!e->gen) {
            f++;
            if (!n) r = e;
        } else if (n && same_name(e, n)) {
            r = e;
        }
    }
    if (nfree) *nfree = f;
    return r;
}

// the lowest file's address: where the free space ends
static uint16_t used_lo(void) {
    uint16_t m = HI;
    for (entry_t *e = DIR; e < END; e++)
        if (e->gen && e->addr < m) m = e->addr;
    return m;
}

// ---- moves (up: the files are packed at the top) -------------------------------

static void move_finish(void) {
    uint16_t piece = J->dst - J->src;
    if (piece > 32) piece = 32;
    while (J->done < J->len) {
        uint16_t n = J->len - J->done;
        if (n > piece) n = piece;
        uint16_t s = J->src + J->len - J->done, d = J->dst + J->len - J->done;
        while (n--) STORE(MEM(--d), MEM(--s));
        STORE(J->done, J->len - (s - J->src));
    }
    STORE(DIR[J->slot].addr, J->dst);
    STORE(J->active, 0);
}

// Files to the top of the area, in order, with no gaps.
static void pack(void) {
    uint16_t top = HI;
    uint8_t done = 0;
    for (;;) {
        entry_t *b = 0;
        uint8_t bi = 0, i = 0;
        for (entry_t *e = DIR; e < END; e++, i++)
            if (e->gen && !(done & (1 << i)) && (!b || e->addr > b->addr)) {
                b = e;
                bi = i;
            }
        if (!b) break;
        done |= 1 << bi;
        top -= b->len;
        if (b->addr != top) {
            STORE(J->slot, bi);
            STORE(J->src, b->addr);
            STORE(J->dst, top);
            STORE(J->len, b->len);
            STORE(J->done, 0);
            STORE(J->active, 1);
            move_finish();
        }
    }
}

// ---- the directory ------------------------------------------------------------

static void entry_write(entry_t *e, const char *n, uint16_t addr, uint16_t len) {
    uint8_t k = 0;
    for (; k < 13 && n[k]; k++) STORE(e->name[k], n[k]);
    for (; k < 14; k++) STORE(e->name[k], 0);
    STORE(e->addr, addr);
    STORE(e->len, len);
    STORE(e->gen, ++gen_top);       // last: the entry now counts
}

static void format_raw(void) {
    STORE(INFO[4], 0);
    STORE(J->active, 0);
    for (entry_t *e = DIR; e < END; e++) STORE(e->gen, 0);
    gen_top = 0;
    STORE(INFO[5], 'S');
    STORE(INFO[4], 'F');
}

void fst_mount(void) {
    mode = 0;
    gen_top = 0;
    wp_off();
    if (INFO[4] != 'F' || INFO[5] != 'S') format_raw();
    if (J->active) {
        if (J->active == 1 && J->slot < FST_FILES && J->dst > J->src &&
            J->src >= LO && J->dst <= HI && J->len <= HI - J->dst) move_finish();
        else STORE(J->active, 0);
    }
    for (entry_t *e = DIR; e < END; e++) {
        if (!e->gen) continue;
        // a file the firmware now reaches into, or out of place
        if (e->addr < LO || e->addr > HI || e->len > HI - e->addr) STORE(e->gen, 0);
        for (entry_t *k = DIR; k < e && e->gen; k++) {
            if (!k->gen || !same_name(k, e->name)) continue;
            // two of one name: the newer stays
            if (k->gen < e->gen) STORE(k->gen, 0);
            else STORE(e->gen, 0);
        }
        if (e->gen > gen_top) gen_top = e->gen;
    }
    pack();                         // a file left low by a cut, or by APPEND
    wp_on();
}

int fst_format(void) {
    mode = 0;
    wp_off();
    format_raw();
    wp_on();
    return FS_OK;
}

// ---- files --------------------------------------------------------------------

int fst_open(const char *name, uint8_t m) {
    if (mode) return FS_ERR_BUSY;
    uint8_t nfree;
    entry_t *s = find(name, &nfree);
    if (m == FS_READ) {
        if (!s) return FS_ERR_NOT_FOUND;
        cur = s;
        pos = 0;
        mode = m;
        return FS_OK;
    }
    // a new entry: for a new file, or for the copy that replaces one. A new
    // file leaves one entry free, so that any file can always be replaced.
    entry_t *f = nfree > (s ? 0 : 1) ? find(0, 0) : 0;
    if (!f) return FS_ERR_DIR_FULL;
    int r = FS_OK;
    wp_off();
    pack();
    lim = used_lo();
    if (m == FS_WRITE) {
        uint8_t k = 0;
        for (; k < 13 && name[k]; k++) wname[k] = name[k];
        wname[k] = 0;
        old = s;
        wlen = 0;
    } else if (!s) {
        entry_write(f, name, LO, 0);
        cur = f;
    } else if (s->len > lim - LO) {
        r = FS_ERR_FULL;
    } else {
        // APPEND: copied to the bottom of the free space, where it can grow
        for (uint16_t k = 0; k < s->len; k++) STORE(MEM(LO + k), MEM(s->addr + k));
        entry_write(f, s->name, LO, s->len);
        STORE(s->gen, 0);
        cur = f;
    }
    wp_on();
    if (r == FS_OK) mode = m;
    return r;
}

int fst_read(uint8_t *buf, uint16_t len) {
    if (mode != FS_READ) return FS_ERR_NOT_OPEN;
    uint16_t left = cur->len - pos;
    if (len > left) len = left;
    for (uint16_t k = 0; k < len; k++) buf[k] = MEM(cur->addr + pos + k);
    pos += len;
    return len;
}

// Both modes write at the bottom of the free space, below the lowest other
// file (lim). APPEND keeps every write at once: its length (one word) is
// written after the bytes.
int fst_write(const uint8_t *buf, uint16_t len) {
    if (mode != FS_WRITE && mode != FS_APPEND) return FS_ERR_NOT_OPEN;
    uint16_t at = mode == FS_WRITE ? LO + wlen : cur->addr + cur->len;
    wp_off();
    if (len > lim - at && mode == FS_WRITE && old) {
        // out of room: the file being replaced goes first
        STORE(old->gen, 0);
        old = 0;
        pack();
        lim = used_lo();
    }
    int r = FS_ERR_FULL;
    if (len <= lim - at) {
        for (uint16_t k = 0; k < len; k++) STORE(MEM(at + k), buf[k]);
        if (mode == FS_WRITE) wlen += len;
        else STORE(cur->len, cur->len + len);
        r = FS_OK;
    }
    wp_on();
    return r;
}

int fst_close(void) {
    if (!mode) return FS_ERR_NOT_OPEN;
    wp_off();
    if (mode == FS_WRITE) {
        entry_write(find(0, 0), wname, LO, wlen);
        if (old) STORE(old->gen, 0);
    }
    pack();
    wp_on();
    mode = 0;
    return FS_OK;
}

void fst_abort(void) {
    mode = 0;                       // a file being written is dropped
}

int fst_delete(const char *name) {
    if (mode) return FS_ERR_BUSY;
    entry_t *s = find(name, 0);
    if (!s) return FS_ERR_NOT_FOUND;
    wp_off();
    STORE(s->gen, 0);
    wp_on();
    return FS_OK;
}

int fst_dir(fs_dir_cb cb) {
    for (entry_t *e = DIR; e < END; e++)
        if (e->gen) cb(e->name, 0);
    return FS_OK;
}
