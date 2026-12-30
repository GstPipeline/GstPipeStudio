// hide.h – a part of a picture made unrecognisable, by the graphics card.
#pragma once

#include <nvbufsurface.h>

// The picture is NV12: brightness first, then colour at half the size.
void hide(const NvBufSurfaceParams& picture, int left, int top, int width, int height, int cells);
void waitForTheCard();
