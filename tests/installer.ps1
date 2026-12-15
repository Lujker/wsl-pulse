# Run only on a fresh hosted runner. Never replace a local installation.
$ErrorActionPreference = 'Stop'
if ($env:GITHUB_ACTIONS -ne 'true' -or $env:RUNNER_ENVIRONMENT -ne 'github-hosted') {
    throw 'The install and removal test requires a hosted GitHub runner'
}
Set-Location "$PSScriptRoot\.."
$root = Join-Path $env:RUNNER_TEMP 'WSLPulse-Test'
if (Test-Path $root) { throw 'Test directory already exists' }
$settings = 'HKCU:\Software\WSL Pulse'
if (Test-Path $settings) { throw 'The installation test requires an empty user profile' }
$argsSetup = '/SP- /VERYSILENT /SUPPRESSMSGBOXES /NORESTART /DIR="' + $root + '"'
$p = Start-Process .\build\release\WSL-Pulse-Setup-x64.exe -ArgumentList $argsSetup -WindowStyle Hidden -Wait -PassThru
if ($p.ExitCode) { throw "Setup exit $($p.ExitCode)" }
$before = (Get-FileHash .\build\WslPulse.exe).Hash
if ((Get-FileHash "$root\WslPulse.exe").Hash -ne $before) { throw 'Installed binary differs' }
# Reinstall over the same directory with synthetic per-user values.
$sample = @{
    'Desktop.v1' = '{"home":8,"density":1}'
    'Sequence.v1' = '[{"type":"time","delay":5}]'
    'Rules.v1' = '[{"enabled":false,"label":"fixture"}]'
    'Runtime/Fixture' = "7 15`n`n+user/example.service"
    'Environment.v1' = '{"fixture":"preserve-on-reinstall"}'
}
if (!(Test-Path $settings)) { New-Item -Path $settings | Out-Null }
foreach ($key in $sample.Keys) {
    New-ItemProperty -LiteralPath $settings -Name $key -Value $sample[$key] -PropertyType String -Force | Out-Null
}
$again = Start-Process .\build\release\WSL-Pulse-Setup-x64.exe -ArgumentList $argsSetup -WindowStyle Hidden -Wait -PassThru
if ($again.ExitCode -or (Get-FileHash "$root\WslPulse.exe").Hash -ne $before) { throw 'Reinstallation failed' }
foreach ($key in $sample.Keys) {
    if ((Get-ItemPropertyValue -LiteralPath $settings -Name $key) -cne $sample[$key]) { throw "Setting changed on reinstall: $key" }
}
Expand-Archive .\build\release\WSL-Pulse-Portable-x64.zip -DestinationPath "$env:RUNNER_TEMP\portable"
if ((Get-FileHash "$env:RUNNER_TEMP\portable\WslPulse.exe").Hash -ne $before) { throw 'Portable binary differs' }
# Exercise the packaged service on a disposable hosted runner only.
# No production service, user profile or Windows startup entry is changed.
if ($env:GITHUB_EVENT_NAME -eq 'push') {
    $id = 'WslPulsePrivileged'
    $serviceKey = "HKLM:\SYSTEM\CurrentControlSet\Services\$id"
    $folder = Join-Path $env:ProgramFiles 'WSL Pulse Privileged'
    if ((Test-Path $serviceKey) -or (Test-Path $folder)) { throw 'Expected a clean service environment' }
    $identity = [Security.Principal.WindowsIdentity]::GetCurrent()
    $sid = $identity.User.Value
    if (![Security.Principal.WindowsPrincipal]::new($identity).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
        throw 'Service test requires the hosted runner administrator'
    }
    function Invoke-PulseServiceTest([string]$Operation, [int]$Mask) {
        $params = "--pulse-service $Operation $sid $Mask"
        $proc = Start-Process "$root\WslPulse.exe" -ArgumentList $params -WindowStyle Hidden -PassThru -Wait
        if ($proc.ExitCode) { throw "Service $Operation failed with $($proc.ExitCode)" }
        if ($Operation -eq 'remove') { return }
        $info = Get-CimInstance Win32_Service -Filter "Name='$id'"
        $expectedState = if ($Operation -eq 'stop') { 'Stopped' } else { 'Running' }
        $command = '"' + $folder + '\WslPulseService.exe" --service ' + $sid + ' ' + $before.ToLowerInvariant() + ' ' + $Mask
        if ($info.State -ne $expectedState -or $info.StartMode -ne 'Auto' -or $info.PathName -cne $command) {
            throw "Unexpected service state after $Operation"
        }
        if ((Get-FileHash "$folder\WslPulseService.exe").Hash -ne (Get-FileHash .\build\WslPulseService.exe).Hash) {
            throw 'Service executable differs from the build'
        }
    }
    Invoke-PulseServiceTest install 1
    try {
        Invoke-PulseServiceTest stop 1
        Invoke-PulseServiceTest start 1
        Invoke-PulseServiceTest update 3
    } finally {
        Invoke-PulseServiceTest remove 3
    }
    if ((Test-Path $serviceKey) -or (Test-Path "$folder\WslPulseService.exe")) { throw 'Service removal incomplete' }
    Write-Host 'Automatic service registration, stop, start, permission update and removal verified.'
}
$p = Start-Process "$root\unins000.exe" -ArgumentList '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART' -WindowStyle Hidden -Wait -PassThru
if ($p.ExitCode -or (Test-Path "$root\WslPulse.exe")) { throw 'Uninstall failed' }
Write-Host 'Installer, profile preservation on reinstall, portable package and uninstaller verified.'
