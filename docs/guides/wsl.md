[WSL Pulse](../../README.md)  /  [Русский](wsl.ru.md)

# WSL, files and terminal

Choose a running distribution under **WSL**. For a new PC, follow the [setup guide](install.md) first. Some tools require Python 3, systemd or the distribution’s package manager.

![WSL, files and terminal](../explorer.png)

## Work with files

1. Open **Storage**. Expand a folder with its arrow or select its name to enter it. Middle-click opens a separate tab. Use the breadcrumbs, Back and Forward to retrace your steps.
2. Pin often-used folders. **Files** toggles file visibility. Ctrl+F filters loaded entries. A large folder loads in pages of 300.
3. Right-click for properties, copy, move or rename. Properties show owner, group, permissions, timestamps and direct child counts. Text preview reads up to 64 KiB. Choose **Sizes** for a disk scan. You can stop it and keep partial results.
4. Drag one file from a local Windows drive into the desired folder or drag an item to Windows Explorer to copy it. Copies use the distribution user’s permissions and never replace an existing destination. Linux tree copies reject symbolic links and special files.

**Permanent deletion** runs as Linux root and can remove a whole directory. Check the distribution and path, type the exact name and confirm. There is no recycle bin. Mounted Windows drives and protected system locations are restricted.

## Open a terminal here

Right-click a directory and choose **Terminal here**. Drag the divider to adjust the panel. Expand it into **Terminal** and use the folder icon to follow the shell after changing directories. Choose the default shell, Bash, Zsh or sh for a new session. The shell must be installed.

Up to six sessions can stay open across tabs. Quick commands insert text for review. Closing the dashboard with a live session hides it. Closing the session, exiting Pulse or stopping the distribution can interrupt jobs. The shell may keep its own command history.

## Inspect and maintain a distribution

Use **Services**, **Logs** and **Packages** for context actions. In **Network**, inspect listeners and routes or manage local host entries. **Storage → Cleanup** shows package caches and archived logs. Select categories or choose recommended cleanup. The total is an upper bound because recent and active journal entries are kept. TRIM marks freed blocks. The Windows disk image can remain the same size.

**Manage → Backups** separates full TAR exports from home backups. A scheduled home backup needs Pulse running at the selected local time. Verify the archive and test restoration before relying on it. Check WSL and Docker Desktop versions separately in the component settings. Select **docker-desktop** for container, image, volume and network actions. Check volumes for persistent data before removal.

## WSL center

**Catalog** reads the live WSL list. In **Sources** you can connect [NixOS-WSL](https://github.com/nix-community/NixOS-WSL/releases/latest) and [CachyOS](https://github.com/CachyOS/cachyos-wsl/releases/latest). These are optional community releases. Connecting a source requests release metadata, and installing an image requires a separate confirmation. Pulse checks the x64 file name, release URL and SHA-256 digest. Additional HTTPS manifests use Microsoft's ModernDistributions format with Amd64Url.Url and Amd64Url.Sha256. Only use trusted publishers. A hash from the same feed checks integrity but does not authenticate the publisher. A local TAR or VHDX import requires a new instance name and an empty destination folder. Downloads and imports do not run the distro setup wizard automatically.

**Storage** distinguishes Windows allocation from Linux filesystem usage. RSS can include shared pages. Network traffic may be shared. Analyze cache sizes before clearing downloaded packages. Updates support apt, dnf or zypper where installed. They can restart services. Windows WSL engine updates affect all instances.

### Install another copy

Select an image and review the proposed instance name and location. Use a unique name and a separate empty folder for a second copy. Pulse checks existing registrations and paths before confirmation. For supported direct downloads, follow progress in the catalog and cancel while the cancel button is available. Registration cannot be interrupted from Pulse. Check the installed list before retrying.

### Stop or remove a distribution

**Stop** ends sessions. Save work first and choose how long Pulse should suspend recovery and automatic starts. The default is until a manual start, including across reboots. “Stopped” is the running state. The separate note describes the launch policy. External apps and tasks can still start WSL.

For an urgent stop, right-click the distribution and choose **Force stop now**. The emergency button in the title bar targets all WSL distributions and Docker Desktop. Shift + click targets WSL only, including any running Docker WSL backend. Forced stops can interrupt writes and lose data.

Stop the instance before exporting, cloning, compacting, moving or deleting it. For a backup choose a new TAR file outside the instance directory and verify it independently. A TAR export preserves files but omits Windows registration settings. Restore creates a new instance. When deleting, enter the exact registered name. Leaving the backup path empty and confirming permanent removal deletes the instance without making a new archive.

**Catalog → Sources** also accepts GitHub repository URLs for supported x64 WSL releases with a SHA-256 digest. Cached entries are for reference only. Refresh before installing.

An open dashboard polls running distributions for process and service data. The WSL tab can read Linux network information, storage statistics and recent journal warnings. Monitors check the running list before invoking Linux commands. Avoid simultaneous external shutdowns during sampling. The full window can be tested locally with `build\widget.exe --dashboard-smoke` and the optional `node tests/dashboard.js` browser test with playwright-core and Edge.
