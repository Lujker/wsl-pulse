[WSL Pulse](../../README.md)  /  [Русский](automation.ru.md)

# Startup and automation

**Automations → Editor** opens one board with Windows, the Pulse queue, saved workflows and a card for every registered distribution. The pinned Windows shortcuts open **Services** and **Startup**. Viewing the board does not enable automatic launches.

[![Sample board with a 15-second delay before Ubuntu starts](../board.png)](../board.png)

## Try a manual workflow

1. Add a **Group**, enable **Workflow mode** and choose a manual trigger. An ordinary group keeps steps together without adding a trigger.
2. Press **A** and drag a delay and a notification into the group. Connect the right port of the delay to the left port of the notification. Select the line to edit its condition or delay. A reference link alone never starts a step.
3. Choose **Simulate** to check the route without running commands or sending messages. **Apply** saves board changes. **Revert** discards pending edits. Apply changes before quitting Pulse. Changes to system settings may require separate confirmation.
4. Choose **Run** on the saved manual workflow for a real execution. Look for its result in **Activity log**.

The library contains 44 block types. Use **Simulation only** for HTTP, Docker, file operations and complex AND/OR joins. Existing workflows retain their original format.

Ctrl-click or Shift-drag to select several blocks. Ctrl+G groups steps on the same level. Ctrl+Shift+G dissolves an ordinary group. Ctrl+D duplicates, Delete removes, Ctrl+Z undoes and Ctrl+Y redoes.

## Sign-in order

1. Select a workflow group on the board. Choose the Windows sign-in trigger, connect its actions and check the route. Enable the workflow and make sure Pulse starts at sign-in.
2. Select **Pulse queue**. Drag items under **At Windows sign-in** in the properties panel and choose **Apply**. The queue takes one position. Reorder its steps separately under **Queue steps**.
3. At the next sign-in, Pulse skips disabled workflows. New workflows follow the queue by default. Add a readiness condition when you need to wait for an application. If WSL takes more than 15 seconds to initialize, available Windows workflows can run ahead of the queue.

Windows startup items, distribution policies and workflows triggered by other events run independently.

## Distribution startup

In **Automations → Editor**, select the distribution on the board. Set the sign-in delay and recovery policy in its properties. Pulse stores separate policies per Windows user.

Expand the card to inspect its units. Use **Services and timers** in the properties panel to change the order. Review the required units and choose **Apply**.

- **Start at sign-in** starts the distribution after a delay of 0–300 seconds. A distribution can exit again without a workload.
- **Keep running** holds a private input pipe open to `/bin/cat`. Recovery can restart an unexpected stop. Stopping a distribution closes all its sessions and can lose unsaved work.
- **Services and timers** supports 32 entries. Drag to reorder them. Eco mode skips optional units. System units run as Linux root. With keep-alive, Pulse checks these services about every 45 seconds. Repeated failures back off.
- **Before Windows sign-in** creates an independent Task Scheduler boot task for this account, with administrator approval. It runs the system WSL client and `/bin/sleep infinity` at limited privilege using S4U. Windows account policy, WSL availability before sign-in and the Linux image can affect startup. Test on your machine. Recovery and Pulse service checks begin when Pulse runs. **Remove the boot task here before uninstalling.** It survives removing Pulse. Deleting the task does not terminate Linux.
- Linked profiles retain their external tasks. Check for conflicts before changing startup settings.

**Automatic sign-in** is optional and separate. After confirmation Pulse downloads [Microsoft Sysinternals Autologon](https://learn.microsoft.com/en-us/sysinternals/downloads/autologon), verifies its signature, publisher and product, then opens it. Check the account, enter the Windows password in Microsoft's dialog and select **Enable**. Use **Disable** to revert. Pulse never receives the password. Anyone at the PC can access the session and administrators can recover the stored credential. Avoid this on shared devices.

**Settings** includes compact previews, hover delay, full-screen visibility, WSL polling, drag-and-drop layout and quick actions.

**Startup apps** groups Windows and each registered distribution in one tree. Expand applications, tasks, services, timers and scripts. Search across branches or filter by source and state. A lock marks read-only entries regardless of their startup state. User switches change the Windows sign-in approval, leaving the command and arguments intact. Unknown approval formats remain read-only. The plus button adds a user Run entry or shortcut. The application group also lets you choose a local executable for Pulse with up to 3,600 seconds of delay. Restore transferred items before removing Pulse.

Select **Pulse queue** on the board. Drag items in **Queue steps** or change the links for connected steps. Review delays, readiness conditions, timeouts and failure actions. Choose **Apply** to save. **Run queue** executes real actions. Arguments are stored in the Windows profile. Keep secrets out of them.

Use the distribution branch in **Startup apps** to manage systemd units in running distributions. Transfer is limited to eligible user services and timers. Ensure the distro starts before those steps. The optional Linux script editor needs Python 3 and owns one tagged user cron entry and one tagged boot command per distribution. A boot script must be a root-owned .sh file under /usr/local/sbin. An existing unrelated boot command is protected.

## Switch environments

Open **Optimizer → Profiles** and compare **Gaming** with **Original**. Duplicate a preset to choose which future Pulse launches to skip. Protect essential items across profiles. Required WSL units stay protected. Changes leave running processes, native startup and manual WSL holds alone. Use **Revert** to return to the previous profile.

Switch from the tray, enable Ctrl+Alt+0…9 or choose a daily time or an application. A temporary application profile returns when the app exits. The optional free RAM check waits up to two minutes before launching an app.

[![Gaming profile with sample entries](../profiles.png)](../profiles.png)

## Templates and scripts

Press **A** on the board and expand **Templates and scripts**. Choose a template, review its targets, arguments and distributions, then simulate the route. Check the execution mode before enabling a workflow. Daily schedules use local time and require Pulse to be running.

### Data and notifications

Simulation previews messages without sending Windows notifications.

Add **Notification** to a workflow or queue. During a real run, Pulse logs the text in **Activity log** and requests a standard or silent Windows notification or a tray balloon. Windows may suppress banners. If integration is unavailable, standard messages use the tray and silent messages stay in history. If Windows disables notifications, Pulse respects that setting. Simulation only previews the message. **Journal** records text only. Keep secrets out of both. With value insertion enabled, `CPU · {load}%` uses the output named `load` from the current run. Missing values appear as `?`. Commands and arguments never expand these tokens.

Choose a trigger, enable the workflow and apply the changes. Check the **Activity log** after a real run.

## Inspect and control a service

Choose **Services** and a running distribution with systemd. Pulse combines the system and user managers' loaded units and installed definitions. Right-click a unit for actions. Check the list for PID, task count, memory and cumulative CPU time when available. Pin it for the taskbar preview. Starting, stopping or restarting a unit leaves systemd startup policy unchanged. Templates and names that need escaping are unsupported.

In **Automations → Editor**, choose Windows or a distribution. Select a service to monitor or start, or choose an executable for an app trigger or launch action. Windows service rules run without elevation. A stopped service trigger requires an observed running-to-stopped transition.
