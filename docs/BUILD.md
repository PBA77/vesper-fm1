# Build Vesper 1.2 (test firmware)

The firmware builds on x86-64 Linux, or on macOS with Docker running and linux/amd64 containers enabled. The ROM installer works independently of these developer tools.

## Firmware

From the repository root, install Pillow in a virtual environment and fetch JieLi's toolchain and the tagged AC79 SDK. The reference 1.1 release used Pillow 13.0.0 and toolchain distribution `jieli-linux-toolchains-20260730.1`.

```sh
python3 -m venv .venv
. .venv/bin/activate
python -m pip install Pillow==13.0.0
./tools/get_toolchain.sh
git clone --depth 1 --branch AC79NN_SDK_V1.2.1_2023-12-13 \
  https://gitee.com/Jieli-Tech/fw-AC79_AIoT_SDK.git "$HOME/fw-AC79_AIoT_SDK"
./build.sh --release 1.2
```

The result is `build/vesper/vesper-1.2.fwsc`. The build reports the application and loader sizes, checks the RAM section and scans for out-of-layer register access. It checks the hashes of the three SDK files used in the package. Override `JIELI_TOOLCHAIN` and `AC79_SDK` for existing local copies. The 1.2 test package identifies itself as `FM-1_842`.

## Vesper TI for Logic Pro

On macOS install Xcode Command Line Tools, then run:

```sh
./vesper/au/build.sh
mkdir -p "$HOME/Library/Audio/Plug-Ins/Components"
ditto 'build/vesper/ti/Vesper TI.component' "$HOME/Library/Audio/Plug-Ins/Components/Vesper TI.component"
```

The script builds a universal Audio Unit and an optional standalone audio receiver. It pins the Apple AudioUnitSDK revision and ad-hoc signs the local builds. Restart Logic and choose **AU Instruments → PWM → Vesper TI → Stereo**.

For stereo audio through Logic, select **Vesper FM-1** as the audio input, keep your normal output, and create a stereo audio track on **Input 1–2**. Enable input monitoring, set its output to **No Output**, then select that audio track in the instrument’s **Side Chain** menu. Vesper TI sends notes and parameter changes over USB MIDI. Leave the receiver app closed for this routing. For this release the side-chain setup was tested at 44.1 kHz with a 256-sample buffer.

## Check the sound engine and scene controls

A native C compiler, Python and Pillow suffice for these checks. Run from the repository root.

```sh
sh tests/sound_checks.sh
```

The host renders four struck programs, checks their decay and repeats a note over a held bass. The filter test measures block-rate sidebands and resonant distortion and checks silence and bypass. Scene tests exercise the panel, FX Lock and recovery from an interrupted save.

## Check the installer

```sh
python3 tests/install_test.py
```

This runs the simulated USB-MIDI update tests. To check a connected FM-1 without writing, run `python3 tools/fm1_install.py --info` in an environment with the packages from `install/requirements.txt`.

After building firmware 1.2, run `python3 tools/installer_kit.py` to validate the ROM and assemble the end-user kit in `dist/`.
