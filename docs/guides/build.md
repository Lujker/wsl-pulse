[WSL Pulse](../../README.md)

# Build and test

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
node tests/workspace.js
node tests/board.js
node tests/systems.js
node tests/studio.js
node tests/stop.js
build\widget.exe --stop-test
py -3 tests/linux_hooks.py
```

`build.cmd live` additionally checks live counters and WSL on a machine with WSL installed. It prints aggregate readings only.

To package locally, run `.\tools\package.ps1 -Compiler 'path\to\ISCC.exe'` in PowerShell with Inno Setup 7. Alternatively, `-FetchCompiler` verifies and unpacks a pinned compiler into the ignored build folder. Packages appear under `build\release`.

The [Windows workflow](../../.github/workflows/windows.yml) builds, tests, installs, compares hashes and uninstalls on a hosted Windows runner. A matching version tag publishes the packages and checksums to Releases. GitHub Pages serves the static site from `docs/`.

The terminal renderer and fit extension are pinned in [deps.ps1](../../tools/deps.ps1) and embedded with their licenses. Run the filesystem tests on Linux from the repository root. They use temporary directories and mock package cleanup.

```sh
python3 -I tests/linux_storage.py
python3 -I tests/linux_inspect.py
```
