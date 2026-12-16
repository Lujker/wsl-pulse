[WSL Pulse](../../README.md)  /  [Русский](access.ru.md)

# Permissions and privacy

## Administrator mode

Open **Settings → Permissions**. Pulse starts with normal permissions. Without the service the shield requests temporary access until you exit Pulse.

1. Choose which manual actions to allow. Permissions cover service control, service startup types, shared startup entries, eligible scheduled tasks and Windows power plans.
2. Select **Install and enable**. Review the list and confirm UAC using the same administrator account. The optional WSL Pulse Service starts automatically with Windows. The desktop app can start at sign-in independently via **Settings → General**.
3. Restarting Pulse or Windows restores access for the same account and executable without another UAC prompt. Confirm each actual change in a Windows dialog. The shield toggles persistent access. Turning it off leaves the service installed. Use **Remove** to uninstall it.

The service runs as LocalSystem from a protected folder under Program Files. It accepts a limited set of local requests from the authorized account and checks the executable SHA-256. It has no command or script execution interface. Reducing the selected permissions takes effect immediately. Granting additional rights beyond the original selection, changing the Pulse binary, or maintaining the service requires UAC. After a Pulse update, select **Update permissions and service** to authorize the new version. Portable users should remove the service before deleting the executable.

**System startup** filters the startup tree to Windows services and supported all-user Run entries. Use the status column to choose a service startup type. The original state remains visible until Windows confirms the change. To switch power plans, select an existing scheme under **Permissions**.

In **Services**, select a Windows service to request start or stop or change its startup type. Disabling startup leaves a running service running. Windows permissions, protected services and dependencies still apply. In **Startup apps**, supported machine Run and Run32 entries can be enabled or disabled for all users. Pulse leaves their commands intact. Unknown approval formats and personal overrides stay read-only. Confirm each elevated action separately. Scripts, sign-in rules, WSL and MCP keep their normal permissions.

## Connect an optional local agent

In **Settings → MCP**, start with **Summary only**. Copy **Show JSON** into your trusted client to use `WslPulse.exe --mcp` over stdio. The summary includes aggregate memory, profile options, rule types and startup order. A client may forward data to its provider. The configuration contains your local path. Keep it private.

**Summary and drafts** allows a single proposal for a profile, Windows notification rule, wait or notification block, or a full workflow. Review it in Pulse, save through the editor, then dismiss the proposal. The agent cannot run commands or apply a draft. MCP defaults to off and is unavailable when elevated.

Use `pulse_propose_workflow` with the current `pulse_summary` revision and a unique request ID. Review opens a disabled draft. Use zero-based indices for the entry and both outputs. Set `okTo` to -1 to end or omit `failTo` to stop on failure. The tool accepts `wait`, `note`, `distro`, `unit`, `service`, `log`, `probe`, `compare`, `logic`, `branch`, `sub`, `parallel` and `repeat` nodes. Choose apps, scripts and arguments locally in Pulse. Example arguments follow.

```json
{
  "name": "Network after resume",
  "revision": "<pulse_summary.revision>",
  "requestId": "review-01",
  "trigger": "resume",
  "startAt": 0,
  "steps": [
    {
      "kind": "wait",
      "name": "Network",
      "gate": "net",
      "timeout": 60,
      "okTo": 1,
      "failTo": 2
    },
    {
      "kind": "note",
      "name": "Online",
      "okTo": -1
    },
    {
      "kind": "note",
      "name": "Offline",
      "okTo": -1
    }
  ]
}
```

In 1.11.0 **Summary and drafts** also enables `pulse_inspect_workflow`. Pass the current revision and a zero-based rule index to inspect wiring, step kinds and timing without private names, paths, arguments or message text. To propose replacement of an existing workflow, include its `index` and a complete new workflow. The user reviews the replacement before saving. It starts disabled.

Use `probe` with `sensor` and `out` to name a value. A `compare` node takes `arg`, `op` (gt, ge, lt, le, eq or ne), integer `value` and boolean output name `out`. A `branch` follows `okTo` for true and `failTo` for false. Set `format` to true for substitutions in `note` and `log`. For composition, `parts` contains saved rule indices. See [Workflow canvas](automation.md) for limits.

## Privacy and integration

The chart cache in %LOCALAPPDATA%\WSL Pulse\graph-cache-v1.dat contains timestamps and aggregate readings only, with no names or commands. The separate optional Optimizer history can include process names. The app sends no telemetry. The optional Tribute link opens a donation page in the browser. Every 30 seconds by default it queries `wsl.exe --list --quiet` and `wsl.exe --list --running --quiet`. These can contact the WSL service. These list queries run no commands inside distributions. A question mark means the query failed. A dash means a reading is unavailable.

**Profile** is optional. A trusted shortcut at `%LOCALAPPDATA%\WSL Pulse\Controller.lnk` opens on click. An explicitly enabled local profile can instead supply a separate controller. A migrated profile can run without the controller. A local profile can check a loopback HTTP response, the Linux ingress listener and the reverse connection separately. If a local network monitor supplies a fresh status, Pulse can also show LAN SSH, direct HTTP and HTTPS via a proxy. Stale results turn gray after 90 seconds. A failed endpoint check does not imply that the proxy service has stopped. No controller or service configuration ships in the release. Keep private settings and screenshots out of public reports.

<details><summary>Local controller interface</summary>

Use a trusted `%LOCALAPPDATA%\WSL Pulse\PulseControl.exe` and set the DWORD `LocalProfile` to 1 in the preferences key. Restart Pulse as a standard user. Opening Profile requests `status`. Profile actions request confirmation before passing exactly one argument, `on`, `eco`, `restart` or `off`. The controller defines their effects. It must handle its own permissions and timeouts and exit when complete.

Return UTF-16LE text on stdout with a summary line and up to 12 status lines prefixed by `+`, `-` or `?`. Prefix the summary with `!` for a diagnostic. Nonzero exit codes indicate failure. The monitor never invokes the controller during automatic sampling.

</details>
