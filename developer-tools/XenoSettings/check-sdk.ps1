param([string]$LoaderRoot, [string]$ModKitRoot, [switch]$Sync)

$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$utf8 = [Text.UTF8Encoding]::new($false, $true)
function Compare-SdkFile([string]$Directory, [string]$Name) {
    $from = Join-Path $PSScriptRoot $Name
    $to = Join-Path $Directory $Name
    $reference = [IO.File]::ReadAllText($from, $utf8).Replace("`r`n", "`n")
    if ([IO.File]::Exists($to) -and [IO.File]::ReadAllText($to, $utf8).Replace("`r`n", "`n") -ceq $reference) { return }
    if (!$Sync) { throw "SDK mismatch: $to" }
    if (!(Test-Path -LiteralPath $Directory -PathType Container)) { throw "Missing SDK directory: $Directory" }
    Copy-Item -LiteralPath $from -Destination $to -Force
}
$targets = @(
    'mods/XenoBigGalaxy/Sources/Native/GalaxyGenerator/include',
    'mods/XenoBigGalaxy/Sources/Native/NextDay/include',
    'mods/XenoCoalitionSupplyLines/NativePlugin/include',
    'mods/XenoDomRangers/NativePlugin/include',
    'mods/XenoRangers/NativePlugin/include',
    'mods/XenoMusicFlow/SOURCE/Native/XenoMusicFlow',
    'developer-tools/XenoScriptHotReload/NativePlugin/include'
) | ForEach-Object { Join-Path $repo $_ }
if ($LoaderRoot) { $targets += Join-Path $LoaderRoot 'src' }
if ($ModKitRoot) {
    $kit = Join-Path $ModKitRoot 'srhd_modkit/sdk'
    $targets += $kit
    Compare-SdkFile $kit 'example.cpp'
}
foreach ($target in $targets) {
    Compare-SdkFile $target 'xeno_plugin_api.h'
    Compare-SdkFile $target 'xeno_settings_v1.h'
}
foreach ($id in 'XenoPBEngineFix','XenoModTabs') {
    Compare-SdkFile (Join-Path $repo "mods/$id/SOURCE/Native/$id") 'xeno_plugin_api.h'
}
Write-Host 'Host API V1 and SettingsV1 SDK copies match.'
