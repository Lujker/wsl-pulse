param([string]$Compiler, [switch]$FetchCompiler)
$ErrorActionPreference = 'Stop'
Set-Location "$PSScriptRoot\.."
$dir = Join-Path $PWD 'build\release'
$binary = Get-Item .\build\WslPulse.exe
$version = $binary.VersionInfo.ProductVersion
if (!$version -or ($env:GITHUB_REF_TYPE -eq 'tag' -and $env:GITHUB_REF_NAME -ne "v$version")) {
    throw 'Version resource and release tag must match'
}
if ($FetchCompiler) {
    $package = "$PWD\build\inno-setup.exe"
    $uri = 'https://github.com/jrsoftware/issrc/releases/download/is-7_1_1/innosetup-7.1.1-x64.exe'
    $expected = '8a5a6711c3766a6e5fb74f280ba0e3551e719ce94538d901fdbd1f8f9920b3f0'
    Invoke-WebRequest -Uri $uri -OutFile $package -UseBasicParsing
    if ((Get-FileHash $package).Hash -ne $expected -or (Get-AuthenticodeSignature $package).Status -ne 'Valid') {
        throw 'Compiler verification failed'
    }
    $toolDir = "$PWD\build\inno"
    $arguments = '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /CURRENTUSER /PORTABLE=1 /DIR="' + $toolDir + '"'
    $install = Start-Process $package -ArgumentList $arguments -WindowStyle Hidden -Wait -PassThru
    if ($install.ExitCode) { throw 'Compiler setup failed' }
    $Compiler = "$toolDir\ISCC.exe"
}
if (!$Compiler) { throw 'Specify -Compiler path\to\ISCC.exe or -FetchCompiler' }
& $Compiler /Qp .\packaging\pulse.iss
if ($LASTEXITCODE) { throw 'Installer build failed' }
$zip = "$dir\WSL-Pulse-Portable-x64.zip"
$setup = "$dir\WSL-Pulse-Setup-x64.exe"
Compress-Archive -LiteralPath $binary.FullName -DestinationPath $zip -Force
$hashes = foreach ($asset in $setup,$zip) {
    (Get-FileHash $asset).Hash.ToLowerInvariant() + '  ' + (Split-Path $asset -Leaf)
}
[IO.File]::WriteAllLines("$dir\SHA256SUMS.txt",[string[]]$hashes,[Text.Encoding]::ASCII)
$hashes
