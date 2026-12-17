[WSL Pulse](../../README.md)  /  [Русский](automation.ru.md)

# Startup and automation

**Automations → Editor** opens one board with Windows, the Pulse queue, saved workflows and a card for every registered distribution. The pinned Windows shortcuts open **Services** and **Startup**. Viewing the board does not enable automatic launches.

[![Sample board with a 15-second delay before Ubuntu starts](../board.png)](../board.png)

## Try a manual workflow

1. Add a **Group**, enable **Workflow mode** and choose a manual trigger. An ordinary group keeps steps together without adding a trigger.
2. Press **A** and drag a delay and a notification into the group. Connect the right port of the delay to the left port of the notification. Select the line to edit its condition or delay. A reference link alone never starts a step.
3. Choose **Simulate** to check the route without running commands or sending messages. **Apply** saves board changes. **Revert** discards pending edits. Apply changes before quitting Pulse. System controls and advanced editors have separate confirmations.
4. Choose **Run** on the saved manual workflow for a real execution. Look for its result in **Activity log**.

The library contains 44 block types. Use **Simulation only** for HTTP, Docker, file operations and complex AND/OR joins. Existing workflows retain their original format. Select a saved card and choose **Advanced editor** for detailed settings.

Ctrl-click or Shift-drag to select several blocks. Ctrl+G groups steps on the same level. Ctrl+Shift+G dissolves an ordinary group. Ctrl+D duplicates, Delete removes, Ctrl+Z undoes and Ctrl+Y redoes.

## Sign-in order

1. In the advanced editor, choose **New**, name the workflow and select the Windows sign-in trigger. Connect blocks from the library, preview the route, enable it and save. Check that Pulse starts at sign-in.
2. Open **Order**. Drag a card, connect it to its predecessor or set a position with the pencil. The Pulse queue takes one position. Open it to arrange its steps. Save the order.
3. At the next sign-in, Pulse skips disabled workflows. New workflows follow the queue by default. Add a readiness condition when you need to wait for an application. If WSL takes more than 15 seconds to initialize, available Windows workflows can run ahead of the queue.

Windows startup items, distribution policies and workflows triggered by other events run independently.

## Distribution startup

Double-click or right-click a service or timer card, or use its pencil, to replace the unit, set a position or skip it in Eco. You can also drag a connection to reorder units. Save the profile. The Windows, Pulse, delay and distribution cards configure fixed startup stages.

Open **Automations → Editor**, select the distribution and choose **Advanced**. Pulse stores separate policies per Windows user. Sign-in and keep-alive switches apply immediately. Choose **Save profile** after editing the delay, recovery or services.

- **Start at sign-in** starts the distribution after a delay of 0–300 seconds. A distribution can exit again without a workload.
- **Keep running** holds a private input pipe open to `/bin/cat`. Recovery can restart an unexpected stop. Stopping a distribution closes all its sessions and can lose unsaved work.
- **Services and timers** supports 32 entries. Drag to reorder them. Eco mode skips optional units. System units run as Linux root. With keep-alive, Pulse checks these services about every 45 seconds. Repeated failures back off.
- **Before Windows sign-in** creates an independent Task Scheduler boot task for this account, with administrator approval. It runs the system WSL client and `/bin/sleep infinity` at limited privilege using S4U. Windows account policy, WSL availability before sign-in and the Linux image can affect startup. Test on your machine. Recovery and Pulse service checks begin when Pulse runs. **Remove the boot task here before uninstalling.** It survives removing Pulse. Deleting the task does not terminate Linux.
- Linked profiles retain their external tasks. Check for conflicts before changing startup settings. **Check saved profile** checks the policy without starting WSL. **History** retains the last 200 Pulse events locally.

**Automatic sign-in** is optional and separate. After confirmation Pulse downloads [Microsoft Sysinternals Autologon](https://learn.microsoft.com/en-us/sysinternals/downloads/autologon), verifies its signature, publisher and product, then opens it. Check the account, enter the Windows password in Microsoft's dialog and select **Enable**. Use **Disable** to revert. Pulse never receives the password. Anyone at the PC can access the session and administrators can recover the stored credential. Avoid this on shared devices.

**Settings** includes compact previews, hover delay, full-screen visibility, WSL polling, drag-and-drop layout and quick actions.

**Startup apps** groups Windows and each registered distribution in one tree. Expand applications, tasks, services, timers and scripts. Search across branches or filter by source and state. A lock marks read-only entries regardless of their startup state. User switches change the Windows sign-in approval, leaving the command and arguments intact. Unknown approval formats remain read-only. The plus button adds a user Run entry or shortcut. The application group also lets you choose a local executable for Pulse with up to 3,600 seconds of delay. Restore transferred items before removing Pulse.

**Pulse queue → Order and conditions** runs saved steps at sign-in when Pulse starts with Windows. Drag to reorder or wire an output to the step that should follow it. Ctrl+Z and Ctrl+Y undo and redo changes. Edit a step for its position, delay, readiness or resource condition, timeout and failure policy. **Check** previews the minimum elapsed times without launching anything. **Run now** actually executes steps. Cancelling skips pending steps without interrupting an active process. Arguments are stored locally in the Windows profile. Never include secrets. Existing automation rules and distribution launch policies remain independent.

Use the distribution branch in **Startup apps** to manage systemd units in running distributions. Transfer is limited to eligible user services and timers. Ensure the distro starts before those steps. The optional Linux script editor needs Python 3 and owns one tagged user cron entry and one tagged boot command per distribution. A boot script must be a root-owned .sh file under /usr/local/sbin. An existing unrelated boot command is protected.

## Switch environments

Open **Optimizer → Profiles** and compare **Gaming** with **Original**. Duplicate a preset to choose which future Pulse launches to skip. Protect essential items across profiles. Required WSL units stay protected. Changes leave running processes, native startup and manual WSL holds alone. Use **Revert** to return to the previous profile.

Switch from the tray, enable Ctrl+Alt+0…9 or choose a daily time or an application. A temporary application profile returns when the app exits. The optional free RAM check waits up to two minutes before launching an app.

[![Gaming profile with sample entries](../profiles.png)](../profiles.png)

## Advanced editor · workflow canvas

In **Advanced editor → Templates**, choose **Network ready**, then **Simulate → Fail #1**. Compare the red path with **All succeed**. Simulation runs no commands and adds only configured delays. Gate waits can extend the actual run.

- Drag a block from the library or pull a port onto empty space. Double-click a node to edit it. Triggers include sign-in, daily time, memory pressure, app start and resume.
- Connect Success or Error to an input. An output has one destination. Paths can merge. A timeout follows the error path. Right-click a link to disconnect it or a block to copy or bypass it. Bypassed nodes on wired boards follow the success path.
- Scroll to zoom, drag the grid to pan and press **F** to fit. Use **Ctrl+Z** and **Ctrl+Y** for undo and redo or **Ctrl+D** to duplicate the selected node. Save to retain positions.
- Use up to 20 main steps. Cyclic wires are rejected. Keep drafts off until all active steps are connected and review targets, arguments and distributions before enabling. Legacy workflows still work. Explicit links require a version that supports the canvas.

[![Network workflow with a fallback branch](../workflow.png)](../workflow.png)

**Automations → Editor → distribution → Advanced** reads the existing per-user profile, including system and user units, timers and optional steps. Existing profiles run through their original engine and are never cloned into new rules. Use **Scenarios** to create separate rules and workflows. **Templates** includes the WSL health check, home directory backup and listening port scripts. **Test rule** simulates the condition without applying changes. Daily schedules use local time and require Pulse to be running. Backup writes a local archive of readable files under `/home` to `%LOCALAPPDATA%\WSL Pulse\Backups`. Check free space first.

### Data and notifications

Choose **CPU threshold → Simulate**, change the sample load from 35 to 82 and press Tab. At 35% the workflow logs the reading. At 82% it also previews a notification. Simulation uses sample readings and sends no Windows notifications.

Add **Notification** to a workflow or queue. During a real run, Pulse logs the text in **Activity log** and requests a standard or silent Windows notification or a tray balloon. Windows may suppress banners. If integration is unavailable, standard messages use the tray and silent messages stay in history. If Windows disables notifications, Pulse respects that setting. Simulation only previews the message. **Journal** records text only. Keep secrets out of both. With value insertion enabled, `CPU · {load}%` uses the output named `load` from the current run. Missing values appear as `?`. Commands and arguments never expand these tokens.

- Wire the execution order first. Drag from a bottom output to a matching input. Dotted violet lines carry integers and orange lines carry booleans. Use unique output names starting with an ASCII letter, up to 24 letters, digits or underscores.
- Compare a reading or combine flags with AND, OR and NOT. Branch takes the Yes or No path and stops if its input is unavailable. Readiness gates and timeouts are separate. Use a Linux unit ID such as `system/example.service`. Readings inside WSL require a running distribution.
- Use the same group label to frame related nodes. Save a connected workflow of checks, logic, waits and messages to add it to **My components**. Inserting a component takes a snapshot. Later changes to the original do not update copies.
- Subgraph runs a single snapshot. Repeat runs 1–10 passes up to 300 seconds apart and stops on failure. Parallel waits for all 2–4 independent checks. Only one nesting level is supported. Launch apps, scripts and services on the main path. The parent timeout covers the whole block. Up to 24 messages are delivered when the block completes.
- Choose an event, enable the workflow and save for real execution. The sign-in trigger requires Pulse to start at sign-in. The eye button shows the current or most recent workflow trace. Pause takes effect between main steps. An operation in progress can finish.

## Inspect and control a service

Choose **Services** and a running distribution with systemd. Pulse combines the system and user managers' loaded units and installed definitions. Select a unit for PID, task count, memory and cumulative CPU time when available. Pin it for the taskbar preview. Starting, stopping or restarting a unit leaves systemd startup policy unchanged. Templates and names that need escaping are unsupported.

In **Automations → Editor**, choose Windows or a distribution. Select a service to monitor or start, or choose an executable for an app trigger or launch action. Windows service rules run without elevation. A stopped service trigger requires an observed running-to-stopped transition.
