#ifndef AO_LBM_H
#define AO_LBM_H

#include "common.h"

/* IFF ILBM / PBM (DeluxePaint) full-screen images: menus, cutscenes, and
 * ACTEND.LBM whose CMAP is the base 256-colour VGA palette for every level. */

typedef struct {
    int width, height;
    int numPlanes;
    int masking;
    int compression;
    u16 transClr;
    bool isPBM;
    u8 cmap[768];
    int cmapColors;
    u8 *pixels; /* width*height palette indices, NULL if BODY missing */
} LbmImage;

bool lbm_parse(const u8 *data, size_t size, LbmImage *img);
void lbm_free(LbmImage *img);

#endif
