# Install Windows 95 on CGA

You start Windows 95 Setup from inside Windows 3.11, then install the driver at the first restart.

You need MS-DOS 6.22 in `C:\DOS` and Windows for Workgroups 3.11 in `C:\WINDOWS`, already running on Microsoft's CGA driver.

## 1. Make a driver floppy

Copy these nine files to a blank floppy:

| From | Files |
|---|---|
| CGA9x | `CGA9X.DRV`, `CGA9X.VXD` |
| Microsoft's CGA driver disk | `CGASYS.FON`, `CGAFIX.FON`, `CGAOEM.FON`, `SSERIFA.FON`, `SERIFA.FON`, `COURA.FON`, `SYMBOLA.FON` |

## 2. Run Windows 95 Setup

1. In Windows 3.11, close every MS-DOS Prompt window.
2. Insert Windows 95 disk 1. Choose **File > Run** and enter `A:\SETUP.EXE`.
3. Keep the suggested choices, except:
   - **License Agreement:** press Tab to reach **Yes**, if you accept.
   - **Setup Options:** choose **Custom**.
   - **Optional devices:** leave all of them empty. The list scrolls.
   - **Get Connected:** leave all three empty.
   - **Startup Disk:** choose **No**.
4. **Computer Settings** should show **CGA** as the display.
5. Change disks when asked. **On XT386, wait one to five minutes after each change.**
6. If **Cannot Write to Disk** appears, choose **Continue**.
7. At **Finishing Setup**, take out the floppy and choose **Finish**.

The bottoms of some windows don't fit on the screen. Press Enter to use the default button.

### If the screen turns to garbage

This happens while Setup looks for hardware. Setup is still running.

1. Press **Ctrl+Esc**, select **Program Manager** and press Enter.
2. Press **Alt+F**, then **R**.
3. Type `C:\DOS\COMMAND.COM` and press Enter. A DOS screen appears and the picture is clear again.
4. Type `SET COMSPEC=C:\DOS\COMMAND.COM` and press Enter.
5. Press **Ctrl+Esc** and switch to **Windows 95 Setup**. Leave the DOS window open.

## 3. Install the driver

1. When **Starting Windows 95** appears, press **F8**. Choose **Command prompt only**.
2. Insert the driver floppy.
3. Save copies of two files:
   ```
   COPY C:\WINDOWS\SYSTEM.INI C:\WINDOWS\SYS_CGA.BAK
   COPY C:\WINDOWS\WIN.INI C:\WINDOWS\WIN_CGA.BAK
   ```
4. Copy the driver and fonts. Answer `Y` if asked to overwrite.
   ```
   COPY A:\CGA9X.DRV C:\WINDOWS\SYSTEM
   COPY A:\CGA9X.VXD C:\WINDOWS\SYSTEM
   COPY A:\CGASYS.FON C:\WINDOWS\SYSTEM
   COPY A:\CGAFIX.FON C:\WINDOWS\SYSTEM
   COPY A:\CGAOEM.FON C:\WINDOWS\SYSTEM
   IF NOT EXIST C:\WINDOWS\FONTS\NUL MD C:\WINDOWS\FONTS
   COPY A:\SSERIFA.FON C:\WINDOWS\FONTS
   COPY A:\SERIFA.FON C:\WINDOWS\FONTS
   COPY A:\COURA.FON C:\WINDOWS\FONTS
   COPY A:\SYMBOLA.FON C:\WINDOWS\FONTS
   ```
5. Run `C:\WINDOWS\COMMAND\EDIT.COM C:\WINDOWS\SYSTEM.INI`. Set these lines in these sections:
   ```ini
   [boot]
   display.drv=cga9x.drv
   fonts.fon=cgasys.fon
   fixedfon.fon=cgafix.fon
   oemfonts.fon=cgaoem.fon

   [386Enh]
   display=*vdd,*vflatd
   device=cga9x.vxd

   [display]
   x_resolution=640
   y_resolution=224
   bpp=1
   IgnoreRegistry=1
   ```
   If `[386Enh]` already has a line starting with `display=`, replace it.
6. Run `C:\WINDOWS\COMMAND\EDIT.COM C:\WINDOWS\WIN.INI`. Add these lines to `[fonts]`:
   ```ini
   MS Sans Serif 8,10,12,14,18,24 (CGA res)=sserifa.fon
   MS Serif 8,10,12,14,18,24 (CGA res)=serifa.fon
   Courier 10,12,15 (CGA res)=coura.fon
   Symbol 8,10,12,14,18,24 (CGA res)=symbola.fon
   ```
7. Run `C:\WINDOWS\COMMAND\EDIT.COM C:\CGA48.REG`. Enter this and save it:
   ```reg
   REGEDIT4

   [HKEY_CURRENT_CONFIG\Display\Settings]
   "DPILogicalX"="96"
   "DPILogicalY"="48"
   "DPIPhysicalX"="96"
   "DPIPhysicalY"="48"
   ```
8. Take out the floppy and type `WIN`.

## 4. First start

- **Date and time:** press Enter.
- **Windows Startup**, if it appears: choose **No**.
- **Welcome to Windows:** press Esc. On an ordinary 386, press Alt+F4.

A HERCVXD warning about "VDD service E" means the `display=` line in `[386Enh]` is wrong. Fix it with step 3.5.

## 5. Make everything fit

1. Choose **Start > Run** and enter `REGEDIT C:\CGA48.REG`. Choose **OK**.
2. Restart Windows.
3. Right-click the taskbar and choose **Properties**. Turn on **Auto hide** and **Show small icons in Start menu**.

## Good to know

- **Going back:** start with **Command prompt only** and copy the two `.BAK` files over `SYSTEM.INI` and `WIN.INI`.
- **F8 doesn't work?** Before Setup copies files, open a full-screen MS-DOS Prompt in Windows 3.11. At **Finishing Setup**, switch to it and do steps 3.2 to 3.7. Take out the floppy, type `EXIT`, and choose **Finish**.
- **86Box:** set the CGA card's display type to **Color (IBM 5153)**, or the picture is amber.
- **Other heights:** `y_resolution` can also be 200, 240, 320 or 480. Taller desktops merge more lines. At 480 everything fits but text is hard to read.
