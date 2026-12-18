[WSL Pulse](../../README.md)  /  [Русский](monitor.ru.md)

# Widgets, processes and taskbar

<p align="center"><a href="../overview.png"><img src="../overview.png" width="100%" alt="Hardware and distributions in Overview with simulated readings"></a></p>

## Arrange Overview

Select **Widgets**. Drag headers to reorder cards or focus one and use Alt + arrow keys. Hide a card with × and add it back from the list at the top. The split rectangle switches small cards between single and double width. Choose **Apply** to keep the layout, **Cancel** to discard edits, or **Reset** and then **Apply** for the defaults.

Six widgets are visible initially. Add disk space, network activity, WSL services or system alerts to the charts, hardware, distributions, top consumers, five-minute changes and automations. Use the down arrow to expand a summary. Changes use the available observation period while samples accumulate. WSL process memory is RSS and can include shared pages.

**Graphics.** Overview shows one card per model and removes duplicate reports of the same adapter. If Windows reports multiple adapters of one model, hover over the card or right-click it and select **Details**. The number of Windows entries can differ from the physical GPU count. Dedicated memory below 1 GiB is shown in MiB.

## Track a process

In **Resources**, switch between grouped and flat lists. Use the column filters or search by name or PID. Hovering pauses the sort while rows continue to update. Green marks a new process. The lightning button toggles the resource heatmap.

Use Ctrl + click to select individual rows, Shift + click for a range or Ctrl + A for the filtered list, including rows outside the viewport. Right-click for actions or press Delete to request force end. Review the targets before confirming. Ending a process or tree may lose unsaved work. Protected processes, stale identities and insufficient permissions can prevent an action.

Open **Event list** with the clock in the upper toolbar. Filter by Windows or a distribution and by starts, exits, Pulse actions or failures. Ctrl + F searches by name, executable or PID. **Pause** freezes the displayed list while new events accumulate. **Resume** shows the newest events with the same filters. Pausing all sampling in the status bar also stops observation.

![Live process events with sample data](../events.png)

The last 1,000 observations stay in memory for the dashboard session. This is a sampled view, not a complete OS audit. The first snapshot establishes a baseline. Brief processes between samples can be missed. Times show detection. A close request and an observed exit are separate events. If no cause is known, Pulse says so.

## Inspect performance

**Overview** shows a horizontal hardware summary under the graphs. Select the CPU, RAM, a disk, a network adapter or a GPU for the corresponding system-wide graph. Hardware details are read locally in the background. Disk and network charts combine the devices.

Select a chart in **Overview** or **Resources** for 1, 5 or 15 minutes, 1 hour or 24 hours. Pulse preloads recent samples when the dashboard opens. Older readings load on demand. Gaps mean no sample was available. Process I/O includes traffic other than physical disk activity.

The optional service starts recording aggregate readings when Windows starts it, including before sign-in. Update the service under **Settings → Permissions** after upgrading Pulse. Without this service, recording starts when Pulse launches, including in the tray. Enable launch at sign-in to start automatically.

**Settings → Resources → Background chart history** controls a local rolling cache of up to 24 hours with five-second sampling. It defaults to on. Clearing or turning it off discards the local cached readings. The service keeps a separate rolling buffer in memory while it runs. The dashboard ignores samples from before the last reset. This cache is separate from Optimizer history, which remains optional.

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

<p align="center"><img src="../taskbar.png" alt="Example of the expanded taskbar widget" width="400"></p>

## Desktop

Pulse uses one window with the installed Microsoft Edge WebView2 Runtime. Pin it beside the minimize button to keep it on top. Closing the dashboard keeps the tray monitor running. Active terminal sessions stay open until you end them or exit Pulse.

**Resources** uses adaptive throughput units. GPU shows the highest available reading across Windows GPU engine nodes and, on supported NVIDIA systems, driver utilization from the installed NVML library. The smaller peak is the maximum over the displayed samples. Click the graph to compare sources. Different polling times can produce different readings. The build downloads checksum-pinned SDK and JSON headers on first use.

The optional overlay follows the primary horizontal taskbar, beside the notification area or Argus. It stays visible on hover, hides for full-screen windows and never resizes Explorer. It can cover buttons on crowded taskbars. Disable it in Settings if space is limited. Mixed DPI and alternative shells have limited testing. When space is limited, put the most important metrics first. Preferences persist under `HKCU\Software\WSL Pulse` across restarts and upgrades.

## Sleep and display

In **Settings → Sleep and display**, choose a mode for each switch and turn it on. Keep the computer awake or the screen on indefinitely, for 1 minute to 365 days, or until the next occurrence of a local time. Use **Restart timer** to change an active duration. Keeping the display on also prevents idle sleep. Locking Windows releases the display request until you unlock it. Manual sleep and Windows power policies still apply.

Both switches default to off. Closing the dashboard leaves requests active in the tray. Exiting Pulse releases them without editing the power plan. Restarting Pulse restores indefinite requests and any remaining time. An expired timer stays off.

Right-click the tray icon for **Keep awake** or **Keep display on**. Each menu shows the time remaining. Choose Off, Indefinitely, 15 or 30 minutes, 1, 2 or 4 hours. Custom timer opens the settings above.

## Measure changes

In **Optimizer**, set a baseline and watch the change in free RAM and WSL usage. The graph covers up to three minutes. Select a leading process to locate it in Resources. Threshold presets take effect after Save. Compare what each profile would skip or restore before applying it. In **History**, select a bar for its RAM peak, CPU, network, WSL and leading processes. The initial selection is the highest recorded RAM reading for the period.

**Automations → Activity log** supports text search, sources and result filters. Categories are inferred from the local event text. Requests that were merely accepted do not count as completed.

## Review memory pressure

**Optimizer** can notify you after sustained high memory use or temporarily switch to Eco. The 30-second change in available memory includes other workloads. Optional **History** keeps minute samples for two hours, then one high-memory sample per half hour for up to 30 days. It stores profile and executable names locally. Disable recording and clear history separately.
