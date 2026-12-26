# Boots the AUTOTEST EBOOT in a throwaway PPSSPP (own memstick), waits for parity_dump.txt (the RNG
# primitives computed on the emulated PSP CPU) and diffs it against the host dump of the same function,
# which tests/parity/prims.c proves equal to the real LuaJIT (tests/parity/ref.txt).
# Usage: powershell -File scripts/check_psp_parity.ps1 [-NoBuild]   exit 0 = identical
param(
    [switch]$NoBuild,
    [int]$TimeoutSec = 180,
    [string]$Assets = "S:\D-drive-backup\Self-Study\DSA-Programming\psp-balatro\PSPalatro\assets",
    [string]$BalatroExe = "S:\D-drive-backup\Self-Study\DSA-Programming\psp-balatro\Balatro.exe"
)
$ErrorActionPreference = "Stop"
. (Join-Path $PSScriptRoot "ppsspp_common.ps1")
$repo = Split-Path -Parent $PSScriptRoot
$eboot = Join-Path $repo "out\EBOOT_autotest.PBP"
if (-not $NoBuild) {
    & "C:\Program Files\Git\usr\bin\sh.exe" (Join-Path $PSScriptRoot "build_autotest.sh") $repo
    if ($LASTEXITCODE -ne 0) { Write-Host "BUILD FAILED"; exit 1 }
}
$work = Join-Path $env:TEMP "pspalatro_parity"
$run = Join-Path $work "run"
$pp = Join-Path $work "pp"
if (Test-Path $pp) { Remove-Item $pp -Recurse -Force }
New-Item -ItemType Directory -Force -Path $work | Out-Null
Copy-Item "C:\Program Files\PPSSPP" $pp -Recurse -Force
Remove-Item (Join-Path $pp "installed.txt") -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force -Path (Join-Path $pp "memstick") | Out-Null
New-RunFolder $run $eboot $Assets $BalatroExe @{ selftest_shard = 0; selftest_shards = 1; speed = 5 }

$host_dump = Join-Path $work "host.txt"
$gcc = "gcc"
& $gcc -std=gnu99 -O2 -msse2 -mfpmath=sse -ffp-contract=off -I"$repo\src\core" "$repo\tests\parity\prims.c" "$repo\src\core\parity_dump.c" "$repo\src\core\ljrng.c" -lm -o (Join-Path $work "prims.exe")
if ($LASTEXITCODE -ne 0) { throw "host prims build failed" }
(& (Join-Path $work "prims.exe")) -replace "`r", "" | Set-Content $host_dump -Encoding ascii

$proc = Start-Process (Join-Path $pp "PPSSPPWindows64.exe") -ArgumentList "`"$run\EBOOT.PBP`" --windowed" -PassThru
$out = Join-Path $run "parity_dump.txt"
$deadline = (Get-Date).AddSeconds($TimeoutSec)
while ((Get-Date) -lt $deadline -and -not $proc.HasExited) {
    if ((Test-Path $out) -and (Get-Item $out).Length -gt 0) { Start-Sleep -Seconds 3; break }   # file is closed right after writing
    Start-Sleep -Seconds 2
}
if (-not $proc.HasExited) { Stop-Process -Id $proc.Id -Force }
if (-not (Test-Path $out)) { Write-Host "NO parity_dump.txt (emulator exited or timed out)"; exit 2 }
$a = (Get-Content $host_dump) ; $b = (Get-Content $out) | ForEach-Object { $_ -replace "`r", "" }
$diff = Compare-Object $a $b
Write-Host ("host lines {0}, psp lines {1}, differing {2}" -f $a.Count, $b.Count, @($diff).Count)
if (@($diff).Count -ne 0) { $diff | Select-Object -First 10 | Out-String | Write-Host; exit 1 }
Write-Host "PSP == HOST"
