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

## Get started with WSL Pulse 1.9.0

The dashboard requires Microsoft Edge WebView2 Runtime. Monitoring works with standard user permissions. [Read the release notes](https://github.com/Lujker/wsl-pulse/releases/tag/v1.9.0)

- **First launch.** Open Overview and click a chart. Under **Automations → Startup**, choose which distributions and services to start. Enable keep-alive only where needed.
- **Upgrading.** Exit the monitor from the tray and install into the same folder. Pulse keeps your preferences and automations in your Windows profile. If you already installed the service, choose **Settings → Permissions → Update permissions and service** and confirm UAC for the new executable.
- **Shared PCs.** One optional service can be installed per machine. Persistent access belongs to the administrator account that installed it. Other users keep their own monitoring preferences. Supplying another account’s credentials at the UAC prompt does not grant persistent access.

<p align="center"><a href="docs/overview.png"><img src="docs/overview.png" width="100%" alt="Hardware and distributions in Overview with simulated readings"></a></p>

### Inspect performance

**Overview** shows a horizontal hardware summary under the graphs. Select the CPU, RAM, a disk, a network adapter or a GPU for the corresponding system-wide graph. Hardware details are read locally in the background. Disk and network charts combine the devices.

Select a chart in **Overview** or **Resources** for 1, 5 or 15 minutes, 1 hour or 24 hours. Pulse preloads recent samples when the dashboard opens. Older readings load on demand. Gaps mean no sample was available. Process I/O includes traffic other than physical disk activity.

The optional service starts recording aggregate readings when Windows starts it, including before sign-in. Update the service under **Settings → Permissions** after upgrading Pulse. Without this service, recording starts when Pulse launches, including in the tray. Enable launch at sign-in to start automatically.

**Settings → Resources → Background chart history** controls a local rolling cache of up to 24 hours with five-second sampling. It defaults to on. Clearing or turning it off discards the local cached readings. The service keeps a separate rolling buffer in memory while it runs. The dashboard ignores samples from before the last reset. This cache is separate from Optimizer history, which remains optional.

### Sleep and display

In **Settings → Sleep and display**, choose a mode for each switch and turn it on. Keep the computer awake or the screen on indefinitely, for 1 minute to 365 days, or until the next occurrence of a local time. Use **Restart timer** to change an active duration. Keeping the display on also prevents idle sleep. Locking Windows releases the display request until you unlock it. Manual sleep and Windows power policies still apply.

Both switches default to off. Closing the dashboard leaves requests active in the tray. Exiting Pulse releases them without editing the power plan. Restarting Pulse restores indefinite requests and any remaining time. An expired timer stays off.

Right-click the tray icon for **Keep awake** or **Keep display on**. Each menu shows the time remaining. Choose Off, Indefinitely, 15 or 30 minutes, 1, 2 or 4 hours. Custom timer opens the settings above.

### Administrator mode

Open **Settings → Permissions**. Pulse starts with normal permissions. Without the service the shield requests temporary access until you exit Pulse.

1. Choose which manual actions to allow. You can independently select service control, service startup types, shared startup entries and Windows power plans.
2. Select **Install and enable**. Review the list and confirm UAC using the same administrator account. The optional WSL Pulse Service starts automatically with Windows. The desktop app can start at sign-in independently via **Settings → General**.
3. Restarting Pulse or Windows restores access for the same account and executable without another UAC prompt. Confirm each actual change in a Windows dialog. The shield toggles persistent access. Turning it off leaves the service installed. Use **Remove** to uninstall it.

The service runs as LocalSystem from a protected folder under Program Files. It accepts a limited set of local requests from the authorized account and checks the executable SHA-256. It has no command or script execution interface. Reducing the selected permissions takes effect immediately. Granting additional rights beyond the original selection, changing the Pulse binary, or maintaining the service requires UAC. After a Pulse update, select **Update permissions and service** to authorize the new version. Portable users should remove the service before deleting the executable.

**System startup** filters the startup tree to Windows services and supported all-user Run entries. Use the status column to choose a service startup type. The original state remains visible until Windows confirms the change. To switch power plans, select an existing scheme under **Permissions**.

In **Services**, select a Windows service to request start or stop or change its startup type. Disabling startup leaves a running service running. Windows permissions, protected services and dependencies still apply. In **Startup apps**, supported machine Run and Run32 entries can be enabled or disabled for all users. Pulse leaves their commands intact. Unknown approval formats and personal overrides stay read-only. Confirm each elevated action separately. Scripts, sign-in rules, WSL and MCP keep their normal permissions.

### Measure changes

In **Optimizer**, set a baseline and watch the change in free RAM and WSL usage. The graph covers up to three minutes. Select a leading process to locate it in Resources. Threshold presets take effect after Save. Compare what each profile would skip or restore before applying it. In **History**, select a bar for its RAM peak, CPU, network, WSL and leading processes. The initial selection is the highest recorded RAM reading for the period.

**Automations → History** supports text search, sources and result filters. Categories are inferred from the local event text. Requests that were merely accepted do not count as completed.

### Update Pulse

Open **About → WSL Pulse updates**. Manual checks are the default. Choose daily checks or automatic download to contact GitHub for stable releases. Pulse compares version numbers and verifies the installer size and SHA-256 digest against release metadata. These builds are unsigned. Save drafts before confirming installation. Pulse exits and starts the regular Windows wizard. If you cancel the wizard, start Pulse again. Portable users can keep using ZIP releases instead of installing.

### Switch environments

Open **Profiles** and compare **Gaming** with **Original**. Duplicate a preset to choose which future Pulse launches to skip. Protect essential items across profiles. Required WSL units stay protected. Changes leave running processes, native startup and manual WSL holds alone. Use **Revert** to return to the previous profile.

Switch from the tray, enable Ctrl+Alt+0…9 or choose a daily time or an application. A temporary application profile returns when the app exits. The optional free RAM check waits up to two minutes before launching an app.

[![Gaming profile with sample entries](docs/profiles.png)](docs/profiles.png)

### Review memory pressure

**Optimizer** can notify you after sustained high memory use or temporarily switch to Eco. The 30-second change in available memory includes other workloads. Optional **History** keeps minute samples for two hours, then one high-memory sample per half hour for up to 30 days. It stores profile and executable names locally. Disable recording and clear history separately.

### Try a workflow

In **Automations → Scenarios → Templates**, open **Network ready**, choose **Dry run** and simulate failure at step 1. Compare both routes. Drag blocks to reorder, edit timeouts and use forward jumps for recovery. A workflow supports up to 20 steps. Importing a version 1 JSON component creates a disabled draft. Review all commands, arguments and target distributions before enabling. The preview simulates conditions. It cannot predict external command results.

[![Network workflow with a fallback branch](docs/workflow.png)](docs/workflow.png)

### Connect an optional local agent

In **Settings → MCP**, start with **Summary only**. Copy **Show JSON** into your trusted client to use `WslPulse.exe --mcp` over stdio. The summary includes aggregate memory, profile options, rule types and startup order. A client may forward data to its provider. The configuration contains your local path. Keep it private.

**Summary and drafts** allows a single proposal for a profile, Windows notification rule, wait or notification block. Review it in Pulse, save through the editor, then dismiss the proposal. The agent cannot run commands or apply a draft. MCP defaults to off and is unavailable when elevated.

**Catalog → Sources** also accepts GitHub repository URLs for supported x64 WSL releases with a SHA-256 digest. Cached entries are for reference only. Refresh before installing.

## Read the dashboard

- **CPU and physical memory.** Select a chart to compare recent samples with up to 24 hours of cached measurements. Monitoring never stops a process or service automatically.
- **Network.** Watch receive and transmit rates across active hardware interfaces. Virtual adapters are excluded.
- **WSL.** Read the running count over the installed count. Running entries come first. Use the wheel to scroll and F5 to refresh.
- **VM.** The resident working set of VmmemWSL, falling back to Vmmem, is already included in Windows RAM. It can include Docker or other virtual machines. Compressed and paged memory may be missing. It is a shared estimate and can stay visible briefly after shutdown.

## Taskbar and shortcuts

Hover over a capsule for a live summary. Move the pointer into the preview to use its quick actions. Click a capsule to open the full dashboard. Escape or × hides it. English is the default. Use the gear → **Language** to switch to Russian.

**Settings → Taskbar layout** lets you toggle the widget and preview, choose from six metrics and drag the dotted handles to reorder them. Keep at least one metric selected. Click a metric name or the gear in its preview to edit it.

- **Groups.** Choose Separate or one of three groups. Members share a capsule at the first member’s position. Each number keeps its own hover target.
- **Previews.** Compact mode shows the first section and one optional action. Use the preview gear to enable a detailed layout for a single metric. Choose two different sections from distributions, pinned services, memory and VM, CPU and RAM graphs, network peaks, top CPU apps or top memory apps. Disable previews individually or for the whole bar.
- **Shortcuts.** Click a slot to pick one of three independent actions per metric. Choose No button to hide one.
- **Network.** Group download and upload together to stack two readings in one compact capsule. Hover over the top or bottom row separately. ↓ shows receive speed and ↑ shows transmit speed. K, M and G are binary units per second. Hover for the selected direction’s trend and two-minute peak.
- **Resources.** Expand WSL to inspect a distribution and its Linux processes. Click column labels to sort, use their dropdowns to filter and select a row for details. Right-click for actions. The toolbar pause freezes the display. Suspending or ending a process changes the running system and requires confirmation.

Windows CPU needs two samples. Linux CPU is the process lifetime average from `ps`. RSS may count shared pages more than once. The VM's Windows working set already includes guest memory. I/O includes non-disk activity. Per-process network data uses available IPv4 TCP counters. A dash means unavailable.

### Desktop

Pulse uses one window with the installed Microsoft Edge WebView2 Runtime. Pin it beside the minimize button to keep it on top. Closing the window releases the view while the tray monitor keeps running.

**Resources** uses adaptive throughput units. GPU shows the highest available reading across Windows GPU engine nodes and, on supported NVIDIA systems, driver utilization from the installed NVML library. The smaller peak is the maximum over the displayed samples. Click the graph to compare sources. Different polling times can produce different readings. The build downloads checksum-pinned SDK and JSON headers on first use.

**Services** shows a searchable, sortable table for Windows or a running WSL distribution. Press Ctrl+F to search. Select a service name for details. Windows service actions use your account permissions by default. Pulse requests confirmation before starting or stopping a service.

**Startup apps** groups Windows and each registered distribution in one tree. Expand applications, tasks, services, timers and scripts. Search across branches or filter by source and state. A lock marks read-only entries regardless of their startup state. User switches change the Windows sign-in approval, leaving the command and arguments intact. Unknown approval formats remain read-only. The plus button adds a user Run entry or shortcut. The application group also lets you choose a local executable for Pulse with up to 3,600 seconds of delay. Restore transferred items before removing Pulse.

**Automations → Pulse startup queue** runs saved steps at sign-in when Pulse starts with Windows. Drag to reorder, edit a step for its position, delay, readiness or resource condition, timeout and failure policy. **Check** previews the minimum elapsed times without launching anything. **Run now** actually executes steps. Cancelling skips pending steps without interrupting an active process. Arguments are stored locally in the Windows profile. Never include secrets. Existing automation rules and distribution launch policies remain independent.

Use the distribution branch in **Startup apps** to manage systemd units in running distributions. Transfer is limited to eligible user services and timers. Ensure the distro starts before those steps. The optional Linux script editor needs Python 3 and owns one tagged user cron entry and one tagged boot command per distribution. A boot script must be a root-owned .sh file under /usr/local/sbin. An existing unrelated boot command is protected.

### WSL center

**Catalog** reads the live WSL list. In **Sources** you can connect [NixOS-WSL](https://github.com/nix-community/NixOS-WSL/releases/latest) and [CachyOS](https://github.com/CachyOS/cachyos-wsl/releases/latest). These are optional community releases. Connecting a source requests release metadata, and installing an image requires a separate confirmation. Pulse checks the x64 file name, release URL and SHA-256 digest. Additional HTTPS manifests use Microsoft's ModernDistributions format with Amd64Url.Url and Amd64Url.Sha256. Only use trusted publishers. A hash from the same feed checks integrity but does not authenticate the publisher. A local TAR or VHDX import requires a new instance name and an empty destination folder. Downloads and imports do not run the distro setup wizard automatically.

**Storage** distinguishes Windows allocation from Linux filesystem usage. RSS can include shared pages. Network traffic may be shared. Analyze cache sizes before clearing downloaded packages. Updates support apt, dnf or zypper where installed. They can restart services. Windows WSL engine updates affect all instances.

Stop the distribution in Pulse before export, cloning, compaction, moving or deletion. Choose a new TAR file outside the instance directory on a drive with enough free space. A failed operation may leave an incomplete file. A TAR export preserves the filesystem, not Windows registration settings. Check the backup independently before relying on it. Restoration always creates a new instance. Disk actions require the corresponding commands in the installed WSL version. A manual stop suspends Pulse recovery until reboot by default. The other options include timed resume, manual resume and disabling keep-alive. External startup tasks can still start WSL.

**Automations → Startup** reads the existing per-user profile, including system and user units, timers and optional steps. Existing profiles run through their original engine and are never cloned into new rules. Use **Scenarios** to create separate rules and workflows. **Templates** includes the WSL health check, home directory backup and listening port scripts. **Test rule** simulates the condition without applying changes. Daily schedules use local time and require Pulse to be running. Backup writes a local archive of readable files under `/home` to `%LOCALAPPDATA%\WSL Pulse\Backups`. Check free space first.

An open dashboard polls running distributions for process and service data. The WSL tab can read Linux network information, storage statistics and recent journal warnings. Monitors check the running list before invoking Linux commands. Avoid simultaneous external shutdowns during sampling. The full window can be tested locally with `build\widget.exe --dashboard-smoke` and the optional `node tests/dashboard.js` browser test with playwright-core and Edge.

Setup shortcuts request the widget on first use. A portable launch without flags opens the dashboard.

| Launch option | Effect |
| --- | --- |
| `--tray` | Start with the dashboard hidden |
| `--widget` | Show the widget unless disabled in preferences |
| `--host` | Include WSL, VM, CPU and RAM for this launch |

The optional overlay follows the primary horizontal taskbar, beside the notification area or Argus. It stays visible on hover, hides for full-screen windows and never resizes Explorer. It can cover buttons on crowded taskbars. Disable it in Settings if space is limited. Mixed DPI and alternative shells have limited testing. When space is limited, put the most important metrics first. Preferences persist under `HKCU\Software\WSL Pulse` across restarts and upgrades.

## Startup and automation

Open **Automations → Startup** and choose a distribution. Pulse stores separate policies per Windows user. Sign-in and keep-alive switches apply immediately. Choose **Save profile** after editing the delay, recovery or services.

- **Start at sign-in** starts the distribution after a delay of 0–300 seconds. A distribution can exit again without a workload.
- **Keep running** holds a private input pipe open to `/bin/cat`. Recovery can restart an unexpected stop. Stopping a distribution closes all its sessions and can lose unsaved work.
- **Services and timers** supports 32 entries. Drag to reorder them. Eco mode skips optional units. System units run as Linux root. With keep-alive, Pulse checks these services about every 45 seconds. Repeated failures back off.
- **Before Windows sign-in** creates an independent Task Scheduler boot task for this account, with administrator approval. It runs the system WSL client and `/bin/sleep infinity` at limited privilege using S4U. Windows account policy, WSL availability before sign-in and the Linux image can affect startup. Test on your machine. Recovery and Pulse service checks begin when Pulse runs. **Remove the boot task here before uninstalling.** It survives removing Pulse. Deleting the task does not terminate Linux.
- Linked profiles retain their external tasks. Check for conflicts before changing startup settings. **Check saved profile** checks the policy without starting WSL. **History** retains the last 200 Pulse events locally.

**Automatic sign-in** is optional and separate. After confirmation Pulse downloads [Microsoft Sysinternals Autologon](https://learn.microsoft.com/en-us/sysinternals/downloads/autologon), verifies its signature, publisher and product, then opens it. Check the account, enter the Windows password in Microsoft's dialog and select **Enable**. Use **Disable** to revert. Pulse never receives the password. Anyone at the PC can access the session and administrators can recover the stored credential. Avoid this on shared devices.

**Settings** includes compact previews, hover delay, full-screen visibility, WSL polling, drag-and-drop layout and quick actions.

## Inspect and control a service

Choose **Services** and a running distribution with systemd. Pulse combines the system and user managers' loaded units and installed definitions. Select a unit for PID, task count, memory and cumulative CPU time when available. Pin it for the taskbar preview. Starting, stopping or restarting a unit leaves systemd startup policy unchanged. Templates and names that need escaping are unsupported.

In **Automations → Scenarios**, choose Windows or a distribution. Select a service to monitor or start, or choose an executable for an app trigger or launch action. Windows service rules run without elevation. A stopped service trigger requires an observed running-to-stopped transition.

## Privacy and integration

The chart cache in %LOCALAPPDATA%\WSL Pulse\graph-cache-v1.dat contains timestamps and aggregate readings only, with no names or commands. The separate optional Optimizer history can include process names. The app sends no telemetry. The optional Tribute link opens a donation page in the browser. Every 30 seconds by default it queries `wsl.exe --list --quiet` and `wsl.exe --list --running --quiet`. These can contact the WSL service. These list queries run no commands inside distributions. A question mark means the query failed. A dash means a reading is unavailable.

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

The build runs the core and off-screen widget tests. For additional checks in a non-elevated session, run the following after building. The dashboard test uses Edge with playwright-core available to Node. The migration and MCP fixtures redirect registry writes to a temporary test key.

```bat
build\widget.exe --migration-test
node tests/agent.js
node tests/dashboard.js
py -3 tests/linux_hooks.py
```

`build.cmd live` additionally checks live counters and WSL on a machine with WSL installed. It prints aggregate readings only.

To package locally, run `.\tools\package.ps1 -Compiler 'path\to\ISCC.exe'` in PowerShell with Inno Setup 7. Alternatively, `-FetchCompiler` verifies and unpacks a pinned compiler into the ignored build folder. Packages appear under `build\release`.

The [Windows workflow](.github/workflows/windows.yml) builds, tests, installs, compares hashes and uninstalls on a hosted Windows runner. A matching version tag publishes the packages and checksums to Releases. GitHub Pages serves the static site from `docs/`.
