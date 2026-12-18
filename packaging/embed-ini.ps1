# Called only for the temporary copies produced by the package builders.
# RCDATA holds INI text, so the loader can inspect defaults without running a plugin.
param([Parameter(Mandatory)][string]$StageRoot)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path -LiteralPath $StageRoot).ProviderPath
if ((Test-Path -LiteralPath (Join-Path $root 'Rangers.exe')) -or
    -not (Test-Path -LiteralPath (Join-Path $root 'XenoCore.dll') -PathType Leaf)) {
    throw "Expected a staging folder containing XenoCore.dll"
}
if (-not ('XenoBuild.IniResources' -as [type])) {
    Add-Type -TypeDefinition @'
using System;
using System.ComponentModel;
using System.Runtime.InteropServices;

namespace XenoBuild {
    public static class IniResources {
        [DllImport("kernel32.dll", CharSet=CharSet.Unicode, SetLastError=true)]
        static extern IntPtr BeginUpdateResource(string path, bool deleteExisting);
        [DllImport("kernel32.dll", CharSet=CharSet.Unicode, SetLastError=true)]
        static extern bool UpdateResource(IntPtr handle, IntPtr type, string name, ushort language, byte[] data, uint size);
        [DllImport("kernel32.dll", CharSet=CharSet.Unicode, SetLastError=true)]
        static extern bool EndUpdateResource(IntPtr handle, bool discard);

        public static void Write(string file, string name, byte[] data) {
            if (data.Length == 0 || data.Length > 1048576) throw new ArgumentException(file);
            IntPtr update = BeginUpdateResource(file, false);
            if (update == IntPtr.Zero) throw new Win32Exception();
            bool ok = false;
            try {
                ok = UpdateResource(update, new IntPtr(10), name, 0, data, (uint)data.Length);
                if (!ok) throw new Win32Exception();
            } finally {
                if (!EndUpdateResource(update, !ok) && ok) throw new Win32Exception();
            }
        }
    }
}
'@
}

$inputs = @(Get-ChildItem -LiteralPath $root -Recurse -File -Force -Filter '*.ini' | Sort-Object FullName)
foreach ($ini in $inputs) {
    $relative = $ini.FullName.Substring($root.Length+1).Replace('\','/')
    $resource = 'XENO_DEFAULT_INI'
    switch -Regex ($relative) {
        '^XenoNative\.ini$' { $dll = 'XenoCore.dll'; break }
        '^XenoNative/Plugins/XenoStable/XenoStable\.ini$' { $dll = 'XenoStable.Runtime.dll'; break }
        '^XenoNative/Plugins/XenoStable/XenoNativePlugin\.ini$' {
            $dll = 'XenoStable.Runtime.dll'; $resource = 'XENO_MANIFEST_INI'; break
        }
        '^Mods/XenoMods/XenoHangarPaging/XenoNativePlugin\.ini$' {
            $dll = 'XenoHangarPaging.Runtime.dll'; $resource = 'XENO_MANIFEST_INI'; break
        }
        '^Mods/XenoMods/[^/]+/Native/[^/]+\.XenoPlugin\.ini$' {
            $dll = [IO.Path]::ChangeExtension($ini.Name, '.dll'); break
        }
        default { throw "No DLL configured for $relative" }
    }
    $target = Join-Path $ini.DirectoryName $dll
    if (-not (Test-Path -LiteralPath $target -PathType Leaf)) { throw "Missing $target" }
    # The loader already enables automatic plugins by default. If the mod
    # later adds real settings, they will automatically be included here.
    if ($ini.Name -like '*.XenoPlugin.ini' -and
        [IO.File]::ReadAllText($ini.FullName) -match '^\s*\[Plugin\]\s+Enabled\s*=\s*1\s*$') {
        continue
    }
    [XenoBuild.IniResources]::Write($target, $resource, [IO.File]::ReadAllBytes($ini.FullName))
}
foreach ($ini in $inputs) { Remove-Item -LiteralPath $ini.FullName }
