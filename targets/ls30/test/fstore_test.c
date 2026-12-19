// fstore_test: the LS30's file store (targets/ls30/fstore.c) on a
// computer, against a model of what the files should hold.
//
// Random sequences of writes (FS_WRITE, in pieces), appends, deletes and
// reads. Every operation is also run again from the state before it with
// the power cut before each of its FRAM writes in turn; after each cut
// the store is mounted (start-up; a third of these start-ups are cut
// short too) and every file must be as it was before
// the operation, or as the operation leaves it (FS_WRITE: the old file or
// the new one, or none if the old one was dropped for room; FS_APPEND: the
// old file and some of the writes, whole). Then the operation runs to the
// end and the sequence goes on. The end of the firmware also moves, as
// with a firmware update: files it reaches into are dropped, the others
// stay.
//
// make fstore_test (in the repository's top directory)

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fstore_host.h"
#include "../fstore.h"

uint8_t host_mem[65536];
uint16_t host_lo;
long host_cut = -1, host_stores;
jmp_buf host_cut_env;

static long checks, failures;
#define CHECK(c, ...) do { checks++; if (!(c)) { failures++; \
    if (failures < 20) { printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)

// ---- the model ---------------------------------------------------------------

#define NAMES 9
static const char *names[NAMES] = {
    "BOOT.BAS", "A.BAS", "LOG.TXT", "B.BAS", "C.DAT", "D.DAT", "E.DAT", "F.DAT", "LONGNAME.TXT"
};

typedef struct {
    int exists;
    uint16_t len;
    uint8_t d[4096];
} mfile_t;

static mfile_t model[NAMES];

// ---- the store as seen through its interface ------------------------------

static int dir_count;
static char dir_names[16][14];

static void dir_cb(const char *n, void *ctx) {
    (void)ctx;
    if (dir_count < 16) snprintf(dir_names[dir_count], 14, "%s", n);
    dir_count++;
}

// the store's content of a file: its length, or -1 if there is none
static int read_file(const char *n, uint8_t *buf, int max) {
    if (fst_open(n, FS_READ) != FS_OK) return -1;
    int len = 0, r;
    uint8_t piece[37];
    while ((r = fst_read(piece, sizeof(piece))) > 0) {
        if (len + r <= max) memcpy(buf + len, piece, r);
        len += r;
    }
    fst_close();
    return len;
}

// every file in the directory once, and none other than the model's names
static void check_dir(const char *when) {
    dir_count = 0;
    fst_dir(dir_cb);
    CHECK(dir_count <= FST_FILES - 1, "%s: %d files", when, dir_count);
    for (int i = 0; i < dir_count && i < 16; i++) {
        int known = 0;
        for (int k = 0; k < NAMES; k++) known |= !strcmp(dir_names[i], names[k]);
        CHECK(known, "%s: unknown file %s", when, dir_names[i]);
        for (int k = 0; k < i; k++)
            CHECK(strcmp(dir_names[i], dir_names[k]), "%s: %s twice", when, dir_names[i]);
    }
}

static int matches(int i, const uint8_t *d, int len) {
    static uint8_t buf[8192];
    int n = read_file(names[i], buf, sizeof(buf));
    if (n < 0) return d == NULL;
    return d && n == len && !memcmp(buf, d, len);
}

// every file as the model says
static void check_all(const char *when) {
    check_dir(when);
    for (int i = 0; i < NAMES; i++) {
        if (model[i].exists)
            CHECK(matches(i, model[i].d, model[i].len), "%s: %s differs", when, names[i]);
        else
            CHECK(matches(i, NULL, 0), "%s: %s exists", when, names[i]);
    }
}

// ---- operations ---------------------------------------------------------------

typedef struct {
    int kind;           // 0 write, 1 append, 2 delete
    int file;
    int len, piece;
    uint8_t d[4096];
} op_t;

// runs op; the result of the open, of the writes and of the close (FS_OK
// if all went well)
static int opened;          // the last run opened its file

static int run(const op_t *op, int *written) {
    const char *n = names[op->file];
    *written = 0;
    opened = 0;
    if (op->kind == 2) return fst_delete(n);
    int r = fst_open(n, op->kind == 0 ? FS_WRITE : FS_APPEND);
    if (r != FS_OK) return r;
    opened = 1;
    for (int at = 0; at < op->len; at += op->piece) {
        int k = op->len - at < op->piece ? op->len - at : op->piece;
        r = fst_write(op->d + at, (uint16_t)k);
        if (r != FS_OK) {
            if (op->kind == 0) fst_abort();
            else fst_close();
            return r;
        }
        *written = at + k;
    }
    return fst_close();
}

// what the model holds after op ran to the end with result r
static void apply(const op_t *op, int r, int written) {
    mfile_t *m = &model[op->file];
    if (op->kind == 2) {
        if (r == FS_OK) m->exists = 0;
    } else if (op->kind == 0) {
        if (r == FS_OK) {
            m->exists = 1;
            m->len = op->len;
            memcpy(m->d, op->d, op->len);
        } else if (r == FS_ERR_FULL) {
            // the old file may have been dropped for room: the store says
            m->exists = matches(op->file, m->d, m->len) && m->exists;
        }
    } else if (opened) {
        // APPEND: every write kept, also when a later one did not fit
        if (!m->exists) m->len = 0;
        m->exists = 1;
        memcpy(m->d + m->len, op->d, written);
        m->len += written;
    } else if (r != FS_ERR_DIR_FULL && r != FS_ERR_FULL) {
        CHECK(0, "append %s: %d", names[op->file], r);
    }
}

// after a cut during op: the file is as before, or as op leaves it
static void check_cut(const op_t *op, long cut) {
    char when[64];
    snprintf(when, sizeof(when), "cut %ld in %s %s", cut,
             op->kind == 0 ? "write" : op->kind == 1 ? "append" : "delete", names[op->file]);
    check_dir(when);
    for (int i = 0; i < NAMES; i++) {
        mfile_t *m = &model[i];
        const uint8_t *before = m->exists ? m->d : NULL;
        if (i != op->file) {
            CHECK(matches(i, before, m->len), "%s: %s changed", when, names[i]);
            continue;
        }
        int ok = matches(i, before, m->len);
        if (op->kind == 0) {
            ok |= matches(i, op->d, op->len);
            ok |= matches(i, NULL, 0);          // dropped for room
        } else if (op->kind == 1) {
            static uint8_t buf[8192];
            int base = m->exists ? m->len : 0;
            if (!m->exists) ok |= matches(i, NULL, 0);
            for (int w = 0; !ok; w += op->piece) {     // whole writes, up to all
                int k = w < op->len ? w : op->len;
                memcpy(buf, m->d, base);
                memcpy(buf + base, op->d, k);
                ok |= matches(i, buf, base + k);
                if (w >= op->len) break;
            }
        } else {
            ok |= matches(i, NULL, 0);
        }
        CHECK(ok, "%s: %s is neither before nor after", when, names[i]);
    }
}

// ---- the sequences ---------------------------------------------------------------

static uint8_t snap_mem[65536];

static void random_op(op_t *op, int area) {
    int x = rand() % 10;
    op->kind = x < 5 ? 0 : x < 8 ? 1 : 2;
    op->file = rand() % NAMES;
    // mostly small, sometimes half the area or more
    int max = rand() % 5 ? 120 : area * 2 / 3 + 40;
    op->len = rand() % (max + 1);
    op->piece = 1 + rand() % 40;
    if (op->len > (int)sizeof(op->d)) op->len = sizeof(op->d);
    for (int k = 0; k < op->len; k++) op->d[k] = (uint8_t)rand();
}

static long cuts;

static void sequence(unsigned seed, int steps, int area, int every_cut) {
    srand(seed);
    memset(host_mem, 0xFF, sizeof(host_mem));      // a mass-erased chip
    memset(model, 0, sizeof(model));
    host_lo = 0xFF80 - area;
    fst_mount();
    check_all("blank");
    static op_t op;
    for (int s = 0; s < steps; s++) {
        random_op(&op, area);
        memcpy(snap_mem, host_mem, sizeof(host_mem));
        long before = host_stores;
        int written;
        int r = run(&op, &written);
        long n = host_stores - before;
        // the same operation, cut before each of its stores (or a sample)
        for (volatile long c = 0; c < n; c += every_cut ? 1 : 1 + n / 25) {
            memcpy(host_mem, snap_mem, sizeof(host_mem));
            fst_mount();
            host_cut = c;
            if (!setjmp(host_cut_env)) {
                int w;
                run(&op, &w);
            }
            // the next start-up, itself cut short now and then (while it
            // finishes a move or packs the files), then the one after
            host_cut = rand() % 3 ? -1 : rand() % 60;
            if (!setjmp(host_cut_env)) fst_mount();
            host_cut = -1;
            fst_mount();
            check_cut(&op, c);
            cuts++;
        }
        // and the run to the end, from the same state
        memcpy(host_mem, snap_mem, sizeof(host_mem));
        fst_mount();
        int r2 = run(&op, &written);
        CHECK(r2 == r, "rerun: %d, then %d", r, r2);
        apply(&op, r2, written);
        fst_mount();
        check_all("after");
        // now and then a firmware update moves the end of the firmware
        if (rand() % 40 == 0) {
            host_lo += rand() % 200;
            if (host_lo > 0xFF80 - 64) host_lo = 0xFF80 - 64;
            fst_mount();
            // files the firmware reaches into are gone: the store says which
            for (int i = 0; i < NAMES; i++)
                if (model[i].exists && !matches(i, model[i].d, model[i].len))
                    model[i].exists = 0;
            check_all("update");
        }
        if (rand() % 60 == 0) {
            fst_format();
            memset(model, 0, sizeof(model));
            check_all("format");
        }
    }
}

int main(int argc, char **argv) {
    int quick = argc > 1 && !strcmp(argv[1], "quick");
    // the plain cases first
    memset(host_mem, 0xFF, sizeof(host_mem));
    host_lo = 0xFF80 - 1024;
    fst_mount();
    CHECK(host_mem[0x1804] == 'F' && host_mem[0x1805] == 'S', "a blank store formats itself");
    CHECK(fst_open("X.BAS", FS_READ) == FS_ERR_NOT_FOUND, "not found");
    CHECK(fst_write((const uint8_t *)"x", 1) == FS_ERR_NOT_OPEN, "not open");
    CHECK(fst_open("A.BAS", FS_WRITE) == FS_OK, "open");
    CHECK(fst_open("B.BAS", FS_READ) == FS_ERR_BUSY, "busy");
    CHECK(fst_write((const uint8_t *)"10 PRINT 1\n", 11) == FS_OK, "write");
    CHECK(fst_close() == FS_OK, "close");
    uint8_t b[64];
    CHECK(read_file("A.BAS", b, sizeof(b)) == 11 && !memcmp(b, "10 PRINT 1\n", 11), "read back");
    for (int i = 0; i < 6; i++) {
        char n[13];
        snprintf(n, sizeof(n), "F%c.DAT", '0' + i);
        CHECK(fst_open(n, FS_WRITE) == FS_OK && fst_close() == FS_OK, "file %d", i);
    }
    CHECK(fst_open("G.DAT", FS_WRITE) == FS_ERR_DIR_FULL, "seven files at most");
    CHECK(fst_open("A.BAS", FS_WRITE) == FS_OK && fst_close() == FS_OK, "but each can be replaced");
    CHECK(fst_open("A.BAS", FS_APPEND) == FS_OK && fst_write((const uint8_t *)"1", 1) == FS_OK &&
          fst_close() == FS_OK, "and appended to");
    CHECK(fst_delete("NONE") == FS_ERR_NOT_FOUND, "delete: not found");
    // a file as large as the area: the old one goes to make room
    fst_format();
    static uint8_t big[1100];
    memset(big, 'x', sizeof(big));
    CHECK(fst_open("BIG", FS_WRITE) == FS_OK && fst_write(big, 1000) == FS_OK &&
          fst_close() == FS_OK, "a big file");
    CHECK(fst_open("BIG", FS_WRITE) == FS_OK && fst_write(big, 1000) == FS_OK &&
          fst_close() == FS_OK, "replaced, though both do not fit");
    CHECK(fst_open("BIG", FS_WRITE) == FS_OK && fst_write(big, 1025) == FS_ERR_FULL,
          "more than the area");
    fst_abort();

    // random sequences with cuts
    int n = quick ? 6 : 40;
    for (int s = 0; s < n; s++)
        sequence(1000 + s, quick ? 40 : 80, s % 3 == 0 ? 600 : s % 3 == 1 ? 1100 : 2048, s < 4);

    printf("fstore_test: %ld checks, %ld cuts, %ld failures\n", checks, cuts, failures);
    return failures ? 1 : 0;
}
