"""Compile the compact driver path with a counted CGA aperture on Win32.

Run with Watcom 1.9 from the source root. Supply a 640x224 packed
monochrome surface and a fresh output directory. No guest files shipped.
"""
import argparse
from pathlib import Path
import subprocess
import struct
import time


HEADER = r"""
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
typedef unsigned char BYTE;
typedef unsigned short WORD;
typedef unsigned long DWORD;
typedef long LONG;
typedef int BOOL;
#define TRUE 1
#define FALSE 0
#define DISPLAY_WIDTH 640
#define DISPLAY_HEIGHT 200
#define CGA_TIGHT_HEIGHT 224
#define DISPLAY_DIB_PITCH 80
#define DISPLAY_HW_PITCH 80
#define DISPLAY_ROW_OFFSET(y) (((y)&1)*8192+((y)>>1)*80)
#define CURSOR_DMAX 64
#define CGA9X
typedef struct { DWORD src_sx,src_sy,src_ex,src_ey,num_changes; } blit_t;
static blit_t wblit, compact_content;
static struct surface {
    struct { struct {
        DWORD width,height,fbstart,cursor_visible;
        LONG cursor_x,cursor_y,cursor_w,cursor_h;
    } s; } regs;
    struct { DWORD andmask[4096],xormask[4096]; } cursor;
    BYTE frame[224*80];
} screen, *wram=&screen;
static const BYTE *compact_frame;
static BYTE herc_vram_lin[16384];
static int writes, selections, text_mode;
static void HERC_draw_compact(blit_t *);
static void (*active_draw_fn)(blit_t *)=HERC_draw_compact;
"""

MAIN = r"""
static void draw(unsigned x, unsigned y, unsigned w, unsigned h) {
    writes=selections=0;
    content_changes(x,y,x+w,y+h);
    HERC_draw(&wblit);
}
static void output(char *name, void *data, int size) {
    FILE *fp=fopen(name,"wb");
    assert(fp && fwrite(data,1,size,fp)==size);
    fclose(fp);
}
int main(void) {
    int i,j;
    clock_t start;
    WORD stable[200];
    FILE *fp=fopen("surface.bin","rb");
    assert(fp && fread(screen.frame,1,17920,fp)==17920);
    fclose(fp);
    screen.regs.s.width=640;
    screen.regs.s.height=224;
    screen.regs.s.fbstart=screen.frame-(BYTE*)wram;
    compact_frame=screen.frame;
    fp=fopen("stale.bin","rb");
    assert(fp && fread(compact_map,2,200,fp)==200);
    fclose(fp);
    for(i=0;i<200;i++)
        memcpy(herc_vram_lin+DISPLAY_ROW_OFFSET(i),screen.frame+80*compact_map[i],80);
    draw(8,88,600,72);
    printf("first repaint, selections %d bytes %d\n",selections,writes);
    assert(selections==1 && writes==16000);
    output("projection.bin",herc_vram_lin,16384);
    output("rows.bin",compact_map,400);
    memcpy(stable,compact_map,400);
    draw(8,88,600,72);
    printf("repeat repaint, selections %d bytes %d\n",selections,writes);
    assert(selections==1 && writes<16000);
    for(i=0;i<100;i++) {
        screen.frame[80*(60+i)+i%80]^=0xff;
        draw(4,60+i,420,14);
        assert(!selections && !memcmp(stable,compact_map,400));
        draw(i,65,71,96);
        assert(!selections && !memcmp(stable,compact_map,400));
        wram_changes(&wblit,0,0,16,16);
        wram_changes(&wblit,600,200,616,216);
        HERC_draw(&wblit);
        assert(!selections && !memcmp(stable,compact_map,400));
        screen.frame[80*(60+i)+i%80]^=0xff;
    }
    for(j=0;j<2;j++) {
        start=clock();
        for(i=0;i<4000;i++) {
            draw(8,88,j?600:71,72);
            assert(selections==j);
        }
        printf("selection %d, 4000 calls %.3f ms\n",j,(clock()-start)*1000.0/CLOCKS_PER_SEC);
    }
    return 0;
}
"""


def function(source, signature):
    start = source.index(signature + '\n{')
    return source[start:source.index('\n}', start)+2] + '\n'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('surface', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    end = time.monotonic()+60
    out = args.output
    out.mkdir()
    surface = args.surface.read_bytes()
    assert len(surface) == 224*80
    (out/'surface.bin').write_bytes(surface)
    omitted = {*range(1, 27, 2), 100, 102, 104, 106, *range(201, 215, 2)}
    stale = [i for i in range(224) if i not in omitted]
    assert stale[86:91] == [99, 101, 103, 105, 107]
    (out/'stale.bin').write_bytes(struct.pack('<200H', *stale))
    source = Path(__file__).resolve().parents[2] / 'src'
    src = (source / 'vxd_herc.c').read_text()
    bounds = (source / 'vxd_wram.c').read_text()
    cursor = src[src.index('static void herc_cursor_composite('):]
    code = HEADER + bounds[bounds.index('#define SWAP_DW'):bounds.index('\n}',bounds.index('void wram_changes('))+2]
    code += '\n' + cursor[:cursor.index('\n}')+2] + '\n'
    code += src[src.index('#define COMPACT_ROWS_REMOVED'):src.index('#if defined(CGA9X_STROKE_LINES)',src.index('#define COMPACT_ROWS_REMOVED'))]
    code += function(src, 'static void content_changes(DWORD left, DWORD top, DWORD right, DWORD bottom)')
    code += function(src, 'static void HERC_draw(blit_t *blit)')
    code = code.replace('redraw = compact_choose_rows(source);','{ selections++; redraw = compact_choose_rows(source); }')
    code = code.replace('memcpy(target + DISPLAY_ROW_OFFSET', 'writes += sizeof(row); memcpy(target + DISPLAY_ROW_OFFSET')
    (out/'compact.c').write_text(code + MAIN)
    for cmd in (['wcl386','-q','-bt=nt','-ox','compact.c'], [str((out/'compact.exe').resolve())]):
        subprocess.run(cmd, cwd=out, check=True, timeout=end-time.monotonic())
    rows = struct.unpack('<200H', (out/'rows.bin').read_bytes())
    assert list(rows) == sorted(set(rows)) and max(rows)<224
    data = (out/'projection.bin').read_bytes()
    for y, line in enumerate(rows):
        offset = (y&1)*8192 + (y//2)*80
        assert data[offset:offset+80] == surface[line*80:line*80+80]
    print('original partial bytes', 80*sum(88 <= i < 160 for i in stale))
    print('PASS stable typing, drag and pointer updates, 200 projected rows')


if __name__ == '__main__':
    main()
