/* Geometry shared by the legacy monochrome display driver paths.
 * Copyright (c) 2026 chillware. SPDX-License-Identifier: MIT
 */
#ifndef CGA9X_MONO_ADAPTER_H
#define CGA9X_MONO_ADAPTER_H

#ifdef CGA9X
#include "cga.h"
#define DISPLAY_WIDTH         CGA_WIDTH
#define DISPLAY_HEIGHT        CGA_HEIGHT
#define DISPLAY_VIRT_HEIGHT   CGA_VIRT_HEIGHT
#define DISPLAY_HW_PITCH      CGA_PITCH
#define DISPLAY_DIB_PITCH     CGA_PITCH
#define DISPLAY_VRAM_BASE     CGA_VRAM_BASE
#define DISPLAY_VRAM_SIZE     CGA_VRAM_SIZE
#define DISPLAY_ROW_OFFSET(y) CGA_ROW_OFFSET(y)
#define DISPLAY_VXD_NAME      "cga9x.vxd"
#define DISPLAY_DEFAULT_H     CGA_VIRT_HEIGHT
#define DISPLAY_VALID_HEIGHT(height) \
    ((height) == CGA_HEIGHT || (height) == CGA_TIGHT_HEIGHT || (height) == CGA_COMPACT_HEIGHT || \
     (height) == CGA_RASTER_HEIGHT || (height) == CGA_VIRT_HEIGHT)
#else
#include "herc.h"
#define DISPLAY_WIDTH         HERC_WIDTH
#define DISPLAY_HEIGHT        HERC_HEIGHT
#define DISPLAY_VIRT_HEIGHT   HERC_VIRT_HEIGHT
#define DISPLAY_HW_PITCH      HERC_HW_PITCH
#define DISPLAY_DIB_PITCH     HERC_DIB_PITCH
#define DISPLAY_VRAM_BASE     HERC_VRAM_BASE
#define DISPLAY_VRAM_SIZE     HERC_VRAM_SIZE
#define DISPLAY_ROW_OFFSET(y) (((y) & 3) * HERC_PLANE_SIZE + ((y) >> 2) * HERC_HW_PITCH)
#define DISPLAY_VXD_NAME      "hercmini.vxd"
#define DISPLAY_DEFAULT_H     HERC_HEIGHT
#define DISPLAY_VALID_HEIGHT(height) ((height) == HERC_HEIGHT || (height) == HERC_VIRT_HEIGHT)
#endif

#define DISPLAY_BPP          1
#define DISPLAY_SHADOW_SIZE  0x10000UL

#endif
