/* IBM CGA register and framebuffer layout for CGA9x.
 * Copyright (c) 2026 chillware. SPDX-License-Identifier: MIT
 */
#ifndef CGA9X_CGA_H
#define CGA9X_CGA_H

#define CGA_WIDTH         640
#define CGA_HEIGHT        200
#define CGA_TIGHT_HEIGHT  224
#define CGA_COMPACT_HEIGHT 240
#define CGA_RASTER_HEIGHT 320
#define CGA_VIRT_HEIGHT   480
#define CGA_FONT_DPI_X     96
#define CGA_FONT_DPI_Y     48
#define CGA_PITCH         80
#define CGA_VRAM_BASE     0xB8000UL
#define CGA_VRAM_SIZE     0x4000UL
#define CGA_BANK_SIZE     0x2000UL

#define CGA_CRTC_INDEX    0x3D4
#define CGA_CRTC_DATA     0x3D5
#define CGA_MODE_CTRL     0x3D8
#define CGA_COLOR_SELECT  0x3D9
#define CGA_STATUS        0x3DA
#define CGA_VIDEO_ENABLE  0x08
#define CGA_MODE_6        0x1E
#define CGA_MODE_3        0x29

#define CGA_ROW_OFFSET(y) (((y) & 1) * CGA_BANK_SIZE + ((y) >> 1) * CGA_PITCH)
#define CGA_COMBINE(a, b, mask) (((a) & (mask)) | ((b) & ~(mask)))

#endif
