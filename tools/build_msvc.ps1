param(
    [string]$MinHookDir = ""
)

$ErrorActionPreference = "Stop"
$Root = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$ParentDir = Split-Path -Parent $Root

if (-not (Get-Command cl.exe -ErrorAction SilentlyContinue)) {
    throw "cl.exe not found on PATH. Run from a Visual Studio x64 Native Tools Command Prompt (or ilammy/msvc-dev-cmd in CI)."
}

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

$PdbPath = Join-Path $ObjDir "nr_unobstructed_stela.pdb"

$CFiles = @(
    "$MhSrc\buffer.c",
    "$MhSrc\hook.c",
    "$MhSrc\trampoline.c",
    "$MhSrc\hde\hde64.c"
)

$Objs = @()
foreach ($cf in $CFiles) {
    $name = [System.IO.Path]::GetFileNameWithoutExtension($cf)
    $obj = Join-Path $ObjDir "$name.obj"
    & cl.exe /nologo /O2 /MT /W3 /DNDEBUG /DWIN32_LEAN_AND_MEAN /Zi "/Fd$PdbPath" "/I$MhInc" /c "$cf" "/Fo$obj"
    if ($LASTEXITCODE -ne 0) { throw "Failed compiling $cf" }
    $Objs += $obj
}

$DllObj = Join-Path $ObjDir "dllmain.obj"
& cl.exe /nologo /std:c++20 /O2 /MT /EHsc /W3 /DNDEBUG /DNOMINMAX /DWIN32_LEAN_AND_MEAN /D_CRT_SECURE_NO_WARNINGS /Zi "/Fd$PdbPath" "/I$MhInc" "/I$Root\src" /c "$Root\src\dllmain.cpp" "/Fo$DllObj"
if ($LASTEXITCODE -ne 0) { throw "Failed compiling dllmain.cpp" }
$Objs += $DllObj

$OutDll = Join-Path $DistDir "nr_unobstructed_stela.dll"
& link.exe /nologo /DLL "/OUT:$OutDll" /OPT:REF /OPT:ICF /DEBUG "/PDB:$PdbPath" "/PDBALTPATH:nr_unobstructed_stela.pdb" @Objs kernel32.lib
if ($LASTEXITCODE -ne 0) { throw "Failed linking $OutDll" }

# Keep dist/ clean of linker sidecars (.lib / .exp / .pdb)
Get-ChildItem $DistDir -Include "*.pdb", "*.lib", "*.exp" -File -ErrorAction SilentlyContinue | Remove-Item -Force -ErrorAction SilentlyContinue

# Sync ME3 profile and launcher templates into dist/
$ProfileDir = Join-Path $Root "profile"
if (Test-Path $ProfileDir) {
    Copy-Item (Join-Path $ProfileDir "nr_unobstructed_stela.me3") $DistDir -Force
    Copy-Item (Join-Path $ProfileDir "launch_unobstructed_stela.bat") $DistDir -Force
}

Write-Host "Built successfully (MSVC x64): $OutDll"
Get-Item $OutDll | Select-Object Name, Length, LastWriteTime
