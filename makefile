INCS = -I$(%WATCOM)\h\win -Isrc\ddk -Isrc

VER_BUILD = 120

FLAGS = -DDRV_VER_BUILD=$(VER_BUILD)

DRIVER = cga9x
FLAGS += -DCGA9X
!ifdef DROP_LINES
FLAGS += -DCGA9X_DROP_LINES
!endif
!ifdef STROKE_LINES
FLAGS += -DCGA9X_STROKE_LINES
!endif

# Fixer utility for NE/VXD output
FIXLINK_EXE = fixlink.exe
FIXLINK_CC  = wcl386 -q src\fixlink\fixlink.c -fe=$(FIXLINK_EXE)

# Debug logging: run "wmake DBGPRINT=1" to enable, or plain "wmake" for release.
# DBGPRINT = 1

!ifdef DBGPRINT
FLAGS += -DDBGPRINT
DBGFILE = file dbgprint.obj
DBGFILE32 = file dbgprint32.obj
!else
DBGFILE =
DBGFILE32 =
!endif

CFLAGS = -q -wx -s -zu -zls -DHWBLT
CFLAGS32 = -q -wx -s -zls -mf -DVXD32 -fpi87 -ei -oeatxhn
CC = wcc
CC32 = wcc386

CFLAGS   += -6 -fp6
CFLAGS32 += -6s -fp6

!ifdef DBGPRINT
CFLAGS   += -DCOM2
CFLAGS32 += -DCOM1
!else
CFLAGS32 += -d0
!endif

DISPLAY_DRIVER_RC = wrc -q $(DRIVER).res $@ && .\$(FIXLINK_EXE) -40 $@

all : $(DRIVER).drv $(DRIVER).vxd

# Object files: PM16 RING-3
dbgprint.obj : src/dbgprint.c .autodepend
	$(CC) $(CFLAGS) -zW $(FLAGS) $<

dibcall.obj : src/dibcall.c .autodepend
	$(CC) $(CFLAGS) -zW $(INCS) $(FLAGS) $<

dibthunk.obj : src/dibthunk.asm
	wasm -q -DHWBLT $(FLAGS) $<

dddrv.obj : src/dddrv.c .autodepend
	$(CC) $(CFLAGS) -zW $(INCS) $(FLAGS) $<

drvlib.obj: src/drvlib.c .autodepend
	$(CC) $(CFLAGS) -zW $(INCS) $(FLAGS) $<

enable.obj : src/enable.c .autodepend
	$(CC) $(CFLAGS) -zW $(INCS) $(FLAGS) $<

init.obj : src/init.c .autodepend
	$(CC) $(CFLAGS) -zW $(INCS) $(FLAGS) $<

control.obj : src/control.c .autodepend
	$(CC) $(CFLAGS) -zW $(INCS) $(FLAGS) $<

pm16_calls_herc.obj : src/pm16_calls_herc.c .autodepend
	$(CC) $(CFLAGS) -zW $(INCS) $(FLAGS) $<

palette.obj : src/palette.c .autodepend
	$(CC) $(CFLAGS) -zW $(INCS) $(FLAGS) $<

sswhook.obj : src/sswhook.asm
	wasm -q $(FLAGS) $<

modes_herc.obj : src/modes_herc.c .autodepend
	$(CC) $(CFLAGS) -zW $(INCS) $(FLAGS) $<

scrsw_herc.obj : src/scrsw_herc.c .autodepend
	$(CC) $(CFLAGS) -zW $(INCS) $(FLAGS) $<

# Object files: PM32 RING-0

dbgprint32.obj : src/dbgprint32.c .autodepend
	$(CC32) $(CFLAGS32) $(FLAGS) $<

vxd_fbhda.obj : src/vxd_fbhda.c .autodepend
	$(CC32) $(CFLAGS32) $(INCS) $(FLAGS) $<

vxd_lib.obj : src/vxd_lib.c .autodepend
	$(CC32) $(CFLAGS32) $(INCS) $(FLAGS) $<

vxd_main_herc.obj : src/vxd_main_herc.c .autodepend
	$(CC32) $(CFLAGS32) $(INCS) $(FLAGS) $<

vxd_herc.obj : src/vxd_herc.c .autodepend
	$(CC32) $(CFLAGS32) $(INCS) $(FLAGS) $<

vxd_vdd_herc.obj : src/vxd_vdd_herc.c .autodepend
	$(CC32) $(CFLAGS32) $(INCS) $(FLAGS) $<

vxd_mouse.obj : src/vxd_mouse.c .autodepend
	$(CC32) $(CFLAGS32) $(INCS) $(FLAGS) $<

vxd_halloc.obj : src/vxd_halloc.c .autodepend
	$(CC32) $(CFLAGS32) $(INCS) $(FLAGS) $<

vxd_wram.obj : src/vxd_wram.c .autodepend
	$(CC32) $(CFLAGS32) $(INCS) $(FLAGS) $<

vxd_async.obj : src/vxd_async.c .autodepend
	$(CC32) $(CFLAGS32) $(INCS) $(FLAGS) $<

# Resources
$(DRIVER).res : src/res/hercmini.rc src/res/colortab.bin src/res/config.bin src/res/fonts.bin src/res/fonts120.bin .autodepend
	wrc -q -r -ad -bt=windows -fo=$@ -Isrc\res -Isrc -I$(%WATCOM)/h/win $(FLAGS) src/res/hercmini.rc

src/res/colortab.bin : src/res/colortab.c
	wcc -q $(INCS) $<
	wlink op quiet disable 1014, 1023 name $@ sys dos output raw file colortab.obj

src/res/config.bin : src/res/config.c
	wcc -q $(INCS) $<
	wlink op quiet disable 1014, 1023 name $@ sys dos output raw file config.obj

src/res/fonts.bin : src/res/fonts.c .autodepend
	wcc -q $(INCS) $<
	wlink op quiet disable 1014, 1023 name $@ sys dos output raw file fonts.obj

src/res/fonts120.bin : src/res/fonts120.c .autodepend
	wcc -q $(INCS) $<
	wlink op quiet disable 1014, 1023 name $@ sys dos output raw file fonts120.obj

# Libraries
dibeng.lib : src/ddk/dibeng.lbc
	wlib -b -q -n -fo -ii @$< $@

# Fixer
$(FIXLINK_EXE): src/fixlink/fixlink.c
	$(FIXLINK_CC)

$(DRIVER).drv : $(DRIVER).res dibeng.lib $(FIXLINK_EXE) dbgprint.obj &
               dibcall.obj dibthunk.obj dddrv.obj drvlib.obj enable.obj &
               init.obj control.obj pm16_calls_herc.obj palette.obj &
               sswhook.obj modes_herc.obj scrsw_herc.obj
	wlink op quiet, start=DriverInit_ disable 2055 $(DBGFILE) @<<display.lnk
system windows dll initglobal
file dibcall.obj
file dibthunk.obj
file dddrv.obj
file drvlib.obj
file enable.obj
file init.obj
file control.obj
file pm16_calls_herc.obj
file palette.obj
file sswhook.obj
file modes_herc.obj
file scrsw_herc.obj
name $(DRIVER).drv
option map=$(DRIVER).map
library dibeng.lib
library clibs.lib
option modname=DISPLAY
option description 'DISPLAY : 100, 96, 96 : DIB Engine based Mini display driver.'
option oneautodata
segment type data preload fixed
segment '_TEXT'  preload shared
segment '_INIT'  preload moveable
export BitBlt.1
export ColorInfo.2
export Control.3
export Disable.4
export Enable.5
export EnumDFonts.6
export EnumObj.7
export Output.8
export Pixel.9
export RealizeObject.10
export StrBlt.11
export ScanLR.12
export DeviceMode.13
export ExtTextOut.14
export GetCharWidth.15
export DeviceBitmap.16
export FastBorder.17
export SetAttribute.18
export DibBlt.19
export CreateDIBitmap.20
export DibToDevice.21
export SetPalette.22
export GetPalette.23
export SetPaletteTranslate.24
export GetPaletteTranslate.25
export UpdateColors.26
export StretchBlt.27
export StretchDIBits.28
export SelectBitmap.29
export BitmapBits.30
export ReEnable.31
export DDIGammaRamp.32
export Inquire.101
export SetCursor.102
export MoveCursor.103
export CheckCursor.104
export GetDriverResourceID.450
export UserRepaintDisable.500
export ValidateMode.700
import GlobalSmartPageLock  KERNEL.230
<<
	$(DISPLAY_DRIVER_RC)

$(DRIVER).vxd : $(FIXLINK_EXE) dbgprint32.obj &
               vxd_main_herc.obj vxd_fbhda.obj vxd_lib.obj vxd_herc.obj &
               vxd_vdd_herc.obj vxd_mouse.obj vxd_halloc.obj &
               vxd_wram.obj vxd_async.obj
	wlink op quiet $(DBGFILE32) @<<display.lnk
system win_vxd dynamic
option map=$(DRIVER)_vxd.map
option nodefaultlibs
name $(DRIVER).vxd
file vxd_main_herc.obj
file vxd_fbhda.obj
file vxd_lib.obj
file vxd_herc.obj
file vxd_vdd_herc.obj
file vxd_mouse.obj
file vxd_halloc.obj
file vxd_wram.obj
file vxd_async.obj
segment '_TEXT'  PRELOAD NONDISCARDABLE
segment '_DATA'  PRELOAD NONDISCARDABLE
segment 'CONST'  PRELOAD NONDISCARDABLE
segment 'CONST2' PRELOAD NONDISCARDABLE
segment '_BSS'   PRELOAD NONDISCARDABLE
export VXD_DDB.1
<<
	.\$(FIXLINK_EXE) -vxd32 $@

# Cleanup
clean : .symbolic
    rm *.obj
    rm *.err
    rm *.lib
    rm *.drv
    rm *.vxd
    rm *.map
    rm *.res
    rm src/res/*.obj
    rm src/res/*.bin
    -rm -f $(FIXLINK_EXE)
