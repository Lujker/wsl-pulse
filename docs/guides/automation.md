[WSL Pulse](../../README.md)  /  [Русский](automation.ru.md)

# Startup and automation

## Distribution startup

Open **Automations → Startup** and choose a distribution. Pulse stores separate policies per Windows user. Sign-in and keep-alive switches apply immediately. Choose **Save profile** after editing the delay, recovery or services.

- **Start at sign-in** starts the distribution after a delay of 0–300 seconds. A distribution can exit again without a workload.
- **Keep running** holds a private input pipe open to `/bin/cat`. Recovery can restart an unexpected stop. Stopping a distribution closes all its sessions and can lose unsaved work.
- **Services and timers** supports 32 entries. Drag to reorder them. Eco mode skips optional units. System units run as Linux root. With keep-alive, Pulse checks these services about every 45 seconds. Repeated failures back off.
- **Before Windows sign-in** creates an independent Task Scheduler boot task for this account, with administrator approval. It runs the system WSL client and `/bin/sleep infinity` at limited privilege using S4U. Windows account policy, WSL availability before sign-in and the Linux image can affect startup. Test on your machine. Recovery and Pulse service checks begin when Pulse runs. **Remove the boot task here before uninstalling.** It survives removing Pulse. Deleting the task does not terminate Linux.
- Linked profiles retain their external tasks. Check for conflicts before changing startup settings. **Check saved profile** checks the policy without starting WSL. **History** retains the last 200 Pulse events locally.

**Automatic sign-in** is optional and separate. After confirmation Pulse downloads [Microsoft Sysinternals Autologon](https://learn.microsoft.com/en-us/sysinternals/downloads/autologon), verifies its signature, publisher and product, then opens it. Check the account, enter the Windows password in Microsoft's dialog and select **Enable**. Use **Disable** to revert. Pulse never receives the password. Anyone at the PC can access the session and administrators can recover the stored credential. Avoid this on shared devices.

**Settings** includes compact previews, hover delay, full-screen visibility, WSL polling, drag-and-drop layout and quick actions.

**Startup apps** groups Windows and each registered distribution in one tree. Expand applications, tasks, services, timers and scripts. Search across branches or filter by source and state. A lock marks read-only entries regardless of their startup state. User switches change the Windows sign-in approval, leaving the command and arguments intact. Unknown approval formats remain read-only. The plus button adds a user Run entry or shortcut. The application group also lets you choose a local executable for Pulse with up to 3,600 seconds of delay. Restore transferred items before removing Pulse.

**Automations → Pulse startup queue** runs saved steps at sign-in when Pulse starts with Windows. Drag to reorder, edit a step for its position, delay, readiness or resource condition, timeout and failure policy. **Check** previews the minimum elapsed times without launching anything. **Run now** actually executes steps. Cancelling skips pending steps without interrupting an active process. Arguments are stored locally in the Windows profile. Never include secrets. Existing automation rules and distribution launch policies remain independent.

Use the distribution branch in **Startup apps** to manage systemd units in running distributions. Transfer is limited to eligible user services and timers. Ensure the distro starts before those steps. The optional Linux script editor needs Python 3 and owns one tagged user cron entry and one tagged boot command per distribution. A boot script must be a root-owned .sh file under /usr/local/sbin. An existing unrelated boot command is protected.

## Switch environments

Open **Profiles** and compare **Gaming** with **Original**. Duplicate a preset to choose which future Pulse launches to skip. Protect essential items across profiles. Required WSL units stay protected. Changes leave running processes, native startup and manual WSL holds alone. Use **Revert** to return to the previous profile.

Switch from the tray, enable Ctrl+Alt+0…9 or choose a daily time or an application. A temporary application profile returns when the app exits. The optional free RAM check waits up to two minutes before launching an app.

[![Gaming profile with sample entries](../profiles.png)](../profiles.png)

## Try a workflow

In **Automations → Scenarios → Templates**, open **Network ready**, choose **Dry run** and simulate failure at step 1. Compare both routes. Drag blocks to reorder, edit timeouts and use forward jumps for recovery. A workflow supports up to 20 steps. Importing a version 1 JSON component creates a disabled draft. Review all commands, arguments and target distributions before enabling. The preview simulates conditions. It cannot predict external command results.

[![Network workflow with a fallback branch](../workflow.png)](../workflow.png)

**Automations → Startup** reads the existing per-user profile, including system and user units, timers and optional steps. Existing profiles run through their original engine and are never cloned into new rules. Use **Scenarios** to create separate rules and workflows. **Templates** includes the WSL health check, home directory backup and listening port scripts. **Test rule** simulates the condition without applying changes. Daily schedules use local time and require Pulse to be running. Backup writes a local archive of readable files under `/home` to `%LOCALAPPDATA%\WSL Pulse\Backups`. Check free space first.

## Inspect and control a service

Choose **Services** and a running distribution with systemd. Pulse combines the system and user managers' loaded units and installed definitions. Select a unit for PID, task count, memory and cumulative CPU time when available. Pin it for the taskbar preview. Starting, stopping or restarting a unit leaves systemd startup policy unchanged. Templates and names that need escaping are unsupported.

In **Automations → Scenarios**, choose Windows or a distribution. Select a service to monitor or start, or choose an executable for an app trigger or launch action. Windows service rules run without elevation. A stopped service trigger requires an observed running-to-stopped transition.
