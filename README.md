<a href="https://github.com/OstellaDesign/OstellaDesign/blob/main/gradus/custos.md"><img src="https://raw.githubusercontent.com/OstellaDesign/OstellaDesign/main/assets/gradus/custos.png" width="72" height="72" alt="CUSTOS · The Steward" align="right"></a>

# PANOPTICON

Panopticon is a portable Windows dashboard for seeing what your computer is doing at a glance. Watch CPU load and its recent history, see how much memory is in use, check free space across your drives, and see which processes are using the most CPU. The same window shows network activity and NVIDIA GPU readings when available.

**[Download Panopticon for Windows x64](https://github.com/OstellaDesign/panopticon/releases/latest/download/panopticon.exe)** · [Release notes, source, and checksums](https://github.com/OstellaDesign/panopticon/releases/latest)

[Watch Panopticon in action](https://ostella.design/applications/panopticon/)

![Panopticon showing processor history, memory, graphics, network activity, and storage volumes](docs/panopticon.png)

*The computer name and process list are hidden in this screenshot and the video.*

## Run on Windows

Save `panopticon.exe` in a writable folder and open it. Press **1** or choose **Invoke Steward** to open the dashboard. Press **F11** for full screen or **?** for keyboard shortcuts.

The executable is unsigned. To check your download, run `Get-FileHash .\panopticon.exe -Algorithm SHA256` in PowerShell from the download folder and compare the result with [SHA256SUMS.txt](https://github.com/OstellaDesign/panopticon/releases/latest/download/SHA256SUMS.txt).

- **Processor and memory** show total CPU usage, per-core activity, a one-minute CPU history, and physical memory use.
- **Storage and network** show capacity and usage by volume, plus upload and download rates and total transferred data. Volume rows update as drives connect and disconnect.
- **Top Processes** lists the five processes using the most CPU. **Host Details** shows the machine name and operating-system details.
- **Graphics** uses the NVIDIA driver’s `nvidia-smi.exe` when it is present in the Windows system directory. When Graphics is unavailable, Network fits its three readings into one short row.

The dashboard reads system information locally. Host Details and Top Processes can reveal machine or process names in a screenshot.

## Build from source

See the [Windows build guide](build.md) for the static Qt SDK, portable build, and tests.

## Gradus identity

**[CUSTOS](https://github.com/OstellaDesign/OstellaDesign/blob/main/gradus/custos.md) · The Steward.** Panopticon keeps watch over system activity and brings the readings together in one dashboard.

## About this project

I’m a graphic designer who builds software as a hobby with AI assistance. Try it on your own setup before relying on it for important work. Bug reports and constructive feedback are welcome.

Made by **OstellaDesign**. First-party code is available under [GPL-3.0-or-later](LICENSE). [Third-party notices](third_party/index.md)
