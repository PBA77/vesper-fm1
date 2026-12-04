# Install Vesper on the FM-1

Use the **M-VAVE FM-1** desktop synthesizer, a USB **data** cable and a computer with Python 3.11 or 3.12. The starter downloads two MIDI libraries on first use. Vesper runs on the hardware after installation. [Download the stable 1.1 installer](https://github.com/PBA77/vesper-fm1/releases/download/v1.1/vesper-fm1-installer.zip)

1. Installing Vesper replaces the firmware on the instrument. If you want to restore the previous firmware **and its saved data**, first make a full flash backup for your own unit. [M-Flasher](https://github.com/jvitkauskas/m-flasher)
2. Extract the entire ZIP into a writable folder. Power on the FM-1 normally, connect it directly and close apps that occupy its MIDI port.
3. Start the installer from the extracted folder using the instructions below. It shows the package and connected device before asking for confirmation.
4. Confirm the FM-1 is the intended device, type **y** and leave it powered and connected until the installer verifies the restart. The 1.2 test build reports **FM-1_842**. The stable 1.1 release reports **FM-1_841**. Connect headphones, select a preset and play.

| Computer | Start the installer |
| --- | --- |
| Windows | Install Python from python.org with the Python launcher, then run `Install.cmd` from the extracted folder. |
| macOS | Open Terminal in the extracted folder and run `sh Install.command`. |
| Linux | Open a terminal in the extracted folder and run `sh Install.command`. Python’s `venv` module and an ALSA MIDI port are required. |

The kit supplies the ROM, the Python USB-MIDI installer, the launchers and this guide. Developers can use the same installer from a checkout. After installing the dependencies, run the following from the kit folder to **read the device identity** or select a specific MIDI port.

```sh
# macOS or Linux
.venv/bin/python fm1_install.py --info
.venv/bin/python fm1_install.py vesper-1.2.fwsc --port FM-1
```

On Windows use `.venv\Scripts\python.exe` in place of `.venv/bin/python`. Some operating systems keep an older USB-MIDI port name. `--info` reads the identity reported by the hardware. If several FM-1 units are connected, disconnect all but the one you intend to update.

## Recovery

If a write is interrupted, reconnect the FM-1 and run the same installer again. A Vesper device that cannot start its synth can enter USB rescue by holding **OCT−** while powering on. Release the key and run the installer. To restore a full backup, follow the M-Flasher instructions using the image from your own device. [FM-1 recovery guide](https://thefirmwarehub.com/) · [M-Flasher](https://github.com/jvitkauskas/m-flasher)

The hardware installation and identity readback for the 1.1 release were exercised on macOS. The Windows and Linux launchers use the same MIDI installer.

## Source and release integrity

The 1.2 test kit contains `SHA256SUMS` for its ROM. Run `shasum -a 256 -c SHA256SUMS` on macOS or `sha256sum -c SHA256SUMS` on Linux from the extracted folder. On Windows use `Get-FileHash vesper-1.2.fwsc` in PowerShell and compare the SHA-256.

The published 1.1 release includes `SHA256SUMS`. On macOS, run `shasum -a 256 vesper-1.1.fwsc`; on Linux use `sha256sum`, and on Windows PowerShell use `Get-FileHash vesper-1.1.fwsc`. Compare the result with the ROM entry in the published checksums. [Release files](https://github.com/PBA77/vesper-fm1/releases/tag/v1.1) · [Corresponding source](https://github.com/PBA77/vesper-fm1/tree/v1.1)
