# CGA9x

**Windows 95 on a CGA card.**

Windows 95 has no driver for IBM's Color/Graphics Adapter. This is one. It gives you the Windows 95 desktop in 640×200, black and white.

![Solitaire on Windows 95 with a CGA card](docs/solitaire.png)

I needed it for [XT386](https://github.com/chillware/XT386), which runs Windows 95 on an IBM PC XT. It also works on an ordinary 386 with a CGA card.

## What you need

- A PC with an IBM CGA or compatible card.
- Windows for Workgroups 3.11, already running on that card.
- The full version of Windows 95 on thirteen floppies.
- Microsoft's CGA driver disk for Windows 3.1, from the Windows Driver Library. It has the fonts that keep text readable.

## Install

1. Download the driver from [Releases](https://github.com/chillware/cga9x/releases).
2. Follow the [installation guide](INSTALL.md).

## What to expect

- **No MS-DOS Prompt window.** Windows says there is not enough memory.
- **Setup scrambles the screen once.** The guide shows how to fix it.
- **Some lines are merged.** Windows draws 224 lines and the card shows 200, so 24 pairs of lines share a row. Parts of the picture can shift by one line.

Tested in [86Box](https://86box.net) only, on a 386 and on an XT running XT386. Not tested on a real CGA card, on clones with 32 KB of memory, or with Windows 98.

| Setup | Desktop | Display Properties |
|---|---|---|
| ![Setup](docs/setup.png) | ![Desktop](docs/desktop.png) | ![Display Properties](docs/properties.png) |

## Build it yourself

With [Open Watcom](https://openwatcom.org/) 1.9 set up, run `wmake`. It creates `cga9x.drv` and `cga9x.vxd`.

## How it works

Windows draws into a black-and-white picture in ordinary memory. The driver copies the lines that changed to the CGA card. If a big change would hide something, it chooses which lines to merge again and redraws the screen.

## Credits

CGA9x is a port of [Herc9x](https://github.com/FalconFour/Herc9x) by FalconFour. That is based on [VMDisp9x](https://github.com/JHRobotics/vmdisp9x) by Jaroslav Hensl, which is based on a [display driver](http://www.os2museum.com/wp/windows-9x-video-minidriver-hd/) by Michal Necasek.

I don't write code. OpenAI's Codex wrote the CGA port and Anthropic's Claude reviewed it.

[MIT licensed](LICENSE). See [third-party files](THIRD_PARTY.md). Not affiliated with Microsoft.
