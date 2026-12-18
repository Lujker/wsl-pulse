[WSL Pulse](../../README.md)  /  [Русский](install.ru.md)

# Install and update

## Get WSL Pulse

| Download for Windows x64 | When to use it |
| --- | --- |
| [**Download installer**](https://github.com/Lujker/wsl-pulse/releases/latest/download/WSL-Pulse-Setup-x64.exe) | Install for your account. Choose a desktop shortcut or start at sign-in. |
| [**Portable ZIP**](https://github.com/Lujker/wsl-pulse/releases/latest/download/WSL-Pulse-Portable-x64.zip) | Extract and run `WslPulse.exe`. No installation needed. |
| [SHA-256 checksums](https://github.com/Lujker/wsl-pulse/releases/latest/download/SHA256SUMS.txt) | Compare with `Get-FileHash .\WSL-Pulse-Setup-x64.exe -Algorithm SHA256` in PowerShell. |

The binaries are unsigned. Use the official releases linked above. Before a manual update or removal of the app, right-click the tray icon and choose **Exit monitor**. Uninstall the setup version from Windows Apps. For the portable version, remove the extracted executable.

The dashboard requires Microsoft Edge WebView2 Runtime. Monitoring works with standard user permissions. [Read the release notes](https://github.com/Lujker/wsl-pulse/releases/tag/v1.12.4)

## Set up WSL and Docker

Open **WSL → Set up WSL & Docker**. Review the detected components. Install the WSL platform first, restart Windows if requested, then choose a distribution. Complete the first Linux launch to create your user. Docker Desktop is optional. Its installer uses WinGet and may ask you to finish setup in Docker Desktop.

- **First launch.** Choose **Overview → Widgets** to arrange the dashboard. Open **Automations → Editor** and select a distribution on the board to inspect its launch settings and services. Enable Keep running only where needed.

## Update Pulse

Open **About → WSL Pulse updates**. Manual checks are the default. Choose daily checks or automatic download to contact GitHub for stable releases. Pulse compares version numbers and verifies the installer size and SHA-256 digest against release metadata. These builds are unsigned. Save drafts before confirming installation. Pulse exits and starts the regular Windows wizard. If you cancel the wizard, start Pulse again. Portable users can keep using ZIP releases instead of installing.

- **Manual upgrade.** Exit the monitor from the tray and install into the same folder. Pulse keeps your preferences and automations in your Windows profile. If you already installed the service, choose **Settings → Permissions → Update permissions and service** and confirm UAC for the new executable.
- **Shared PCs.** One optional service can be installed per machine. Persistent access belongs to the administrator account that installed it. Other users keep their own monitoring preferences. Supplying another account’s credentials at the UAC prompt does not grant persistent access.

Save shell work before closing Pulse for an update. Updating Pulse does not update WSL, Docker Desktop or Linux packages.

Setup shortcuts request the widget on first use. A portable launch without flags opens the dashboard.

| Launch option | Effect |
| --- | --- |
| `--tray` | Start with the dashboard hidden |
| `--widget` | Show the widget unless disabled in preferences |
| `--host` | Include WSL, VM, CPU and RAM for this launch |
