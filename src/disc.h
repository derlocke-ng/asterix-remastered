#ifndef AO_DISC_H
#define AO_DISC_H

#include "common.h"

/* In-memory members of a PC CD. No mounting, installer or temporary files. */
typedef struct {
    u8 *epf, *win;
    size_t epfSize, winSize;
} DiscFiles;

/* Supply zero-initialized entries with upper-case basenames or extensions.
 * Missing members stay NULL. The caller owns any returned buffers. */
typedef struct {
    const char *name;
    u8 *data;
    size_t size;
} ZipMember;
bool zip_read(FILE *fp, long len, ZipMember *members, size_t count);

/* Accept a PC game ZIP, flat ISO-9660 image or the reissue's data1.cab.
 * The caller owns both buffers on success. */
bool disc_read(DiscFiles *files, const char *path);

typedef enum { CART_NONE, CART_BAD_ZIP, CART_WRONG_GAME, CART_UNSUPPORTED, CART_OBELIX } CartridgeKind;
/* Only CART_OBELIX returns an owned buffer in cart->data. */
CartridgeKind cartridge_read(const char *path, ZipMember *cart);

#endif
