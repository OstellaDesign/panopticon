# PANOPTICON

PANOPTICON is a portable Windows dashboard for seeing what your computer is doing at a glance. Watch CPU load and its recent history, see how much memory is in use, check free space across your drives, and see which processes are using the most CPU. The same window shows network activity and NVIDIA GPU readings when available.

[Watch Panopticon in action](https://ostella.design/applications/panopticon/)

![Panopticon showing processor history, memory, graphics, network activity and storage volumes](docs/panopticon.png)

*The computer name and process list are hidden in this screenshot and the video.*

## Running PANOPTICON

[Download PANOPTICON for Windows x64](https://github.com/OstellaDesign/panopticon/releases/download/v0.1.8/panopticon.exe). Save the EXE to a writable folder and open it. Press **1** or choose **Invoke Steward** on the launcher to open the dashboard. Press **F11** for full screen or **?** for keyboard shortcuts.

[Release notes, source archives, and checksums](https://github.com/OstellaDesign/panopticon/releases/tag/v0.1.8)

- **Processor and memory** show total CPU usage, per-core activity, a one-minute CPU history, and physical memory use.
- **Storage and network** show capacity and usage by volume, plus upload and download rates and total transferred data. Volume rows update as drives connect and disconnect.
- **Top Processes** lists the five processes using the most CPU. **Host Details** shows the machine name and operating-system details.
- **Graphics** uses the NVIDIA driver's `nvidia-smi.exe` when it is present in the Windows system directory. When Graphics is unavailable, Network fits its three readings into one short row.

The dashboard reads system information locally. Host Details and Top Processes can reveal machine or process names in a screenshot.

## Build from source

See the [Windows build guide](build.md) for the static Qt SDK, portable build, and tests.

## Gradus identity

PANOPTICON carries the Gradus identity **CUSTOS (The Steward)**. It keeps watch over system activity and brings the readings together in one dashboard.

[Explore the Gradus identities](https://github.com/OstellaDesign#gradus-identities)

## About this project

I’m a graphic designer by trade. I build software for fun in my spare time, and this is a hobby project I vibe-coded with AI assistance. I’m learning as I go, so expect the occasional bug or rough edge. Give it a try on your own setup before relying on it for important work. Bug reports and constructive feedback are welcome, and I’ll get to them as time allows.

Made by OstellaDesign. The first-party code uses [GPL-3.0-or-later](LICENSE). [Third-party notices](third_party/index.md)
