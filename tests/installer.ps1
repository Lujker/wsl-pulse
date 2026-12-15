# Run only on a fresh hosted runner. Never replace a local installation.
$ErrorActionPreference = 'Stop'
if ($env:GITHUB_ACTIONS -ne 'true' -or $env:RUNNER_ENVIRONMENT -ne 'github-hosted') {
    throw 'The install and removal test requires a hosted GitHub runner'
}
Set-Location "$PSScriptRoot\.."
$root = Join-Path $env:RUNNER_TEMP 'WSLPulse-Test'
if (Test-Path $root) { throw 'Test directory already exists' }
$argsSetup = '/SP- /VERYSILENT /SUPPRESSMSGBOXES /NORESTART /DIR="' + $root + '"'
$p = Start-Process .\build\release\WSL-Pulse-Setup-x64.exe -ArgumentList $argsSetup -WindowStyle Hidden -Wait -PassThru
if ($p.ExitCode) { throw "Setup exit $($p.ExitCode)" }
$before = (Get-FileHash .\build\WslPulse.exe).Hash
if ((Get-FileHash "$root\WslPulse.exe").Hash -ne $before) { throw 'Installed binary differs' }
Expand-Archive .\build\release\WSL-Pulse-Portable-x64.zip -DestinationPath "$env:RUNNER_TEMP\portable"
if ((Get-FileHash "$env:RUNNER_TEMP\portable\WslPulse.exe").Hash -ne $before) { throw 'Portable binary differs' }
$p = Start-Process "$root\unins000.exe" -ArgumentList '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART' -WindowStyle Hidden -Wait -PassThru
if ($p.ExitCode -or (Test-Path "$root\WslPulse.exe")) { throw 'Uninstall failed' }
Write-Host 'Installer, portable package and uninstaller verified.'
