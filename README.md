# WSL Pulse

A small native Windows monitor for people who run Linux workloads alongside desktop apps.
See CPU load, available memory, network traffic and the state of your WSL distributions
without starting a Linux shell. The dashboard and tray menu support English and Russian.

## First preview

- A two-minute history of host CPU and physical memory use, sampled every two seconds.
- Receive and transmit rates across active hardware interfaces. Virtual adapters are excluded.
- All installed distributions, running first. Scroll over the panel to see more entries.
- A shared virtual machine memory estimate and a compact, optional taskbar widget.
- A local suggestion after five consecutive high samples (CPU at least 90% or memory at
  least 88%). A five-point recovery margin reduces flicker. No process or service is stopped.

## Build and run

Use 64-bit Windows 10 or 11, Visual Studio 2022 or newer with Desktop development with C++,
and a recent Windows SDK. No package restore or administrator account is required.
From a normal Command Prompt with the repository as the current directory, run

```bat
build.cmd
build\WslPulse.exe
```

The build also runs the core tests. Use `build.cmd live` on a machine with WSL to check live
counters and list queries. That test prints aggregate figures without distribution names.

| Option | Effect |
| --- | --- |
| `--tray` | Start with the dashboard hidden |
| `--widget` | Enable the compact distribution count and Vmmem strip |
| `--host` | Include host CPU and memory in the strip |

Left-click the tray icon to show the dashboard. Right-click for the language, widget,
refresh and exit commands. Escape or the close button hides the panel. F5 refreshes WSL.
Starting a second copy brings the first one forward. Runtime toggles last for the session.

The strip is an experimental, click-through overlay for a horizontal primary taskbar.
It follows the notification area or an adjacent Argus monitor without resizing Explorer.
It hides under the pointer and for full-screen windows. It can cover buttons on a crowded
taskbar. Turn it off from the tray if space is limited. Other shell layouts and mixed DPI
configurations may need adjustments.

## Reading the numbers

Windows CPU and RAM include the VM. Do not add Vmmem to the Windows total.
The VM number is the resident working set of VmmemWSL, falling back to Vmmem.
It can include Docker or other virtual machines, and compressed or paged memory may be
missing. It is not a per-distribution total or a promise of how much RAM closing WSL frees.
A VM may remain resident briefly after the last distribution stops.

The monitor refreshes the installed and running lists about every 30 seconds using
`wsl.exe --list --quiet` and `wsl.exe --list --running --quiet`. These can contact the WSL
service. There are no commands inside distributions. A question mark indicates that
the query failed. A dash indicates missing counter data.

## Local integration and privacy

No telemetry, history files, account or remote service. Samples stay in memory.
Names of installed distributions appear on the local dashboard, so check screenshots
before sharing. The optional **Controls** button opens a shortcut you supply at
`%LOCALAPPDATA%\WSL Pulse\Controller.lnk`. Only use a trusted shortcut. It is opened
on a click, never at startup. Without it the button refreshes the WSL list.

Keep user settings, shortcuts, credentials, debug captures, binaries and local plans
outside the source tree. The public source does not install a service, change login
settings, or configure a particular distribution.
