# Run from an x86 Visual Studio Developer PowerShell.
param([string]$Compiler='cl.exe')
$ErrorActionPreference='Stop'
$work=Join-Path ([IO.Path]::GetTempPath()) ('xr-'+[guid]::NewGuid().ToString())
New-Item -ItemType Directory -Path $work|Out-Null
Push-Location $work
try {
    & $Compiler /nologo /LD /MT /O2 /EHsc /utf-8 /W4 /WX /std:c++17 "/I$PSScriptRoot\include" "$PSScriptRoot\src\rangers.cpp" /Fe:XenoRangers.XenoPlugin.dll /link /MACHINE:X86 /Brepro "/DEF:$PSScriptRoot\src\rangers.def"
    if ($LASTEXITCODE) { throw 'XenoRangers build failed' }
    Copy-Item -LiteralPath .\XenoRangers.XenoPlugin.dll -Destination "$PSScriptRoot\..\Native\XenoRangers.XenoPlugin.dll" -Force
} finally { Pop-Location }