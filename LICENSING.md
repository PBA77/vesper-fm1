# Licenses and credits

Vesper firmware, the Vesper TI frontend and the project tools are distributed under **GPL-3.0-only**. The Vesper synthesis engine, bank, panel artwork and TI interface are part of this project. The complete corresponding source for each firmware release is the Git tag of that release. [GNU GPL version 3](LICENSE)

## FM-1 platform

Vesper uses the Dinghy platform derived from Felucca and SLOOP. The FM-1 platform and build tools retain their original file notices. This distribution adapts the build, USB configuration and packaging for Vesper. [Dinghy base revision](https://github.com/zvenson/dinghy/tree/ea1b6bf5973b11f9b4b806d08155602aaa0b505e)

| Contribution | Attribution |
| --- | --- |
| Hardware abstraction, loader, startup, linker script, USB, recovery, LCD and build tools | Copyright © 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments, with SLOOP changes by isod89. [Felucca](https://github.com/hugelton/Felucca) · [SLOOP](https://github.com/isod89/sloop-fm1) |
| Platform wiring, host simulator, storage, LCD idle handling and update screen | zvenson, Dinghy and OberVave. The loader screen draws on the Skiff implementation by illuminus5. [Skiff](https://github.com/illuminus5/skiff) |
| Shared board-layer and installer changes | Copyright © 2026 M. Geisler (genkigenki/makkuro). [SLOOP SMK port](https://github.com/genkigenki/sloop-fm1/tree/smk37) |
| TRS MIDI input | Felucca implementation as carried by sloopDX, with the ring read from Felucca Salt 0.9-salt14 by ChanceTheMaker, identified by keremimo. |
| Second CPU, power and memory protection | Clipper, SLOOP and X0X work by Charles Vestal based on Melodee by Kerem Kilic, GPL-3.0-only. |

## Other components

- The embedded Terminus 8×16 font uses SIL Open Font License 1.1. [Font license](assets/fonts/Terminus-LICENSE.txt)
- The firmware package incorporates three inputs from JieLi's AC79 SDK, `uboot.boot`, `cfg_tool.bin` and `eq_cfg_hw.bin`. The build reads these files from a separate SDK checkout. [Upstream SDK](https://gitee.com/Jieli-Tech/fw-AC79_AIoT_SDK) · [Apache License 2.0](assets/Apache-2.0.txt)
- The optional macOS plugin build fetches Apple AudioUnitSDK 1.4.0 at a pinned revision and copies the upstream license into the component. [AudioUnitSDK](https://github.com/apple/AudioUnitSDK/tree/bd98b31feff57a15989fcfab4cd86dc63382b1ac)

M-VAVE and FM-1 are names of their respective owners. Vesper is a community firmware project.
