<p align="center"><img src="docs/banner.svg" width="100%" alt="WSL Pulse — Windows and Linux, one taskbar"></p>

<p align="center">
  <a href="https://github.com/Lujker/wsl-pulse/actions/workflows/windows.yml"><img alt="Windows build" src="https://github.com/Lujker/wsl-pulse/actions/workflows/windows.yml/badge.svg"></a>
  <a href="https://github.com/Lujker/wsl-pulse/releases/latest"><img alt="Latest release" src="https://img.shields.io/github/v/release/Lujker/wsl-pulse?color=109f80&amp;label=release"></a>
  <img alt="Windows 10 and 11 x64" src="https://img.shields.io/badge/Windows-10%20%2F%2011%20x64-1867b8">
</p>

<p align="center"><a href="https://lujker.github.io/wsl-pulse/">Website</a> · <a href="README.ru.md">Русский</a> · <a href="https://github.com/Lujker/wsl-pulse/releases">Releases</a> · <a href="https://github.com/Lujker/wsl-pulse/issues">Report an issue</a></p>

**WSL Pulse** shows running Linux distributions, VM memory, Windows CPU, RAM and network traffic. Check the taskbar without opening a terminal or waking a stopped distribution.

<p align="center"><img src="docs/taskbar.png" alt="Example of the expanded taskbar widget" width="472"></p>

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

- **CPU and physical memory.** Follow the last two minutes at two-second intervals. After five consecutive high samples the monitor suggests what to check. Monitoring never stops a process or service automatically.
- **Network.** Watch receive and transmit rates across active hardware interfaces. Virtual adapters are excluded.
- **WSL.** Read the running count over the installed count. Running entries come first. Use the wheel to scroll and F5 to refresh.
- **VM.** The resident working set of VmmemWSL, falling back to Vmmem, is already included in Windows RAM. It can include Docker or other virtual machines. Compressed and paged memory may be missing. It is a shared estimate and can stay visible briefly after shutdown.

## Taskbar and shortcuts

Hover over a capsule for a live summary. Move the pointer into the preview to use its quick actions. Click a capsule to open the full dashboard. Escape or × hides it. Right-click for the menu and language switch.

**Customize** lets you toggle the widget and preview, choose from seven metrics and reorder them with the arrows. Keep at least one metric selected. Click a metric name or the gear in its preview to edit it.

- **Groups.** Choose Separate or one of three groups. Members share a capsule at the first member’s position. Each number keeps its own hover target.
- **Previews.** Choose any two different sections from distributions, memory and VM, CPU and RAM graphs, network peaks, top CPU apps or top memory apps. Disable previews individually or for the whole bar.
- **Shortcuts.** Use ‹ and › for three independent slots per metric. Choose No button to hide one. Overview shortcuts have their own settings.
- **Network.** ↓ shows receive speed and ↑ shows transmit speed. K, M and G are binary units per second. Hover for full units and peaks over the last two minutes.
- **Resources.** Switch between executable names and individual processes. Sort by CPU or resident memory, scroll and pause the list. Pause freezes the view only. Open Resource Monitor, Task Manager or Windows network settings for more controls.

The monitor samples individual processes when the resource list or a top-app section is visible. CPU needs two samples. Protected processes may lack readings. Sums by executable name can count shared memory more than once. These are Windows processes. The WSL VM is listed as a whole.

Setup shortcuts request the widget on first use. A portable launch without flags opens the dashboard.

| Launch option | Effect |
| --- | --- |
| `--tray` | Start with the dashboard hidden |
| `--widget` | Show the widget unless disabled in preferences |
| `--host` | Include WSL, VM, CPU and RAM for this launch |

The optional overlay follows the primary horizontal taskbar, beside the notification area or Argus. It stays visible on hover, hides for full-screen windows and never resizes Explorer. It can cover buttons on crowded taskbars. Disable it in the tray menu if space is limited. Mixed DPI and alternative shells have limited testing. When space is limited, put the most important metrics first. Preferences persist under `HKCU\Software\WSL Pulse` across restarts and upgrades.

## Privacy and integration

Samples stay in memory. The app has no telemetry, accounts or remote API. Every 30 seconds it queries `wsl.exe --list --quiet` and `wsl.exe --list --running --quiet`. These can contact the WSL service. These list queries run no commands inside distributions. A question mark means the query failed. A dash means a reading is unavailable.

**Services** is optional. A trusted shortcut at `%LOCALAPPDATA%\WSL Pulse\Controller.lnk` opens on click. An explicitly enabled local profile can instead supply a separate controller. No controller or service configuration ships in the release. Keep private settings and screenshots out of public reports.

<details><summary>Local controller interface</summary>

Use a trusted `%LOCALAPPDATA%\WSL Pulse\PulseControl.exe` and set the DWORD `LocalProfile` to 1 in the preferences key. Restart Pulse as a standard user. Opening Services requests `status`. Profile actions request confirmation before passing exactly one argument, `on`, `eco`, `restart` or `off`. The controller defines their effects. It must handle its own permissions and timeouts and exit when complete.

Return UTF-16LE text on stdout with a summary line and up to 12 status lines prefixed by `+`, `-` or `?`. Prefix the summary with `!` for a diagnostic. Nonzero exit codes indicate failure. The monitor never invokes the controller during automatic sampling.

</details>

## Build and test

Use an x64 Windows machine, Visual Studio 2022 or newer with Desktop development with C++, and a recent Windows SDK. Run from the repository root in Command Prompt.

```bat
build.cmd
build\WslPulse.exe --host
```

The build runs the core and off-screen widget tests. `build.cmd live` additionally checks live counters and WSL on a machine with WSL installed. It prints aggregate readings only.

To package locally, run `.\tools\package.ps1 -Compiler 'path\to\ISCC.exe'` in PowerShell with Inno Setup 7. Alternatively, `-FetchCompiler` verifies and unpacks a pinned compiler into the ignored build folder. Packages appear under `build\release`.

The [Windows workflow](.github/workflows/windows.yml) builds, tests, installs, compares hashes and uninstalls on a hosted Windows runner. A matching version tag publishes the packages and checksums to Releases. GitHub Pages serves the static site from `docs/`.
