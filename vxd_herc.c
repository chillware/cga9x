/*****************************************************************************

Hercules Graphics Card VXD Hardware Abstraction
For Herc9x Windows 95/98 display driver
Copyright (c) 2026 chillware for the CGA changes

*****************************************************************************/

#include "winhack.h"
#include "vmm.h"
#include "vxd.h"

#include "wram.h"
#include "async.h"

#include "vxd_lib.h"
#include "3d_accel.h"

#include "mono_adapter.h"

#define IO_IN8
#define IO_OUT8
#include "io32.h"

#include "code32.h"

extern FBHDA_t *hda;
extern DWORD ThisVM;

static char display_vxd_name[] = DISPLAY_VXD_NAME;

#ifdef CGA9X
/* IBM CGA 6845 settings for graphics mode 6 and text mode 3. */
static const BYTE cga_graphics_crtc[16] = {
	0x38, 0x28, 0x2D, 0x0A, 0x7F, 0x06, 0x64, 0x70,
	0x02, 0x01, 0x06, 0x07, 0x00, 0x00, 0x00, 0x00
};
static const BYTE cga_text_crtc[16] = {
	0x71, 0x50, 0x5A, 0x0A, 0x1F, 0x06, 0x19, 0x1C,
	0x02, 0x07, 0x06, 0x07, 0x00, 0x00, 0x00, 0x00
};

static void cga_program_mode(const BYTE *registers, BYTE mode, BYTE color)
{
	unsigned i;
	outp(CGA_MODE_CTRL, mode & ~CGA_VIDEO_ENABLE);
	for(i = 0; i < 16; i++)
	{
		outp(CGA_CRTC_INDEX, (BYTE)i);
		outp(CGA_CRTC_DATA, registers[i]);
	}
	outp(CGA_COLOR_SELECT, color);
	outp(CGA_MODE_CTRL, mode);
}
#else
/* 6845 CRTC register values for Hercules graphics mode (720x348) */
static const BYTE herc_crtc_values[HERC_CRTC_REG_COUNT] = {
	0x35, 0x2D, 0x2E, 0x07, 0x5B, 0x02, 0x57, 0x57,
	0x02, 0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};
#endif

static BOOL herc_valid = FALSE;
static BOOL timer_set = FALSE;
static BOOL text_mode = TRUE;
static void *herc_vram_lin = NULL;  /* Linear mapping of the physical aperture */
static DWORD virt_height = DISPLAY_HEIGHT;  /* Current virtual height */

static blit_t wblit;

/* Function pointer dispatch - set during mode switch, no per-line checks */
typedef void (*herc_draw_fn)(blit_t *blit);
static herc_draw_fn active_draw_fn = NULL;

static void HERC_draw(blit_t *blit);
static void HERC_draw_native(blit_t *blit);
static void HERC_draw_virtual(blit_t *blit);
#ifdef CGA9X
static const BYTE *compact_frame;
/* Only damage from drawing may select rows. The main blit also includes
 * both cursor rectangles, possibly at opposite corners of the screen. */
static blit_t compact_content;
static void HERC_draw_compact(blit_t *blit);
#endif

static void program_graphics_mode(void)
{
#ifdef CGA9X
	cga_program_mode(cga_graphics_crtc, CGA_MODE_6, 0x0F);
#else
	unsigned i;
	outp(HERC_CONFIG_SW, HERC_CFG_GRAPHICS | HERC_CFG_PAGE1);
	outp(HERC_MODE_CTRL, 0);
	for(i = 0; i < HERC_CRTC_REG_COUNT; i++)
	{
		outp(HERC_CRTC_INDEX, (BYTE)i);
		outp(HERC_CRTC_DATA, herc_crtc_values[i]);
	}
	outp(HERC_MODE_CTRL, HERC_MODE_GRAPHICS | HERC_MODE_ENABLE);
#endif
}

/* vxd_mouse.c */
BOOL mouse_get_rect(DWORD *ptr_left, DWORD *ptr_top,
	DWORD *ptr_right, DWORD *ptr_bottom);

/*
 * HERC_init_hw - Called during Device_Init
 *
 * Software-only initialization:
 * - Allocate wram shadow buffer
 * - Init FBHDA structure
 * - Map Hercules VRAM to linear address
 * - Start async blit timer
 * - DO NOT touch I/O ports or hardware VRAM!
 */
BOOL HERC_init_hw()
{
	dbg_printf("HERC_init_hw begin...\n");

	/* Map the adapter's physical VRAM. */
	herc_vram_lin = (void*)_MapPhysToLinear(DISPLAY_VRAM_BASE, DISPLAY_VRAM_SIZE, 0);
	if(herc_vram_lin == INVALID_FLAT_ADDRESS || herc_vram_lin == NULL)
	{
		dbg_printf("HERC: _MapPhysToLinear(0x%lX) FAILED\n", DISPLAY_VRAM_BASE);
		return FALSE;
	}
	dbg_printf("HERC: VRAM mapped at linear %lX\n", (DWORD)herc_vram_lin);

	/* Allocate wram shadow buffer (64KB) */
	if(!wram_init(DISPLAY_SHADOW_SIZE))
	{
		dbg_printf("HERC: wram_init FAILED\n");
		return FALSE;
	}

	/* Initialize FBHDA structure (lives inside wram->extradata) */
	if(!FBHDA_init_hw())
	{
		dbg_printf("HERC: FBHDA_init_hw FAILED\n");
		return FALSE;
	}

	memcpy(hda->vxdname, display_vxd_name, sizeof(display_vxd_name));

	hda->vram_size     = DISPLAY_VRAM_SIZE;
	hda->vram_size_bar = DISPLAY_VRAM_SIZE;
	hda->vram_phylin   = herc_vram_lin;
	hda->vram_pm32     = (BYTE*)wram + wram->regs.s.fbmin;
#ifdef CGA9X
	hda->vram_size_virt = wram->regs.s.fbmax - wram->regs.s.fbmin;
#else
	hda->vram_size_virt = wram->regs.s.fbmax;
#endif
	hda->flags         = 0;

	dbg_printf("HERC: vram_phylin=%lX vram_pm32=%lX\n",
		(DWORD)hda->vram_phylin, (DWORD)hda->vram_pm32);

	/* Don't start async blit timer here - start it in HERC_setmode
	 * when we actually have a mode set. Starting it during Device_Init
	 * can cause Windows Protection Error if the timer fires before
	 * the system is fully initialized.
	 */
	wblit.num_changes = 0;

	herc_valid = TRUE;

	dbg_printf("HERC_init_hw = TRUE\n");
	return TRUE;
}

/*
 * HERC_valid - Check if Hercules hardware is available
 */
BOOL HERC_valid()
{
	return herc_valid;
}

/*
 * HERC_validmode - Check if requested mode is supported
 */
BOOL HERC_validmode(DWORD w, DWORD h, DWORD bpp)
{
	if(w != DISPLAY_WIDTH || bpp != DISPLAY_BPP) return FALSE;
	return DISPLAY_VALID_HEIGHT(h);
}

/*
 * HERC_setmode - Program the 6845 CRTC and switch to graphics mode
 *
 * Called from DRV via SetDisplayMode when GDI enables the driver.
 */
BOOL HERC_setmode(DWORD w, DWORD h, DWORD bpp)
{
	BOOL virtual_mode;

	dbg_printf("HERC_setmode(%ld, %ld, %ld)\n", w, h, bpp);

	if(!herc_valid || !HERC_validmode(w, h, bpp))
	{
		dbg_printf("HERC_setmode: invalid mode\n");
		return FALSE;
	}

	virtual_mode = (h != DISPLAY_HEIGHT);
	virt_height = h;

	program_graphics_mode();

	/* Clear hardware framebuffer */
	memset(herc_vram_lin, 0, DISPLAY_VRAM_SIZE);

	/* Update FBHDA fields - GDI sees virtual dimensions */
	hda->width   = DISPLAY_WIDTH;
	hda->height  = h;
	hda->bpp     = DISPLAY_BPP;
	hda->pitch   = DISPLAY_DIB_PITCH;
	hda->stride  = h * DISPLAY_DIB_PITCH;
	hda->surface = 0;
	hda->system_surface = 0;

	/* Update wram registers - GDI draws at virtual resolution */
	wram->regs.s.width  = DISPLAY_WIDTH;
	wram->regs.s.height = h;
	wram->regs.s.mode   = MODE_8;  /* Closest - we handle 1bpp specially */
	wram->regs.s.pitch  = DISPLAY_DIB_PITCH;

	/* Select draw function - no per-line checks needed */
	active_draw_fn = virtual_mode ? HERC_draw_virtual : HERC_draw_native;
#ifdef CGA9X
	compact_frame = NULL;
	compact_content.num_changes = 0;
	if(h == CGA_TIGHT_HEIGHT)
		active_draw_fn = HERC_draw_compact;
#endif

	dbg_printf("HERC: %s mode, virt=%ldx%ld, DIB pitch=%ld, HW pitch=%d\n",
		virtual_mode ? "VIRTUAL" : "NATIVE",
		(DWORD)DISPLAY_WIDTH, (DWORD)h, (DWORD)DISPLAY_DIB_PITCH, DISPLAY_HW_PITCH);

	/* Set blit destination info (not used for wram_blit, but needed for wram_changes) */
	wblit.base.ptr      = herc_vram_lin;
	wblit.dst[0].flat.ptr = herc_vram_lin;
	wblit.dst[1].flat.ptr = NULL;
	wblit.dst[2].flat.ptr = NULL;
	wblit.dst_w         = DISPLAY_WIDTH;
	wblit.dst_h         = DISPLAY_HEIGHT;
	wblit.dst_pitch     = DISPLAY_HW_PITCH;
	wblit.dst_mode      = MODE_8;
	wblit.dst_scans     = 1;
	wblit.dst_padx      = 0;
	wblit.dst_pady      = 0;

	/* Start async blit timer on first mode set */
	if(!timer_set)
	{
		timer_set = async_blit_init(&wblit, HERC_draw);
		dbg_printf("HERC: timer = %d\n", timer_set);
	}

	text_mode = FALSE;

	mouse_invalidate();

	dbg_printf("HERC_setmode: success\n");
	return TRUE;
}

/*
 * HERC_draw - Async blit dispatcher
 *
 * Calls the active draw function (native or virtual) via function pointer.
 * Set during HERC_setmode - zero overhead, no per-line mode checks.
 */
static void HERC_draw(blit_t *blit)
{
	if(text_mode || !herc_vram_lin || !active_draw_fn) return;
	if(blit->num_changes == 0) return;

	active_draw_fn(blit);
#ifdef CGA9X
	compact_content.num_changes = 0;
#endif
	blit->num_changes = 0;
}

/*
 * Composite software cursor onto a scanline (shared by both draw functions).
 * src_y is the virtual scanline index (used for cursor hit testing).
 */
static void herc_cursor_composite(BYTE *scanline,
	LONG cur_x, LONG cur_y, LONG cur_w, LONG cur_h, DWORD src_y)
{
	LONG cx_start, cx_end, cx;
	DWORD cursor_row = src_y - cur_y;

	cx_start = cur_x;
	cx_end = cur_x + cur_w;
	if(cx_start < 0) cx_start = 0;
	if(cx_end > DISPLAY_WIDTH) cx_end = DISPLAY_WIDTH;

	for(cx = cx_start; cx < cx_end; cx++)
	{
		DWORD cp = cursor_row * CURSOR_DMAX + (cx - cur_x);
		DWORD and_val = wram->cursor.andmask[cp];
		DWORD xor_val = wram->cursor.xormask[cp];
		LONG byte_idx = cx >> 3;
		BYTE bit_mask = 0x80 >> (cx & 7);

		if(and_val == 0)
			scanline[byte_idx] &= ~bit_mask;
		if(xor_val != 0)
			scanline[byte_idx] ^= bit_mask;
	}
}

/*
 * HERC_draw_native - 720x348 -> 720x348 (1:1 mapping)
 *
 * Uses dirty region for partial updates.
 * wram layout: Line Y at offset (fbstart + Y * DISPLAY_DIB_PITCH).
 * Hercules VRAM: Line Y at plane (Y&3) * 0x2000 + (Y/4) * 90.
 */
static void HERC_draw_native(blit_t *blit)
{
	DWORD y, sy, ey;
	BYTE *src_base = (BYTE*)wram + wram->regs.s.fbstart;
	BYTE *dst_base = (BYTE*)herc_vram_lin;
	BYTE scanline[DISPLAY_HW_PITCH];
	LONG cur_x, cur_y, cur_w, cur_h;
	BOOL has_cursor;

	/* Bounds-check dirty region */
	sy = blit->src_sy;
	ey = blit->src_ey;
	if(sy >= DISPLAY_HEIGHT) sy = 0;
	if(ey > DISPLAY_HEIGHT) ey = DISPLAY_HEIGHT;
	if(sy >= ey) return;

	has_cursor = wram->regs.s.cursor_visible;
	if(has_cursor)
	{
		cur_x = wram->regs.s.cursor_x;
		cur_y = wram->regs.s.cursor_y;
		cur_w = wram->regs.s.cursor_w;
		cur_h = wram->regs.s.cursor_h;
		if(cur_w > CURSOR_DMAX) cur_w = CURSOR_DMAX;
		if(cur_h > CURSOR_DMAX) cur_h = CURSOR_DMAX;
	}

	for(y = sy; y < ey; y++)
	{
		BYTE *src_line = src_base + (y * DISPLAY_DIB_PITCH);
		BYTE *dst = dst_base + DISPLAY_ROW_OFFSET(y);

		if(has_cursor &&
			(LONG)y >= cur_y && (LONG)y < (cur_y + cur_h))
		{
			memcpy(scanline, src_line, DISPLAY_HW_PITCH);
			herc_cursor_composite(scanline, cur_x, cur_y, cur_w, cur_h, y);
			memcpy(dst, scanline, DISPLAY_HW_PITCH);
		}
		else
		{
			memcpy(dst, src_line, DISPLAY_HW_PITCH);
		}
	}
}

/*
 * HERC_draw_virtual - 720x522 -> 720x348 (skip every 3rd source line)
 *
 * For destination line d, source line s = d + d/2 (integer division).
 * Maps groups of 3 virtual lines to 2 physical lines (skip the 3rd).
 * Dirty region is converted from virtual to physical coordinates.
 * Cursor coordinates are in virtual space - compositing uses src_y.
 */
#ifdef CGA9X
/* Compact CGA proof. Keep one intact row from each least-changing pair. */
#define COMPACT_ROWS_REMOVED (CGA_TIGHT_HEIGHT - DISPLAY_HEIGHT)

static const BYTE compact_bit_count[16] = {
	0, 1, 1, 2, 1, 2, 2, 3, 1, 2, 2, 3, 2, 3, 3, 4
};
static WORD compact_map[DISPLAY_HEIGHT];

static unsigned compact_pair_cost(const BYTE *first, const BYTE *second, BYTE *prefer_second)
{
	unsigned x, difference = 0, detail_first = 0, detail_second = 0;
	/* Compare four-pixel densities to discount alternating dithers. */
	for(x = 0; x < DISPLAY_HW_PITCH; x++)
	{
		unsigned a = first[x], b = second[x], delta = a ^ b;
		unsigned a_left = compact_bit_count[a >> 4], b_left = compact_bit_count[b >> 4];
		unsigned a_right = compact_bit_count[a & 15], b_right = compact_bit_count[b & 15];
		difference += 20 * ((a_left >= b_left ? a_left - b_left : b_left - a_left) +
			(a_right >= b_right ? a_right - b_right : b_right - a_right));
		difference += compact_bit_count[delta >> 4] + compact_bit_count[delta & 15];
		detail_first += (a_left & 1) + (a_right & 1);
		detail_second += (b_left & 1) + (b_right & 1);
	}
	*prefer_second = detail_second > detail_first;
	return difference;
}

static BOOL compact_choose_rows(const BYTE *frame)
{
	DWORD costs[3][COMPACT_ROWS_REMOVED + 1];
	static DWORD paired[CGA_TIGHT_HEIGHT + 1];
	static BYTE prefer_second[CGA_TIGHT_HEIGHT + 1];
	unsigned older = 0, recent = 1, next = 2;
	unsigned y, slots, physical;
	BOOL changed = compact_frame != frame;

	/* Minimize the cost of exactly 24 disjoint pairs over the source rows.
	 * One bit per pair count records the winning choice for each prefix. */
	costs[older][0] = costs[recent][0] = 0;
	for(slots = 1; slots <= COMPACT_ROWS_REMOVED; slots++)
		costs[older][slots] = costs[recent][slots] = 0x40000000UL;
	paired[1] = 0;
	for(y = 2; y <= CGA_TIGHT_HEIGHT; y++)
	{
		const BYTE *row = frame + (y - 2) * DISPLAY_DIB_PITCH;
		unsigned cost = compact_pair_cost(row, row + DISPLAY_DIB_PITCH, &prefer_second[y]);
		unsigned free_slot = older;
		paired[y] = 0;
		costs[next][0] = 0;
		for(slots = 1; slots <= COMPACT_ROWS_REMOVED; slots++)
		{
			DWORD join = costs[older][slots - 1] + cost;
			DWORD alone = costs[recent][slots];
			if(join < alone)
				paired[y] |= 1UL << slots;
			costs[next][slots] = join < alone ? join : alone;
		}
		older = recent;
		recent = next;
		next = free_slot;
	}
	slots = COMPACT_ROWS_REMOVED;
	y = CGA_TIGHT_HEIGHT;
	for(physical = DISPLAY_HEIGHT; physical > 0; )
	{
		unsigned display_row = y - 1;
		if(paired[y] & (1UL << slots))
		{
			display_row = y - 2 + prefer_second[y];
			y--;
			slots--;
		}
		y--;
		physical--;
		changed |= compact_map[physical] != display_row;
		compact_map[physical] = display_row;
	}
	compact_frame = frame;
	return changed;
}

static void HERC_draw_compact(blit_t *blit)
{
	const BYTE *source = (const BYTE*)wram + wram->regs.s.fbstart;
	BYTE *target = (BYTE*)herc_vram_lin;
	DWORD first = blit->src_sy, end = blit->src_ey;
	LONG x = wram->regs.s.cursor_x, y = wram->regs.s.cursor_y;
	LONG width = wram->regs.s.cursor_w, height = wram->regs.s.cursor_h;
	BOOL redraw = FALSE;
	unsigned physical;
	BYTE row[DISPLAY_HW_PITCH];

	if(first >= end) return;
	/* A window repaint can cover several columns but less than half the
	 * height. Combine content rectangles for this flush only. A short
	 * text line or a single narrow moving object keeps its geometry. */
	if(compact_frame != source ||
	   (compact_content.num_changes &&
	    (compact_content.src_ey - compact_content.src_sy >= CGA_TIGHT_HEIGHT / 2 ||
	     (compact_content.src_ex - compact_content.src_sx >= DISPLAY_WIDTH / 4 &&
	      compact_content.src_ey - compact_content.src_sy >= CGA_TIGHT_HEIGHT / 4))))
		redraw = compact_choose_rows(source);
	if(width > CURSOR_DMAX) width = CURSOR_DMAX;
	if(height > CURSOR_DMAX) height = CURSOR_DMAX;
	for(physical = 0; physical < DISPLAY_HEIGHT; physical++)
	{
		unsigned original = compact_map[physical];
		if(!redraw && (original < first || original >= end))
			continue;
		memcpy(row, source + original * DISPLAY_DIB_PITCH, sizeof(row));
		if(wram->regs.s.cursor_visible && (LONG)original >= y && (LONG)original < y + height)
			herc_cursor_composite(row, x, y, width, height, original);
		memcpy(target + DISPLAY_ROW_OFFSET(physical), row, sizeof(row));
	}
}

#if defined(CGA9X_STROKE_LINES) && !defined(CGA9X_DROP_LINES)
static unsigned count_light_pixels(BYTE pixels)
{
	unsigned bits = pixels;
	bits -= (bits >> 1) & 0x55;
	bits = (bits & 0x33) + ((bits >> 2) & 0x33);
	return (bits + (bits >> 4)) & 0x0F;
}

static void preserve_foreground_strokes(BYTE *dst, const BYTE *rows, unsigned count)
{
	BYTE density[DISPLAY_HW_PITCH];
	unsigned x, r;

	for(x = 0; x < DISPLAY_HW_PITCH; x++)
	{
		unsigned light = 0;
		for(r = 0; r < count; r++)
			light += count_light_pixels(rows[r * DISPLAY_HW_PITCH + x]);
		density[x] = (BYTE)light;
	}

	/* Preserve minority pixels in regions with a clear background.
	 * Keep the existing merge in mixed regions such as icons and patterns. */
	for(x = 0; x < DISPLAY_HW_PITCH; x++)
	{
		unsigned first = x ? x - 1 : x;
		unsigned last = x + 1 < DISPLAY_HW_PITCH ? x + 1 : x;
		unsigned total = 8 * count * (last - first + 1);
		unsigned light = 0;
		BYTE all_light = 0xFF, any_light = 0;
		for(r = first; r <= last; r++)
			light += density[r];
		if(4 * light >= total && 4 * light <= 3 * total)
			continue;
		for(r = 0; r < count; r++)
		{
			BYTE pixels = rows[r * DISPLAY_HW_PITCH + x];
			all_light &= pixels;
			any_light |= pixels;
		}
		dst[x] = 4 * light > 3 * total ? all_light : any_light;
	}
}
#endif

static void HERC_draw_virtual(blit_t *blit)
{
	const BYTE *src_base = (BYTE*)wram + wram->regs.s.fbstart;
	BYTE *dst_base = (BYTE*)herc_vram_lin;
	DWORD logical_height = virt_height;
	DWORD sy = blit->src_sy, ey = blit->src_ey;
	LONG cur_x, cur_y, cur_w, cur_h;
	BOOL has_cursor = wram->regs.s.cursor_visible;
	DWORD y, first_out, end_out;
#ifndef CGA9X_DROP_LINES
	/* Bit positions modulo three, starting from the leftmost pixel. */
	static const BYTE masks[3] = { 0x92, 0x49, 0x24 };
	BYTE rows[3][DISPLAY_HW_PITCH];
#else
	BYTE rows[1][DISPLAY_HW_PITCH];
#endif

	if(sy >= logical_height) return;
	if(ey > logical_height) ey = logical_height;
	if(sy >= ey) return;

	cur_x = wram->regs.s.cursor_x;
	cur_y = wram->regs.s.cursor_y;
	cur_w = wram->regs.s.cursor_w;
	cur_h = wram->regs.s.cursor_h;
	if(cur_w > CURSOR_DMAX) cur_w = CURSOR_DMAX;
	if(cur_h > CURSOR_DMAX) cur_h = CURSOR_DMAX;

	/* Find the physical rows whose source intervals intersect [sy, ey). */
	first_out = ((sy + 1) * DISPLAY_HEIGHT - 1) / logical_height;
	end_out = (ey * DISPLAY_HEIGHT + logical_height - 1) / logical_height;
	for(y = first_out; y < end_out; y++)
	{
		DWORD first_y = y * logical_height / DISPLAY_HEIGHT;
		BYTE *dst = dst_base + DISPLAY_ROW_OFFSET(y);
		unsigned r;
#ifndef CGA9X_DROP_LINES
		unsigned count = (y + 1) * logical_height / DISPLAY_HEIGHT - first_y;
		unsigned x;
		unsigned phase = y % 3;
#else
		unsigned count = 1;
#endif

		for(r = 0; r < count; r++)
		{
			DWORD source_y = first_y + r;
			memcpy(rows[r], src_base + source_y * DISPLAY_DIB_PITCH, DISPLAY_HW_PITCH);
			if(has_cursor && (LONG)source_y >= cur_y && (LONG)source_y < cur_y + cur_h)
				herc_cursor_composite(rows[r], cur_x, cur_y, cur_w, cur_h, source_y);
		}

#ifdef CGA9X_DROP_LINES
		memcpy(dst, rows[0], DISPLAY_HW_PITCH);
#else
		if(count == 1)
		{
			memcpy(dst, rows[0], DISPLAY_HW_PITCH);
		}
		else if(count == 2)
		{
			BYTE mask = (y & 1) ? 0x55 : 0xAA;
			for(x = 0; x < DISPLAY_HW_PITCH; x++)
				dst[x] = (BYTE)CGA_COMBINE(rows[0][x], rows[1][x], mask);
		}
		else
		{
			for(x = 0; x < DISPLAY_HW_PITCH; x++)
			{
				BYTE first = masks[phase];
				BYTE second = masks[(phase + 1) % 3];
				dst[x] = (rows[0][x] & first) | (rows[1][x] & second) |
				         (rows[2][x] & ~(first | second));
				if(++phase == 3) phase = 0;
			}
		}
#ifdef CGA9X_STROKE_LINES
		if(count > 1)
			preserve_foreground_strokes(dst, &rows[0][0], count);
#endif
#endif
	}
}
#else
static void HERC_draw_virtual(blit_t *blit)
{
	DWORD d, sy, ey, phy_sy, phy_ey;
	BYTE *src_base = (BYTE*)wram + wram->regs.s.fbstart;
	BYTE *dst_base = (BYTE*)herc_vram_lin;
	BYTE scanline[DISPLAY_HW_PITCH];
	LONG cur_x, cur_y, cur_w, cur_h;
	BOOL has_cursor;

	/* Convert virtual dirty range to physical destination range */
	sy = blit->src_sy;
	ey = blit->src_ey;
	if(sy >= DISPLAY_VIRT_HEIGHT) sy = 0;
	if(ey > DISPLAY_VIRT_HEIGHT) ey = DISPLAY_VIRT_HEIGHT;
	if(sy >= ey) return;

	phy_sy = (sy * 2) / 3;
	phy_ey = ((ey - 1) * 2) / 3 + 1;
	if(phy_ey > DISPLAY_HEIGHT) phy_ey = DISPLAY_HEIGHT;
	if(phy_sy >= phy_ey) return;

	has_cursor = wram->regs.s.cursor_visible;
	if(has_cursor)
	{
		cur_x = wram->regs.s.cursor_x;
		cur_y = wram->regs.s.cursor_y;
		cur_w = wram->regs.s.cursor_w;
		cur_h = wram->regs.s.cursor_h;
		if(cur_w > CURSOR_DMAX) cur_w = CURSOR_DMAX;
		if(cur_h > CURSOR_DMAX) cur_h = CURSOR_DMAX;
	}

	for(d = phy_sy; d < phy_ey; d++)
	{
		DWORD src_y = d + (d >> 1);  /* d + d/2 = source virtual line */
		BYTE *src_line = src_base + (src_y * DISPLAY_DIB_PITCH);
		BYTE *dst = dst_base + DISPLAY_ROW_OFFSET(d);

		if(has_cursor &&
			(LONG)src_y >= cur_y && (LONG)src_y < (cur_y + cur_h))
		{
			memcpy(scanline, src_line, DISPLAY_HW_PITCH);
			herc_cursor_composite(scanline, cur_x, cur_y, cur_w, cur_h, src_y);
			memcpy(dst, scanline, DISPLAY_HW_PITCH);
		}
		else
		{
			memcpy(dst, src_line, DISPLAY_HW_PITCH);
		}
	}
}
#endif


/*
 * FBHDA interface functions - Hercules implementations
 */

void FBHDA_palette_set(unsigned char index, DWORD rgb)
{
	/* Monochrome - store in wram palette for completeness but no HW DAC */
	wram->palette[index].dw = rgb;
}

DWORD FBHDA_palette_get(unsigned char index)
{
	return wram->palette[index].dw;
}

BOOL FBHDA_swap(DWORD offset, DWORD flags)
{
	void *new_fb;
	if((flags & FBHDA_SWAP_QUERY) != 0)
	{
		return TRUE;
	}

	new_fb = ((BYTE*)hda->vram_pm32) + offset;
	if(wram_swap(new_fb, &wblit))
	{
		if(!timer_set)
		{
			HERC_draw(&wblit);
		}
		else
		{
			hda->onflip = 1;
		}
		hda->surface = offset;
		return TRUE;
	}
	return TRUE;
}

static void content_changes(DWORD left, DWORD top, DWORD right, DWORD bottom)
{
#ifdef CGA9X
	if(active_draw_fn == HERC_draw_compact)
		wram_changes(&compact_content, left, top, right, bottom);
#endif
	wram_changes(&wblit, left, top, right, bottom);
}

void FBHDA_access_begin(DWORD flags)
{
	FBHDA_lock();

	if(flags & FBHDA_ACCESS_MOUSE_MOVE)
	{
		DWORD left, top, right, bottom;
		if(mouse_get_rect(&left, &top, &right, &bottom))
		{
			wram_changes(&wblit, left, top, right, bottom);
		}
	}
	else
	{
		content_changes(0, 0, hda->width, hda->height);
	}

	FBHDA_unlock();
}

void FBHDA_access_rect(DWORD left, DWORD top, DWORD right, DWORD bottom)
{
	/* No semaphore here - DWORD writes are atomic on x86, bounds checking
	 * in HERC_draw catches wild values, and periodic refresh catches missed
	 * updates. Removing the semaphore eliminates blocking during rapid GDI
	 * updates (minimize/restore animation) that was causing crashes. */
	content_changes(left, top, right, bottom);
}

void FBHDA_access_end(DWORD flags)
{
	FBHDA_lock();

	if(flags & FBHDA_ACCESS_MOUSE_MOVE)
	{
		DWORD left, top, right, bottom;
		if(mouse_get_rect(&left, &top, &right, &bottom))
		{
			wram_changes(&wblit, left, top, right, bottom);
		}
	}

	if(!timer_set)
	{
		HERC_draw(&wblit);
	}

	FBHDA_unlock();
}

DWORD FBHDA_overlay_setup(DWORD overlay, DWORD width, DWORD height, DWORD bpp)
{
	return 0;
}

void FBHDA_overlay_lock(DWORD left, DWORD top, DWORD right, DWORD bottom)
{
}

void FBHDA_overlay_unlock(DWORD flags)
{
}

BOOL FBHDA_mode_query(DWORD index, FBHDA_mode_t *mode)
{
	DWORD height;

	switch(index)
	{
		case 0: height = DISPLAY_HEIGHT; break;      /* 720x348 native */
		case 1: height = DISPLAY_VIRT_HEIGHT; break;  /* 720x522 virtual */
#ifdef CGA9X
		case 2: height = CGA_COMPACT_HEIGHT; break;
		case 3: height = CGA_RASTER_HEIGHT; break;
		case 4: height = CGA_TIGHT_HEIGHT; break;
#endif
		default: return FALSE;
	}

	if(mode)
	{
		int i;
		mode->cb     = sizeof(FBHDA_mode_t);
		mode->width  = DISPLAY_WIDTH;
		mode->height = height;
		mode->bpp    = DISPLAY_BPP;
		for(i = 0; i < FBHDA_MODE_MAX_REFRESH; i++)
		{
			mode->refresh[i] = 0;
		}
	}

	return TRUE;
}

/* Screen switching support - restore Hercules graphics mode.
 * Re-programs the 6845 CRTC without clearing VRAM (desktop is still
 * in the wram shadow buffer and will be redrawn by the blit timer).
 */
void HERC_HIRES_enable()
{
	dbg_printf("HERC_HIRES_enable\n");

	if(!herc_vram_lin || !herc_valid) return;

	program_graphics_mode();
	text_mode = FALSE;

	/* Force full screen redraw from wram shadow buffer */
#ifdef CGA9X
	compact_frame = NULL;
#endif
	wblit.src_sy = 0;
	wblit.src_ey = virt_height;
	if(wblit.num_changes == 0) wblit.num_changes = 1;
}

void HERC_HIRES_disable()
{
	dbg_printf("HERC_HIRES_disable\n");
	text_mode = TRUE;
#ifdef CGA9X
	cga_program_mode(cga_text_crtc, CGA_MODE_3, 0);
#endif
}

#ifdef CGA9X
BOOL CGA_text_mode_active(void)
{
	return text_mode;
}
#endif
