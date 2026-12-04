# Vesper for M-VAVE FM-1

Turn a held chord into a bowed string, a cloud of grains or a ringing metal plate. **Vesper** is a two-layer, four-note paraphonic synthesizer for the M-VAVE FM-1. Pick any two of its 32 presets, play them from the same keys and move between them with the A/B control. The entire sound comes from the hardware.

**[Download the installer kit · v0.9](https://github.com/PBA77/vesper-fm1/releases/download/v0.9/vesper-fm1-installer.zip)**　·　[ROM only](https://github.com/PBA77/vesper-fm1/releases/download/v0.9/vesper-0.9.fwsc)　·　[Installation guide](docs/INSTALL.md)　·　[Instrukcja po polsku](docs/PL.md)

<p align="center">
  <img src="docs/images/layers.png" width="30%" alt="FM-1 showing Cinder Cello and Tape Lantern on the Layers page">
  <img src="docs/images/effect.png" width="30%" alt="FM-1 showing the shared output effect controls">
  <img src="docs/images/filter.png" width="30%" alt="FM-1 showing low cut, cutoff, resonance and drive">
</p>

## Hear the instrument

Both tracks are one-minute stereo performances recorded directly from the FM-1 over USB. The previews use the onboard effects and a fixed playback gain.

| Recording | What to listen for |
| --- | --- |
| [Coil Resonance · MP3](https://github.com/PBA77/vesper-fm1/releases/download/v0.9/coil-resonance.mp3) | An acid bass line at 126 BPM. Between 0:19 and 0:31 the resonant filter opens across the accents. |
| [Magnetic Undertow · MP3](https://github.com/PBA77/vesper-fm1/releases/download/v0.9/magnetic-undertow-clear.mp3) | Cinder Cello and Tape Lantern move under a sustained upper line. The stereo motion comes from the resonators, grains and tape returns. |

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
