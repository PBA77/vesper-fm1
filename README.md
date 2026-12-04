# Vesper for M-VAVE FM-1

Turn a held chord into a bowed string, a cloud of grains or a ringing metal plate. **Vesper** is a two-layer, four-note paraphonic synthesizer for the M-VAVE FM-1. Pick any two of its 32 presets, play them from the same keys and move between them with the A/B control. The entire sound comes from the hardware.

**[Download the installer kit · v0.9](https://github.com/PBA77/vesper-fm1/releases/download/v0.9/vesper-fm1-installer.zip)**　·　[ROM only](https://github.com/PBA77/vesper-fm1/releases/download/v0.9/vesper-0.9.fwsc)　·　[Installation guide](docs/INSTALL.md)　·　[Instrukcja po polsku](docs/PL.md)

<p align="center">
  <img src="docs/images/layers.png" width="30%" alt="FM-1 showing Cinder Cello and Tape Lantern on the Layers page">
  <img src="docs/images/effect.png" width="30%" alt="FM-1 showing the shared output effect controls">
  <img src="docs/images/filter.png" width="30%" alt="FM-1 showing low cut, cutoff, resonance and drive">
</p>

## Hear the instrument

Press play on a waveform to hear the recording. The first five performances are stereo captures from the FM-1 with its onboard effects. The last two show how the instrument sits in a Logic Pro arrangement.

**Coil Resonance** · 1:00 · A 126 BPM acid loop. Listen to the resonant filter open on the accents between 0:19 and 0:31. [Download MP3](https://github.com/PBA77/vesper-fm1/releases/download/v0.9/coil-resonance.mp3)

https://github.com/user-attachments/assets/cae869fb-49ed-4418-af7e-66ea41a3fe46

**Magnetic Undertow** · 1:00 · Cinder Cello and Tape Lantern play a low seven-eighth-note pulse under a sustained upper line. [Download MP3](https://github.com/PBA77/vesper-fm1/releases/download/v0.9/magnetic-undertow-clear.mp3)

https://github.com/user-attachments/assets/89a1120a-25b4-4dd0-8eeb-635c73a5b5b9

<details>
<summary><strong>Three more hardware performances</strong> · Blackwater Beacon, Obsidian Relay, Halo Below Ice</summary>

**Blackwater Beacon** · 1:00 · Low Deep Mooring notes and a sparse Glass Needles figure ring into Dark Hall.

https://github.com/user-attachments/assets/fd2468b0-3250-403c-a5a0-00565bc81c65

**Obsidian Relay** · 1:00 · Basalt Organ and Pulse Lattice leave gaps for the tempo-synced Shatter repeats.

https://github.com/user-attachments/assets/571f2ad7-7c1a-49cb-a1c8-c733d91348e9

**Halo Below Ice** · 1:00 · Velvet Eclipse and Salt Chimes build suspended chords above a slow bass heartbeat.

https://github.com/user-attachments/assets/7b088e41-60ba-4021-af0f-ef977abf2b34

</details>

<details>
<summary><strong>Two Logic Pro arrangements</strong> · Sunken Observatory, Stillwater</summary>

**Sunken Observatory** · 0:58 · Layered hardware takes, cinematic percussion and Logic effects.

https://github.com/user-attachments/assets/82d4a24e-c4a6-4911-a109-e7e0b32c66bd

**Stillwater** · 1:36 · A single chord unfolds across bowed, low and airy Vesper parts with a slow percussion pulse.

https://github.com/user-attachments/assets/0cef5ee8-2056-43e7-b641-ce5388d23bea

</details>

### Five single notes

One key press per clip, played on firmware 0.9 at MIDI velocity 98. Each recording isolates one factory preset on layer A, includes its own effect tail and uses a fixed playback gain. Notes are named with middle C as C4.

<details open>
<summary><strong>Hear the five presets</strong></summary>

**Deep Mooring** · C3 · A low drone held for 3.8 seconds.

https://github.com/user-attachments/assets/328962dc-752e-4d32-aef6-d86fb2ca9676

**Glass Needles** · A4 · A quarter-second strike with a long tape tail.

https://github.com/user-attachments/assets/0e5825b8-4eb7-43b4-bc7b-44a05d5da5f9

**Cinder Cello** · F3 · A bowed note held for just over three seconds.

https://github.com/user-attachments/assets/6c99bc4b-04d2-49e4-b9da-e44e0c94fdcf

**Pulse Lattice** · D3 · One held note feeds the rhythmic Shatter effect.

https://github.com/user-attachments/assets/d7b51f55-34e9-491d-970f-29515c7b5672

**Salt Chimes** · C5 · A short high chime rings into Dark Hall.

https://github.com/user-attachments/assets/e539d259-dec9-4d24-966e-dedf67ebe841

</details>

## Install and play

1. **Back up your FM-1** if you want to restore the previous firmware and its saved sounds. A full backup belongs to that particular unit. [M-Flasher](https://github.com/jvitkauskas/m-flasher)
2. **Download and extract the installer kit.** It contains the ready-to-flash ROM and the USB-MIDI installer. Connect the powered FM-1 with a USB data cable and close other MIDI apps.
3. **Run the installer.** With Python 3.11 or 3.12 installed, open `Install.cmd` on Windows or run `sh Install.command` in the extracted folder on macOS or Linux. Check the displayed device, confirm with **y**, and keep it connected until the installer verifies **FM-1_849** after restart. [Detailed steps and recovery](docs/INSTALL.md)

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

**Release check.** Version 0.9 was installed on a physical FM-1. With four notes, both layers, active filters and all four output modes exercised, peak DSP load was **69.7%** with zero audio overruns. [Release and checksums](https://github.com/PBA77/vesper-fm1/releases/tag/v0.9)

## Credits and license

Vesper builds on the Dinghy, Felucca and SLOOP FM-1 platform. The firmware and editor are open source under GPL-3.0-only. [License](LICENSE) · [Contributors and third-party notices](LICENSING.md)
