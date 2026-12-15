<p align="center"><img src="docs/banner.svg" width="100%" alt="WSL Pulse — Windows and Linux, one taskbar"></p>

<p align="center">
  <a href="https://github.com/Lujker/wsl-pulse/actions/workflows/windows.yml"><img alt="Windows build" src="https://github.com/Lujker/wsl-pulse/actions/workflows/windows.yml/badge.svg"></a>
  <a href="https://github.com/Lujker/wsl-pulse/releases/latest"><img alt="Latest release" src="https://img.shields.io/github/v/release/Lujker/wsl-pulse?color=109f80&amp;label=release"></a>
  <img alt="Windows 10 and 11 x64" src="https://img.shields.io/badge/Windows-10%20%2F%2011%20x64-1867b8">
</p>

<p align="center"><a href="https://lujker.github.io/wsl-pulse/">Website</a> · <a href="README.ru.md">Русский</a> · <a href="https://github.com/Lujker/wsl-pulse/releases">Releases</a> · <a href="https://github.com/Lujker/wsl-pulse/issues">Report an issue</a></p>

**WSL Pulse** shows running Linux distributions, VM memory, Windows CPU, RAM and network traffic. Check the taskbar without opening a terminal or waking a stopped distribution.

<p align="center"><img src="docs/taskbar.png" alt="Example of the expanded taskbar widget" width="340"></p>

## Get WSL Pulse

| Download for Windows x64 | When to use it |
| --- | --- |
| [**Download installer**](https://github.com/Lujker/wsl-pulse/releases/latest/download/WSL-Pulse-Setup-x64.exe) | Install for your account. Choose a desktop shortcut or start at sign-in. |
| [**Portable ZIP**](https://github.com/Lujker/wsl-pulse/releases/latest/download/WSL-Pulse-Portable-x64.zip) | Extract and run `WslPulse.exe`. No installation needed. |
| [SHA-256 checksums](https://github.com/Lujker/wsl-pulse/releases/latest/download/SHA256SUMS.txt) | Compare with `Get-FileHash .\WSL-Pulse-Setup-x64.exe -Algorithm SHA256` in PowerShell. |

The binaries are unsigned. Use the official releases linked above. Before updating or removing the app, right-click the tray icon and choose **Exit monitor**. Uninstall the setup version from Windows Apps. For the portable version, remove the extracted executable.

## Read the dashboard

<p align="center"><img src="docs/dashboard.png" width="414" alt="Example dashboard showing two running and two stopped distributions"></p>
<p align="center"><sub>Rendered by the app with sample data.</sub></p>

- **CPU and physical memory.** Follow the last two minutes at two-second intervals. After five consecutive high samples the monitor suggests what to check. It never stops a process or service.
- **Network.** Watch receive and transmit rates across active hardware interfaces. Virtual adapters are excluded.
- **WSL.** Read the running count over the installed count. Running entries come first. Use the wheel to scroll and F5 to refresh.
- **VM.** The resident working set of VmmemWSL, falling back to Vmmem, is already included in Windows RAM. It can include Docker or other virtual machines. Compressed and paged memory may be missing. It is a shared estimate and can stay visible briefly after shutdown.

## Taskbar and shortcuts

Click a capsule to show or hide the dashboard. Right-click for the menu, widget settings and English or Russian. Escape or × hides the dashboard. Left-click the tray icon to bring it back. The default portable launch opens the panel. Setup shortcuts enable the widget.

| Launch option | Effect |
| --- | --- |
| `--tray` | Start with the dashboard hidden |
| `--widget` | Display the WSL and VM capsules |
| `--host` | Display WSL, VM, CPU and RAM |

The optional overlay follows the primary horizontal taskbar, beside the notification area or Argus. It stays visible on hover, hides for full-screen windows and never resizes Explorer. It can cover buttons on crowded taskbars. Disable it in the tray menu if space is limited. Mixed DPI and alternative shells have limited testing. Menu settings apply to the current session.

## Privacy and integration

Samples stay in memory. The app has no telemetry, accounts or remote API. Every 30 seconds it queries `wsl.exe --list --quiet` and `wsl.exe --list --running --quiet`. These can contact the WSL service. No commands run inside distributions. A question mark means the query failed. A dash means a reading is unavailable.

The optional **Controls** button opens a trusted shortcut you supply at `%LOCALAPPDATA%\WSL Pulse\Controller.lnk`. This is local to your account and runs only on a click. Otherwise the button refreshes the list. Keep local settings and private screenshots out of public reports.

## Build and test

Use an x64 Windows machine, Visual Studio 2022 or newer with Desktop development with C++, and a recent Windows SDK. Run from the repository root in Command Prompt.

```bat
build.cmd
build\WslPulse.exe --host
```

The build runs the core and off-screen widget tests. `build.cmd live` additionally checks live counters and WSL on a machine with WSL installed. It prints aggregate readings only.

To package locally, run `.\tools\package.ps1 -Compiler 'path\to\ISCC.exe'` in PowerShell with Inno Setup 7. Alternatively, `-FetchCompiler` verifies and unpacks a pinned compiler into the ignored build folder. Packages appear under `build\release`.

The [Windows workflow](.github/workflows/windows.yml) builds, tests, installs, compares hashes and uninstalls on a hosted Windows runner. A matching version tag publishes the packages and checksums to Releases. GitHub Pages serves the static site from `docs/`.
