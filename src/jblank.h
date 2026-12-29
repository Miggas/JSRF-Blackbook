/* m59: the files of a blank stage, made from nothing: a floor of 2048 x 2048 with its top at 0, and a box, a low box, a
 * wall, a ramp and a quarter pipe on it, each a map piece of its own with its collision, to copy, move and turn. Only
 * its light and fog are another stage's (the area round a place), as are its sky and moving textures, which are that
 * stage's own files (StgNN_t.bin, StgNN_t.dat) and not made here. */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "jsbuild.h"

#define JBL_HALF 1024       /* the floor, each way from 0 */

/* like: that other stage's .bin, and a place in it. bin: StgNN_.bin; dat: StgNN_00.dat (malloc'd). 0, -1 no memory */
int jbl_make(const JSBin *like, const float at[3], uint8_t **bin, size_t *nbin, uint8_t **dat, size_t *ndat);
