param(
    [Parameter()]
    [ValidatePattern('^[0-9A-Za-z._-]+$')]
    [string]$Version = 'preview',

    [Parameter()]
    [switch]$Force,

    [Parameter()]
    [string]$OutputDirectory = 'dist',

    [Parameter()]
    [switch]$Split,

    [switch]$Numbered
)

$ErrorActionPreference = 'Stop'
$repoRoot = Split-Path -Parent $PSScriptRoot
& (Join-Path $repoRoot 'developer-tools/XenoSettings/check-sdk.ps1')
$configPath = Join-Path $PSScriptRoot 'release-set.json'
$config = Get-Content -LiteralPath $configPath -Raw -Encoding UTF8 | ConvertFrom-Json
$distRoot = Join-Path $repoRoot $OutputDirectory
$workRoot = Join-Path $distRoot ('.staging-' + $Version)
$bundleRoot = Join-Path $workRoot ('XenoMods-' + $Version)
$archivePath = Join-Path $distRoot ('XenoMods-' + $Version + '.zip')
$manifestPath = Join-Path $distRoot ('XenoMods-' + $Version + '.manifest.json')
$shaPath = Join-Path $distRoot ('XenoMods-' + $Version + '.sha256')
$backgroundArchivePath = Join-Path $distRoot ('XenoBackgrounds-' + $Version + '.zip')
$loaderArchivePath = Join-Path $distRoot ("$($config.loader.name)-$($config.loader.version).zip")

if ($Numbered) {
    if (!$Split) { throw '-Numbered requires -Split' }
    $archivePath = Join-Path $distRoot ('01-' + (Split-Path -Leaf $archivePath))
    $backgroundArchivePath = Join-Path $distRoot ('02-' + (Split-Path -Leaf $backgroundArchivePath))
    $loaderArchivePath = Join-Path $distRoot ('03-' + (Split-Path -Leaf $loaderArchivePath))
}

function Assert-WithinRepo([string]$Path) {
    $repoFull = [IO.Path]::GetFullPath($repoRoot).TrimEnd('\') + '\'
    $pathFull = [IO.Path]::GetFullPath($Path)
    if (-not $pathFull.StartsWith($repoFull, [StringComparison]::OrdinalIgnoreCase)) {
        throw "Refusing path outside repository: $pathFull"
    }
}

function Get-ModuleList([string[]]$Lines, [string]$Field) {
    $pattern = '^\s*' + [regex]::Escape($Field) + '\s*=(.*)$'
    foreach ($line in $Lines) {
        if ($line -match $pattern) {
            foreach ($value in ($Matches[1] -split ',')) {
                $name = $value.Trim()
                if ($name) { $name }
            }
        }
    }
}

$outputPaths = @($workRoot, $archivePath, $manifestPath, $shaPath)
if ($Split) {
    $outputPaths += @($backgroundArchivePath, $loaderArchivePath)
}
foreach ($path in $outputPaths) {
    Assert-WithinRepo $path
    if (Test-Path -LiteralPath $path) {
        if (-not $Force) {
            throw "Output already exists: $path. Pass -Force to replace generated output."
        }
        Remove-Item -LiteralPath $path -Recurse -Force
    }
}

$publicBuilder = Join-Path $PSScriptRoot 'build-public-folder.ps1'
if (-not (Test-Path -LiteralPath $publicBuilder -PathType Leaf)) {
    throw "Public folder builder is missing: $publicBuilder"
}
& $publicBuilder -OutputRoot $bundleRoot | Out-Null

if ($Numbered) {
    # Keep repository-only files outside the game folder. Link to the release tag.
    $readmePath = Join-Path $bundleRoot 'README.md'
    $readme = [IO.File]::ReadAllText($readmePath)
    $readme = $readme.Replace('](docs/images/', "](https://raw.githubusercontent.com/Xenomorphchyma/XenoMods/v$Version/docs/images/")
    $readme = $readme.Replace('](developer-tools/', "](https://github.com/Xenomorphchyma/XenoMods/blob/v$Version/developer-tools/")
    foreach ($folder in 'runtime','mods') {
        $readme = $readme.Replace("]($folder/", "](https://github.com/Xenomorphchyma/XenoMods/tree/v$Version/$folder/")
    }
    [IO.File]::WriteAllText($readmePath,$readme,[Text.UTF8Encoding]::new($false))
}

$publicConfig = Get-Content -LiteralPath (Join-Path $PSScriptRoot 'public-set.json') -Raw -Encoding UTF8 | ConvertFrom-Json
$publicNames = @($publicConfig.mods | ForEach-Object name)
$releaseMods = @($config.mods | Where-Object { $_.includeInArchive })
$releaseNames = @($releaseMods | ForEach-Object name)
if (($publicNames -join "`n") -ne ($releaseNames -join "`n")) {
    throw "public-set.json and release-set.json contain different public mod lists or order"
}

$included = @($releaseMods | ForEach-Object {
    $moduleInfo = Get-Content -LiteralPath (Join-Path $bundleRoot "Mods\$($config.category)\$($_.name)\ModuleInfo.txt")
    [ordered]@{
        name = $_.name
        version = $_.version
        dependencies = @(Get-ModuleList $moduleInfo 'Dependence')
        conflicts = @(Get-ModuleList $moduleInfo 'Conflict')
    }
})

$files = @(Get-ChildItem -LiteralPath $bundleRoot -File -Recurse | Sort-Object FullName | ForEach-Object {
    [pscustomobject]@{
        path = $_.FullName.Substring($bundleRoot.Length + 1).Replace('\', '/')
        file = $_
    }
})
if ($files.path -match '(?i)\.ini(\.default)?$') {
    throw 'Working INIs and external templates must not enter update archives.'
}
$manifest = [ordered]@{
    schema = 1
    bundleVersion = $Version
    category = $config.category
    loader = $config.loader
    mods = $included
    files = @($files | ForEach-Object {
        [ordered]@{
            path = $_.path
            size = $_.file.Length
            sha256 = (Get-FileHash -LiteralPath $_.file.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
        }
    })
}
$manifest | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath $manifestPath -Encoding UTF8

Add-Type -AssemblyName System.IO.Compression
function Write-ReleaseArchive([string]$Path, [object[]]$Entries) {
    $archiveStream = [IO.File]::Open($Path, [IO.FileMode]::CreateNew, [IO.FileAccess]::Write, [IO.FileShare]::None)
    try {
        $archive = [IO.Compression.ZipArchive]::new(
            $archiveStream,
            [IO.Compression.ZipArchiveMode]::Create,
            $false,
            [Text.Encoding]::UTF8)
        try {
            # Keep archives reproducible while avoiding the DOS/ZIP epoch that
            # some extractors display as 1899 or 1980.
            $fixedTimestamp = [DateTimeOffset]::new(2026, 9, 23, 0, 0, 0, [TimeSpan]::Zero)
            foreach ($item in $Entries) {
                $entry = $archive.CreateEntry($item.path, [IO.Compression.CompressionLevel]::Optimal)
                $entry.LastWriteTime = $fixedTimestamp
                $inputStream = $item.file.OpenRead()
                try {
                    $outputStream = $entry.Open()
                    try {
                        $inputStream.CopyTo($outputStream)
                    }
                    finally {
                        $outputStream.Dispose()
                    }
                }
                finally {
                    $inputStream.Dispose()
                }
            }
        }
        finally {
            $archive.Dispose()
        }
    }
    finally {
        $archiveStream.Dispose()
    }
}

$archivePaths = @($archivePath)
if ($Split) {
    $backgroundPattern = '^Mods/' + [regex]::Escape($config.category) + '/(XenoBG|XenoCoalitionBG|XenoStationsBG)/'
    $backgroundFiles = @($files | Where-Object path -Match $backgroundPattern)
    $mainFiles = @($files | Where-Object path -NotMatch $backgroundPattern)
    $loaderFiles = @($files | Where-Object { $_.path -notlike 'Mods/*' -and $_.path -notin @('README.md', 'LICENSE') })
    if (-not $backgroundFiles -or -not $mainFiles -or -not $loaderFiles) {
        throw 'Expected files for the main, backgrounds, and native loader archives'
    }
    Write-ReleaseArchive $archivePath $mainFiles
    Write-ReleaseArchive $backgroundArchivePath $backgroundFiles
    Write-ReleaseArchive $loaderArchivePath $loaderFiles
    $archivePaths += @($backgroundArchivePath, $loaderArchivePath)
}
else {
    Write-ReleaseArchive $archivePath $files
}

$checksums = @(foreach ($zip in $archivePaths) {
    $hash = (Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash.ToLowerInvariant()
    if ($zip -eq $archivePath) { $archiveHash = $hash }
    $hash + '  ' + (Split-Path -Leaf $zip)
})
[IO.File]::WriteAllLines($shaPath, $checksums, [Text.Encoding]::ASCII)

if (Test-Path -LiteralPath $workRoot) {
    Assert-WithinRepo $workRoot
    Remove-Item -LiteralPath $workRoot -Recurse -Force
}

[pscustomobject]@{
    archive = $archivePath
    archives = $archivePaths
    manifest = $manifestPath
    sha256 = $archiveHash
    mods = $included.Count
    files = $files.Count
} | ConvertTo-Json -Depth 4
