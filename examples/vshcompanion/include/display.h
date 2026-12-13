#ifndef __DISPLAY_H__
#define __DISPLAY_H__

#include <ppu-types.h>

/* Set up video and two frame buffers; 0 on success. */
int display_init(void);
/* The colour (0xRRGGBB) the next frames are cleared to. */
void display_fill(u32 rgb);
/* Clear the next frame and show it (waits for the previous flip, so about
   60 per second).  Call it every frame: the XMB draws its notifications into
   the frame buffers, and only redrawing them removes the notifications. */
void display_flip(void);
/* Let the last flip finish before the program exits. */
void display_exit(void);

#endif
