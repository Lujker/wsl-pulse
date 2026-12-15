<p align="center"><img src="docs/banner.svg" width="100%" alt="WSL Pulse — Windows and Linux, one taskbar"></p>

<p align="center">
  <a href="https://github.com/Lujker/wsl-pulse/actions/workflows/windows.yml"><img alt="Windows build" src="https://github.com/Lujker/wsl-pulse/actions/workflows/windows.yml/badge.svg"></a>
  <a href="https://github.com/Lujker/wsl-pulse/releases/latest"><img alt="Latest release" src="https://img.shields.io/github/v/release/Lujker/wsl-pulse?color=109f80&amp;label=release"></a>
  <img alt="Windows 10 and 11 x64" src="https://img.shields.io/badge/Windows-10%20%2F%2011%20x64-1867b8">
</p>

<p align="center"><a href="https://lujker.github.io/wsl-pulse/">Website</a> · <a href="README.ru.md">Русский</a> · <a href="https://github.com/Lujker/wsl-pulse/releases">Releases</a> · <a href="https://github.com/Lujker/wsl-pulse/issues">Report an issue</a></p>

<p align="center"><a href="https://web.tribute.tg/d/WsB"><img src="docs/tribute.svg" width="130" height="32" alt="Support the project via Tribute"></a></p>

**WSL Pulse** shows running Linux distributions, VM memory, Windows CPU, RAM and network traffic. Check the taskbar without opening a terminal or waking a stopped distribution.

<p align="center"><img src="docs/taskbar.png" alt="Example of the expanded taskbar widget" width="400"></p>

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

Hover over a capsule for a live summary. Move the pointer into the preview to use its quick actions. Click a capsule to open the full dashboard. Escape or × hides it. English is the default. Use the gear → **Language** to switch to Russian.

**Settings → Taskbar and quick actions** lets you toggle the widget and preview, choose from six metrics and drag the dotted handles to reorder them. Keep at least one metric selected. Click a metric name or the gear in its preview to edit it.

- **Groups.** Choose Separate or one of three groups. Members share a capsule at the first member’s position. Each number keeps its own hover target.
- **Previews.** Compact mode shows the first section and one optional action. Use the preview gear to enable a detailed layout for a single metric. Choose two different sections from distributions, pinned services, memory and VM, CPU and RAM graphs, network peaks, top CPU apps or top memory apps. Disable previews individually or for the whole bar.
- **Shortcuts.** Click a slot to pick one of three independent actions per metric. Choose No button to hide one. Overview shortcuts have their own settings.
- **Network.** Group download and upload together to stack two readings in one compact capsule. Hover over the top or bottom row separately. ↓ shows receive speed and ↑ shows transmit speed. K, M and G are binary units per second. Hover for the selected direction’s trend and two-minute peak.
- **Resources.** Switch between executable names and individual processes. Sort by CPU or resident memory, scroll and pause the list. Pause freezes the view only. Open Resource Monitor, Task Manager or Windows network settings for more controls.

The monitor samples individual processes when the resource list or a top-app section is visible. CPU needs two samples. Protected processes may lack readings. Sums by executable name can count shared memory more than once. These are Windows processes. The WSL VM is listed as a whole.

Setup shortcuts request the widget on first use. A portable launch without flags opens the dashboard.

| Launch option | Effect |
| --- | --- |
| `--tray` | Start with the dashboard hidden |
| `--widget` | Show the widget unless disabled in preferences |
| `--host` | Include WSL, VM, CPU and RAM for this launch |

The optional overlay follows the primary horizontal taskbar, beside the notification area or Argus. It stays visible on hover, hides for full-screen windows and never resizes Explorer. It can cover buttons on crowded taskbars. Disable it in Settings if space is limited. Mixed DPI and alternative shells have limited testing. When space is limited, put the most important metrics first. Preferences persist under `HKCU\Software\WSL Pulse` across restarts and upgrades.

## Startup and automation

The first interactive launch offers **Monitor only**, **Personal**, **Server** and **Custom**. Reopen **Startup → Setup wizard** to configure another distribution. Settings are per Windows user. Review the selected distribution before applying.

<p align="center"><img src="docs/setup1.png" width="42%" alt="Setup modes with Server selected"> <img src="docs/setup2.png" width="42%" alt="Separate sign-in, delay and recovery controls"></p>

- **Personal** starts WSL once after sign-in. Pulse must launch at sign-in. Choose a delay from 0 to 300 seconds. A distribution can exit again without a workload.
- **Server** also holds WSL open while Pulse runs and retries after a stop. A private input pipe keeps `/bin/cat` alive. Use **Pause** before maintenance. Pause persists for this Windows boot. Terminating the selected distribution closes its sessions and can lose unsaved work. **Start now** or **Resume** acts immediately.
- **Discover units** lists system and user services and timers. Scanning a stopped distribution requires confirmation. A profile holds up to 32 units. Choose Required or Optional for each. The local profile's Eco action stops optional units until Normal mode or reboot. Review system selections carefully. Their automatic start and recovery use Linux root. With keep-alive, Pulse checks these services about every 45 seconds. With recovery enabled, it tries to start inactive ones again. Repeated failures back off. Use **WSL → service → enabled/disabled** to change systemd startup separately. System units require an explicitly confirmed Linux root action.
- **Before Windows sign-in** creates an independent Task Scheduler boot task for this account, with administrator approval. It runs the system WSL client and `/bin/sleep infinity` at limited privilege using S4U. Windows account policy, WSL availability before sign-in and the Linux image can affect startup. Test on your machine. Recovery and Pulse service checks begin when Pulse runs. **Remove the boot task here before uninstalling.** It survives removing Pulse. Deleting the task does not terminate Linux.
- **Link existing task** associates a distribution with a visible task, leaving its actions untouched. Task discovery is best effort. Review indirect scripts manually. Linked profiles do not start a second copy. Unlink to return to manual mode. For a prepared local controller, **Migrate** shows the replacement profile. Review the original script separately. Pulse does not copy custom script logic. The switch supports an idle, top-level WSL boot task registered as S4U for this account. Keep the distribution and all selected units running. Apply checks their status, requests Windows approval, tests a new boot task for five seconds and disables the old task only if the new one runs. Keep the disabled task until you have tested a real reboot. **Before Windows sign-in → Restore previous task** reverses the scheduler change. Existing Linux sessions can continue.
- **Check** validates the configuration without a reboot or a test launch. **History** retains the last 40 Pulse startup events locally. Windows task events remain in Task Scheduler.

**Automatic sign-in** is optional and separate. After confirmation Pulse downloads [Microsoft Sysinternals Autologon](https://learn.microsoft.com/en-us/sysinternals/downloads/autologon), verifies its signature, publisher and product, then opens it. Check the account, enter the Windows password in Microsoft's dialog and select **Enable**. Use **Disable** to revert. Pulse never receives the password. Anyone at the PC can access the session and administrators can recover the stored credential. Avoid this on shared devices.

**Settings → Monitoring and display** controls compact previews, hover delay, full-screen visibility, WSL polling, overview shortcuts, load advice and always-on-top behavior.

## Discover services

Open **WSL** or click a distribution on the overview. Choose a running distribution with systemd. The WSL tab reads both the default Linux user’s service manager and the system manager. Type part of a unit name to filter the list. Use the star to pin a service. Choose **Pinned services** as a hover section for a timestamped snapshot of up to three pins.

- The list combines runtime states from `list-units` with installed definitions from `list-unit-files`. An enabled or disabled entry describes startup policy. A failed query shows partial or unavailable data.
- The selected distribution, pinned names and live refresh preferences stay under the current Windows account. Pins are separate for each distribution and service scope. Removing the star never stops a service.
- Auto-refresh is off by default. When enabled it polls every 20 seconds while this tab is visible. Before each call Pulse checks the running list. WSL offers no atomic check-and-execute here, so avoid stopping a distribution during a scan. Names with spaces or quotes are unsupported. Service discovery needs `/usr/bin/systemctl` and does not request elevation.

## Inspect and control a service

<p align="center"><img src="docs/unit-detail.png" width="365" alt="Example service with CPU and RAM readings"> <img src="docs/unit-plans.png" width="365" alt="Saved scenario with sample service names"></p>

Click a service name to inspect its PID, task count, state and resource use. CPU is measured relative to one core and may exceed 100%. The visible detail view samples every four seconds. Missing accounting data appears as a dash. **Errors** requests the latest 20 accessible error entries from the journal on demand. They can contain sensitive text. Pulse does not save them to disk.

**Start**, **Stop** and **Restart** require confirmation. System services use Linux root inside the selected distribution. User services use its default user. Templates and names that need escaping are unsupported. Start, stop and restart leave the startup policy unchanged.

**Add to a scenario** saves a step locally. Each distribution has three slots with up to eight distinct services each. Choosing another action for the same service updates its step. Open **Scenarios → Review and run** to inspect and confirm the sequence. Execution stops at the first error. Completed steps stay in effect. After a timeout, check the service state before retrying.

## Privacy and integration

Samples stay in memory. The app sends no telemetry. The optional Tribute link opens a donation page in the browser. Every 30 seconds by default it queries `wsl.exe --list --quiet` and `wsl.exe --list --running --quiet`. These can contact the WSL service. These list queries run no commands inside distributions. A question mark means the query failed. A dash means a reading is unavailable.

**Profile** is optional. A trusted shortcut at `%LOCALAPPDATA%\WSL Pulse\Controller.lnk` opens on click. An explicitly enabled local profile can instead supply a separate controller. A migrated profile can run without the controller. A local profile can check a loopback HTTP response, the Linux ingress listener and the reverse connection separately. If a local network monitor supplies a fresh status, Pulse can also show LAN SSH, direct HTTP and HTTPS via a proxy. Stale results turn gray after 90 seconds. A failed endpoint check does not imply that the proxy service has stopped. No controller or service configuration ships in the release. Keep private settings and screenshots out of public reports.

<details><summary>Local controller interface</summary>

Use a trusted `%LOCALAPPDATA%\WSL Pulse\PulseControl.exe` and set the DWORD `LocalProfile` to 1 in the preferences key. Restart Pulse as a standard user. Opening Profile requests `status`. Profile actions request confirmation before passing exactly one argument, `on`, `eco`, `restart` or `off`. The controller defines their effects. It must handle its own permissions and timeouts and exit when complete.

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
