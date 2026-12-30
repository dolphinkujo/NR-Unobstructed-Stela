param(
    [string]$Version = "0.0.1",
    [switch]$SkipBuild
)

$ErrorActionPreference = "Stop"
$Root = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path

if (-not $SkipBuild) {
    & (Join-Path $PSScriptRoot "build_dll.ps1")
    if ($LASTEXITCODE -ne 0) { throw "DLL build failed." }
}

$DistDir = Join-Path $Root "dist"
$ReleaseDir = Join-Path $Root "release"
$StageDir = Join-Path $ReleaseDir "NR-Unobstructed-Stela-v$Version"
$ZipPath = Join-Path $ReleaseDir "NR-Unobstructed-Stela-v$Version.zip"

$DllPath = Join-Path $DistDir "nr_unobstructed_stela.dll"
if (-not (Test-Path $DllPath)) {
    throw "Built DLL not found at $DllPath"
}

if (Test-Path $StageDir) { Remove-Item $StageDir -Recurse -Force }
if (Test-Path $ZipPath) { Remove-Item $ZipPath -Force }
New-Item -ItemType Directory -Force $StageDir | Out-Null

Copy-Item $DllPath $StageDir -Force
Copy-Item (Join-Path $Root "profile\nr_unobstructed_stela.me3") $StageDir -Force
Copy-Item (Join-Path $Root "profile\launch_unobstructed_stela.bat") $StageDir -Force
Copy-Item (Join-Path $Root "README.md") $StageDir -Force
Copy-Item (Join-Path $Root "LICENSE") $StageDir -Force

# Write clean default release config (verbose_log = false)
$DefaultIni = @"
# ============================================================
# NR Unobstructed Stela Configuration (v$Version)
# Hot-reloads automatically (~1s) when auto_reload = true
# ============================================================

[general]
enabled = true
auto_reload = true

[physics]
# Allow friendly players/allies to walk & roll through sides of friendly Raider stelas
side_pass_through = true
# Keep side collision while airborne outside the stela so wall-jumping to the top still works
airborne_outside_wall_jump = true
# Keep top slab 2-way solid (stand on top cleanly; jumping inside bumps underside)
top_two_way_solid = true
# |normal.y| threshold separating top/bottom faces from side faces (0.50 - 0.90)
top_normal_threshold = 0.70
# Minimum height (meters) above stela base for a contact to count as the top slab
top_min_height = 2.20
# Tolerance (meters) for judging whether an airborne player is outside a side wall plane
outside_plane_margin = 0.15
# Minimum airborne time (seconds) before outer side wall turns solid for wall-jumping
wall_jump_min_air_time = 0.02

[combat]
# Friendly spells, incantations, AoW projectiles, bows, and thrown items pass through stela
friendly_bullet_pass_through = true
# Friendly melee swings do not bounce off friendly stelas
friendly_melee_no_backlash = true
# Friendly melee attacks can hit enemies through friendly stelas (bypass isDamageCover)
friendly_melee_ignore_cover = true

[camera]
# Camera glides through friendly stelas without snapping inward
ignore_camera_collision = true
# Lock-on line of sight ignores friendly stelas
ignore_lock_on_los = true

[visual]
# Render friendly Raider stelas semi-transparent at runtime (no asset file edits)
semi_transparent = true
# Default opacity (0.05 - 1.00)
normal_alpha = 0.40
# Extra-faded opacity when local player is inside the stela (0.05 - 1.00)
inside_alpha = 0.16
# Horizontal radius (meters) from stela center to trigger inside_alpha
inside_radius = 2.35
# Vertical height (meters) from stela base to trigger inside_alpha (keep below top deck ~5.0m)
inside_height = 2.40

[debug]
log_enabled = true
verbose_log = false
"@
Set-Content -Path (Join-Path $StageDir "nr_unobstructed_stela.ini") -Value $DefaultIni -Encoding UTF8

Compress-Archive -Path (Join-Path $StageDir "*") -DestinationPath $ZipPath -CompressionLevel Optimal
Remove-Item $StageDir -Recurse -Force

Write-Host "Packaged release archive: $ZipPath"
Get-Item $ZipPath | Select-Object Name, Length, LastWriteTime
