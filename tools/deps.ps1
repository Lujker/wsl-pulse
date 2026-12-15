$ErrorActionPreference = 'Stop'
Set-Location "$PSScriptRoot\.."
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
function Get-VerifiedFile($Path, $Url, $Hash, $Cache) {
    if (!(Test-Path $Path) -or (Get-FileHash $Path).Hash -ne $Hash) {
        if ($Cache -and (Test-Path $Cache)) { Copy-Item $Cache $Path -Force }
        else { Invoke-WebRequest -UseBasicParsing -Uri $Url -OutFile $Path }
        if ((Get-FileHash $Path).Hash -ne $Hash) { throw "Unexpected checksum: $Path" }
    }
}
Get-VerifiedFile 'build\json.hpp' 'https://raw.githubusercontent.com/nlohmann/json/v3.12.0/single_include/nlohmann/json.hpp' 'AAF127C04CB31C406E5B04A63F1AE89369FCCDE6D8FA7CDDA1ED4F32DFC5DE63'
$v='1.0.3719.77'
$n="microsoft.web.webview2.$v.nupkg"
Get-VerifiedFile 'build\webview.zip' "https://api.nuget.org/v3-flatcontainer/microsoft.web.webview2/$v/$n" '2F6BE3A10A1A8D6D1FDE986AF4131DAB344F8181FFFE75590824E0F4B037ED73' "$HOME\.nuget\packages\microsoft.web.webview2\$v\$n"
if (!(Test-Path "build\webview-$v\build\native\x64\WebView2LoaderStatic.lib")) {
    Expand-Archive 'build\webview.zip' "build\webview-$v" -Force
}
