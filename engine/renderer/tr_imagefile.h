/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Open-F.A.K.K.2 - image decoding for the renderer (tr_imagefile.cpp). */
#ifndef TR_IMAGEFILE_H
#define TR_IMAGEFILE_H

#ifdef __cplusplus
#include <cstdio>
extern "C" {
#endif

/* Decodes a .ftx (ftx != 0) or .tga file to RGBA, top row first, into a
 * buffer from alloc. 1 on success; 0 with the reason in error. */
int R_DecodeImage( const void *data, int size, int ftx, unsigned char **rgba, int *width, int *height,
                   void *( *alloc )( int bytes ), char *error, int errorSize );

#ifdef __cplusplus
}
#endif

#endif
