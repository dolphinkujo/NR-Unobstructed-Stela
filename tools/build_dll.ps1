param(
    [string]$ZigExe = "",
    [string]$MinHookDir = ""
)

$ErrorActionPreference = "Stop"
$Root = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$ParentDir = Split-Path -Parent $Root

# Locate zig.exe: param -> env -> local toolchain -> sibling toolchain -> PATH
if (-not $ZigExe -and $env:ZIG_EXE) { $ZigExe = $env:ZIG_EXE }
if (-not $ZigExe) {
    $candidates = @(
        (Join-Path $Root "toolchain"),
        (Join-Path $ParentDir "Nightreign\toolchain")
    )
    foreach ($dir in $candidates) {
        if (Test-Path $dir) {
            $hit = Get-ChildItem $dir -Recurse -Filter "zig.exe" -ErrorAction SilentlyContinue | Select-Object -First 1
            if ($hit) { $ZigExe = $hit.FullName; break }
        }
    }
}
if (-not $ZigExe) {
    $cmd = Get-Command zig -ErrorAction SilentlyContinue
    if ($cmd) { $ZigExe = $cmd.Source }
}
if (-not $ZigExe -or -not (Test-Path $ZigExe)) {
    throw "zig.exe not found. Pass -ZigExe, set ZIG_EXE, place Zig under .\toolchain\, or add zig to PATH."
}
Write-Host "Using Zig: $ZigExe"

# Locate MinHook: param -> env -> local refs\minhook -> sibling refs\minhook
if (-not $MinHookDir -and $env:MINHOOK_DIR) { $MinHookDir = $env:MINHOOK_DIR }
if (-not $MinHookDir) {
    $mhCandidates = @(
        (Join-Path $Root "refs\minhook"),
        (Join-Path $ParentDir "Nightreign\refs\minhook")
    )
    foreach ($dir in $mhCandidates) {
        if (Test-Path (Join-Path $dir "src\hook.c")) {
            $MinHookDir = $dir
            break
        }
    }
}
$MhSrc = Join-Path $MinHookDir "src"
$MhInc = Join-Path $MinHookDir "include"
if (-not $MinHookDir -or -not (Test-Path (Join-Path $MhSrc "hook.c"))) {
    throw "MinHook sources not found. Pass -MinHookDir, set MINHOOK_DIR, or clone MinHook into .\refs\minhook\."
}
Write-Host "Using MinHook: $MinHookDir"

$ObjDir = Join-Path $Root "build"
$DistDir = Join-Path $Root "dist"
New-Item -ItemType Directory -Force $ObjDir | Out-Null
New-Item -ItemType Directory -Force $DistDir | Out-Null

$PrefixMapRoot = "-ffile-prefix-map=$Root=."
$PrefixMapMh   = "-ffile-prefix-map=$MinHookDir=minhook"

$CFiles = @(
    "$MhSrc\buffer.c",
    "$MhSrc\hook.c",
    "$MhSrc\trampoline.c",
    "$MhSrc\hde\hde64.c"
)

$Objs = @()
foreach ($cf in $CFiles) {
    $name = [System.IO.Path]::GetFileNameWithoutExtension($cf)
    $obj = "$ObjDir\$name.o"
    & $ZigExe cc -target x86_64-windows-gnu -O2 -DNDEBUG "$PrefixMapRoot" "$PrefixMapMh" -I"$MhInc" -c "$cf" -o "$obj"
    if ($LASTEXITCODE -ne 0) { throw "Failed compiling $cf" }
    $Objs += $obj
}

$DllObj = "$ObjDir\dllmain.o"
& $ZigExe c++ -target x86_64-windows-gnu -std=c++20 -O2 -DNDEBUG "$PrefixMapRoot" "$PrefixMapMh" -Wall -Wextra -Wno-unused-parameter -I"$MhInc" -I"$Root\src" -c "$Root\src\dllmain.cpp" -o "$DllObj"
if ($LASTEXITCODE -ne 0) { throw "Failed compiling dllmain.cpp" }
$Objs += $DllObj

$OutDll = Join-Path $DistDir "nr_unobstructed_stela.dll"
& $ZigExe c++ -target x86_64-windows-gnu -shared -static -O2 -s -o "$OutDll" @Objs -lkernel32 -luser32 "-Wl,--gc-sections" "-Wl,--strip-all"
if ($LASTEXITCODE -ne 0) { throw "Failed linking $OutDll" }

# Clean up any stray linker sidecars (.pdb / .lib)
Get-ChildItem $DistDir -Include "*.pdb", "*.lib" -File -ErrorAction SilentlyContinue | Remove-Item -Force -ErrorAction SilentlyContinue

# Sync ME3 profile and launcher templates into dist/
$ProfileDir = Join-Path $Root "profile"
if (Test-Path $ProfileDir) {
    Copy-Item (Join-Path $ProfileDir "nr_unobstructed_stela.me3") $DistDir -Force
    Copy-Item (Join-Path $ProfileDir "launch_unobstructed_stela.bat") $DistDir -Force
}

Write-Host "Built successfully: $OutDll"
Get-Item $OutDll | Select-Object Name, Length, LastWriteTime
