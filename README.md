# Vesper for M-VAVE FM-1

Turn a held chord into a bowed string, a cloud of grains or a ringing metal plate. **Vesper** is a two-layer, four-note paraphonic synthesizer for the M-VAVE FM-1. Pick any two of its 32 presets, play them from the same keys and move between them with the A/B control. The entire sound comes from the hardware.

**[Download the installer kit · v1.3](https://github.com/PBA77/vesper-fm1/releases/download/v1.3/vesper-fm1-installer.zip)**　·　[ROM only](https://github.com/PBA77/vesper-fm1/releases/download/v1.3/vesper-1.3.fwsc)　·　[Installation guide](docs/INSTALL.md)　·　[Instrukcja po polsku](docs/PL.md)

Version 1.3 smooths the peaks of resonant filter sweeps. It also includes per-note decay on four struck sounds and a **SAVE** page with four user scenes. Try **SAVE → Wood & Bow → SEL**, then sweep the A/B mix from Hollow Marimba to Cinder Cello. [Controls and scenes](docs/CONTROLS.md) · [Build the firmware](docs/BUILD.md)

<p align="center">
  <img src="docs/images/layers.png" width="30%" alt="FM-1 showing Cinder Cello and Tape Lantern on the Layers page">
  <img src="docs/images/effect.png" width="30%" alt="FM-1 showing the shared output effect controls">
  <img src="docs/images/filter.png" width="30%" alt="FM-1 showing low cut, cutoff, resonance and drive">
</p>

## Hear the instrument

**Vesper live · 1:23.** Coil Resonance opens the film with a 126 BPM acid bass line. The opening 21 seconds pair firmware 1.3’s 4× drive with rounded filter accents and tied slide notes. The LCD follows the cutoff and resonance of the recorded phrase. At 0:21, Glass Needles leaves space for tape-speed bends between notes. At 0:36, Basalt Organ changes the spacing of its Shatter echoes and chops their tails. At 0:54, the **Layers** screen shows Iron Tide blending into Porcelain Wire. Both presets play the same repeating notes with one shared effect while the A/B mix moves from 0 to 127 over 14 seconds.

Stereo audio was recorded directly from the FM-1 over USB. The enlarged LCD is rendered by the firmware from the same MIDI performance.

https://github.com/user-attachments/assets/07e1dbc0-7db2-4329-abf2-7981c5ee4616

Expand a collection, choose a title and press play here. Use the speaker icon for sound. For continuous playback, [open the playlist](https://pba77.github.io/vesper-fm1/).

<details>
<summary><strong>Demos · 6 hardware performances and 2 Logic Pro arrangements</strong></summary>

<details>
<summary>Coil Resonance · v1.3 · 4× DRIVE · 1:00</summary>

https://github.com/user-attachments/assets/413616a4-5b31-454f-9e7a-d4474613c8f5

</details>

<details>
<summary>Fault Line Morph · v1.3 · 1:00</summary>

https://github.com/user-attachments/assets/5e7e176c-6b87-4482-b9a1-04d0c3241618

</details>

<details>
<summary>Magnetic Undertow · v1.3 · 1:00</summary>

https://github.com/user-attachments/assets/e4775cbd-e10a-41af-9452-3736e2f99cee

</details>

<details>
<summary>Blackwater Beacon · 1:00</summary>

https://github.com/user-attachments/assets/fd2468b0-3250-403c-a5a0-00565bc81c65

</details>

<details>
<summary>Obsidian Relay · 1:00</summary>

https://github.com/user-attachments/assets/571f2ad7-7c1a-49cb-a1c8-c733d91348e9

</details>

<details>
<summary>Halo Below Ice · 1:00</summary>

https://github.com/user-attachments/assets/7b088e41-60ba-4021-af0f-ef977abf2b34

</details>

<details>
<summary>Sunken Observatory · 0:58</summary>

https://github.com/user-attachments/assets/82d4a24e-c4a6-4911-a109-e7e0b32c66bd

</details>

<details>
<summary>Stillwater · 1:36</summary>

https://github.com/user-attachments/assets/0cef5ee8-2056-43e7-b641-ce5388d23bea

</details>

</details>

<details>
<summary><strong>Single notes · 5 factory presets</strong></summary>

<details>
<summary>Deep Mooring · C3</summary>

https://github.com/user-attachments/assets/328962dc-752e-4d32-aef6-d86fb2ca9676

</details>

<details>
<summary>Glass Needles · A4</summary>

https://github.com/user-attachments/assets/0e5825b8-4eb7-43b4-bc7b-44a05d5da5f9

</details>

<details>
<summary>Cinder Cello · F3</summary>

https://github.com/user-attachments/assets/6c99bc4b-04d2-49e4-b9da-e44e0c94fdcf

</details>

<details>
<summary>Pulse Lattice · D3</summary>

https://github.com/user-attachments/assets/d7b51f55-34e9-491d-970f-29515c7b5672

</details>

<details>
<summary>Salt Chimes · C5</summary>

https://github.com/user-attachments/assets/e539d259-dec9-4d24-966e-dedf67ebe841

</details>

</details>

## Install and play

1. **Back up your FM-1** if you want to restore the previous firmware and its saved sounds. A full backup belongs to that particular unit. [M-Flasher](https://github.com/jvitkauskas/m-flasher)
2. **Download and extract the installer kit.** It contains the ready-to-flash ROM and the USB-MIDI installer. Connect the powered FM-1 with a USB data cable and close other MIDI apps.
3. **Run the installer.** With Python 3.11 or 3.12 installed, open `Install.cmd` on Windows or run `sh Install.command` in the extracted folder on macOS or Linux. Check the displayed device, confirm with **y**, and keep it connected until the installer verifies **FM-1_843** after restart. [Detailed steps and recovery](docs/INSTALL.md)

**Try this first.** Press **ARP** to open **LAYERS**. Choose **Cinder Cello** for A and **Tape Lantern** for B. Hold a low fifth and slowly turn knob 3 from A to B. Press **GLO**, select **TAPE** with the selector, then turn **SPEED** while a repeat is ringing. Press **GLO** again to reach the master filter.

## Inside Vesper

Each core renders one layer. Each layer has its own envelope, FM oscillators, noise exciter, three coupled resonators and four grain streams. The resonators follow the lowest held note. Both layers keep evolving as you move the A/B mix, including at the ends of its travel.

```text
Keys / MIDI / 8-step sequencer
             ├── A · FM voice → resonators & grains ──┐
             └── B · FM voice → resonators & grains ──┤
                                                    A/B mix
                                                       ↓
                              Drive + resonant low-pass filter
                                                       ↓
                                    Tape / Dark Hall / Shatter
                                                       ↓
                                     Low cut → stereo output
```

| On the panel | What you can change |
| --- | --- |
| **ARP / LAYERS** | Preset A, preset B, blend and the layer being edited |
| **HOME · FX · ENV** | FM depth, grains, resonator tuning and feedback, damping, stereo field and envelope |
| **SEQ** | Eight steps with independent notes and motion accents, plus tempo and gate |
| **GLO** | Shared output effect. Press again for **LOW CUT**, **CUTOFF**, **RESO** and **DRIVE** |

USB carries MIDI in both directions and the stereo hardware audio return. For Logic Pro, the optional **Vesper TI** Audio Unit reads the bank from the module and controls both layers. The synth also plays standalone. [Controls and MIDI map](docs/CONTROLS.md) · [Logic setup](docs/BUILD.md#vesper-ti-for-logic-pro)

## Find your way through the source

| Start here | What lives there |
| --- | --- |
| [Preset bank](vesper/presets.def) | All 32 patches, their acoustic character, initial macro values and shared FX defaults |
| [Layer DSP](vesper/dsp.h) | Oscillators, envelopes, resonators and granular delay lines |
| [Master filter](vesper/master_filter.h) · [Output effects](vesper/output_fx.h) | Resonant low-pass, drive, final low cut, tape, dark hall and rhythmic delay |
| [Instrument and panel](vesper/app.c) | Dual-core rendering, A/B mix, MIDI, sequencer and display |
| [FM-1 platform](firmware) · [Build and install tools](tools) | Hardware I/O, update loader and firmware packaging |
| [Vesper TI](vesper/au) | macOS Audio Unit and optional audio receiver |

To edit a sound, start with its row in the preset bank. To change how all sounds respond to excitation or feedback, start with the layer DSP. [Build from source](docs/BUILD.md)

**Release check.** Version 1.3 was installed on a physical FM-1. With four notes, both layers, active filters and all four output modes exercised, peak DSP load was **70.28%** with zero audio overruns. [Release and checksums](https://github.com/PBA77/vesper-fm1/releases/tag/v1.3)

## Credits and license

Vesper builds on the Dinghy, Felucca and SLOOP FM-1 platform. The firmware and editor are open source under GPL-3.0-only. [License](LICENSE) · [Contributors and third-party notices](LICENSING.md)
