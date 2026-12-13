/*
 * The smallest display a program needs: two frame buffers, each cleared to
 * one colour by the RSX before it is shown, flipped on vertical sync.
 * Showing frames keeps the program "on screen" (video set up and running),
 * as a game is, so that the XMB's notifications show over it.
 *
 * The buffers are cleared every frame, not filled once: the XMB draws its
 * notifications into the program's frame buffers, so a buffer that is not
 * redrawn keeps every notification on screen for good.
 */
#include <string.h>
#include <malloc.h>
#include <unistd.h>
#include <rsx/rsx.h>
#include <sysutil/video.h>
#include "display.h"

#define CB_SIZE     0x100000
#define HOST_SIZE   (32 * 1024 * 1024)
#define LABEL_INDEX 255

static gcmContextData *context;
static u32 width, height, pitch;
static u32 *buffers[2];
static u32 offsets[2];
static u32 depth_offset, depth_pitch;
static u32 current, first = 1, label = 1, colour;

static void wait_idle(void)
{
	rsxSetWriteBackendLabel(context, LABEL_INDEX, label);
	rsxFlushBuffer(context);
	while (*(vu32 *)gcmGetLabelAddress(LABEL_INDEX) != label)
		usleep(30);
	label++;
}

int display_init(void)
{
	videoState state;
	videoResolution res;
	videoConfiguration config;
	void *host = memalign(1024 * 1024, HOST_SIZE), *depth;
	int i;

	if (!host || rsxInit(&context, CB_SIZE, HOST_SIZE, host) != 0)
		return -1;
	if (videoGetState(0, 0, &state) != 0 || videoGetResolution(state.displayMode.resolution, &res) != 0)
		return -1;

	memset(&config, 0, sizeof(config));
	config.resolution = state.displayMode.resolution;
	config.format = VIDEO_BUFFER_FORMAT_XRGB;
	config.pitch = res.width * sizeof(u32);
	wait_idle();
	if (videoConfigure(0, &config, NULL, 0) != 0)
		return -1;
	gcmSetFlipMode(GCM_FLIP_VSYNC);

	width = res.width;
	height = res.height;
	pitch = width * sizeof(u32);
	for (i = 0; i < 2; i++) {
		buffers[i] = rsxMemalign(64, height * pitch);
		if (!buffers[i])
			return -1;
		rsxAddressToOffset(buffers[i], &offsets[i]);
		gcmSetDisplayBuffer(i, offsets[i], pitch, width, height);
	}
	/* The surface needs a depth buffer, though nothing uses it. */
	depth_pitch = width * sizeof(u32);
	depth = rsxMemalign(64, height * depth_pitch);
	if (!depth)
		return -1;
	rsxAddressToOffset(depth, &depth_offset);
	return 0;
}

void display_fill(u32 rgb)
{
	colour = rgb;
}

/* Clear the buffer about to be shown. */
static void draw(void)
{
	gcmSurface sf;

	memset(&sf, 0, sizeof(sf));
	sf.colorFormat = GCM_SURFACE_X8R8G8B8;
	sf.colorTarget = GCM_SURFACE_TARGET_0;
	sf.colorLocation[0] = GCM_LOCATION_RSX;
	sf.colorOffset[0] = offsets[current];
	sf.colorPitch[0] = pitch;
	sf.colorLocation[1] = sf.colorLocation[2] = sf.colorLocation[3] = GCM_LOCATION_RSX;
	sf.colorPitch[1] = sf.colorPitch[2] = sf.colorPitch[3] = 64;
	sf.depthFormat = GCM_SURFACE_ZETA_Z16;
	sf.depthLocation = GCM_LOCATION_RSX;
	sf.depthOffset = depth_offset;
	sf.depthPitch = depth_pitch;
	sf.type = GCM_SURFACE_TYPE_LINEAR;
	sf.antiAlias = GCM_SURFACE_CENTER_1;
	sf.width = width;
	sf.height = height;
	rsxSetSurface(context, &sf);

	rsxSetColorMask(context, GCM_COLOR_MASK_R | GCM_COLOR_MASK_G | GCM_COLOR_MASK_B | GCM_COLOR_MASK_A);
	rsxSetColorMaskMrt(context, 0);
	rsxSetScissor(context, 0, 0, width, height);
	rsxSetClearColor(context, colour);
	rsxClearSurface(context, GCM_CLEAR_R | GCM_CLEAR_G | GCM_CLEAR_B | GCM_CLEAR_A);
}

void display_flip(void)
{
	draw();
	if (!first) {
		while (gcmGetFlipStatus() != 0)
			usleep(200);
	}
	gcmResetFlipStatus();
	gcmSetFlip(context, current);
	rsxFlushBuffer(context);
	gcmSetWaitFlip(context);
	current ^= 1;
	first = 0;
}

void display_exit(void)
{
	gcmSetWaitFlip(context);
	rsxFinish(context, 1);
}
