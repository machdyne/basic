// fstore: the LS30's files in its FRAM (fstore.c). The interface and the
// status codes are those of the module filesystem (fs/fs.h), which does
// not fit beside BASIC in 15KB.

#ifndef FSTORE_H
#define FSTORE_H

#include <stdint.h>
#include "../../fs/fs.h"

#define FST_FILES 8                 // directory entries

void fst_mount(void);
int fst_open(const char *name, uint8_t mode);
int fst_read(uint8_t *buf, uint16_t len);
int fst_write(const uint8_t *buf, uint16_t len);
int fst_close(void);
void fst_abort(void);
int fst_delete(const char *name);
int fst_dir(fs_dir_cb cb);
int fst_format(void);

#endif
