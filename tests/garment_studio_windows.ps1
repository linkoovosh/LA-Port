# Garment Studio: the release-built converter on Windows, in a new disposable folder. No game, no installation.
# Usage: powershell -NoProfile -ExecutionPolicy Bypass -File tests\garment_studio_windows.ps1 <modmee_garment.exe> <fixtures from garment_studio.py --export> <new scratch folder>
param([string]$Exe, [string]$Fixtures, [string]$Scratch)
$ErrorActionPreference = 'Stop'
if (Test-Path $Scratch) { throw 'choose a new scratch folder' }
$null = New-Item -ItemType Directory -Path $Scratch
$plugins = Join-Path $Scratch 'plugins'
$null = New-Item -ItemType Directory -Path $plugins
$before = Get-ChildItem -Recurse -File $Fixtures | ForEach-Object { (Get-FileHash $_.FullName).Hash }
function Run([string[]]$a, [int]$expect = 0) {
    $out = & $Exe @a 2>&1 | Out-String
    if ($LASTEXITCODE -ne $expect) { throw "modmee_garment $($a[0]) exited $LASTEXITCODE`n$out" }
    return $out
}
function Job([string]$name, [string]$source) {
    $j = Join-Path $Scratch $name
    $null = New-Item -ItemType Directory -Path $j
    [IO.File]::WriteAllText((Join-Path $j 'source.txt'), $source + "`n", (New-Object Text.UTF8Encoding $false))
    return $j
}
$v = Run @('--version')
if ($v -notmatch 'Modmee Garment Studio') { throw 'version' }
$shirt = Join-Path $Fixtures 'shirt-rigged.glb'
$j = Job 'shirt' $shirt
$null = Run @('inspect', '--job', $j)
$ins = Get-Content (Join-Path $j 'inspect.txt') -Raw
$sha = (Get-FileHash $shirt).Hash.ToLower()
if ($ins -notmatch "source_sha256 $sha" -or $ins -notmatch 'kind top' -or $ins -notmatch 'posable') { throw "inspect`n$ins" }
'PASS inspect on Windows: SHA-256 equals Get-FileHash, kind and bones recognised'
$size = (Get-Item $shirt).Length
$plan = "Modmee garment plan 1`nsource $shirt`nsource_sha256 $sha`nsource_size $size`nsex 2`nkind top`nparts 0,1,2`ncolours 8`nsize 1.0000`nwidth 1.0000`ndepth 1.0000`nlength 1.0000`noffset 0.0000 0.0000 0.0000`nturn 0.00 0.00 0.00`nlabel Windows shirt`nend`n"
[IO.File]::WriteAllText((Join-Path $j 'plan.txt'), $plan, (New-Object Text.UTF8Encoding $false))
$fit = Run @('fit', '--job', $j, '--plugins', $plugins)
if (-not (Test-Path (Join-Path $j 'fit.mgf')) -or -not (Test-Path (Join-Path $j 'preview.png'))) { throw "fit`n$fit" }
$save = Run @('save', '--job', $j, '--plugins', $plugins)
if ($save -notmatch 'OK save (\S+) nokit') { throw "save`n$save" }
$id = $Matches[1]
'PASS fit and save on a clean install: no AutoFit, no Python, saved without a kit'
$bad = Run @('reference', '--plugins', $plugins, '--from', (Join-Path $Fixtures 'synthetic-refs')) 1
if ($bad -notmatch 'found \S+\.zdd, but it is not from game 1\.0\.2\.1') { throw "pins`n$bad" }
if (Test-Path (Join-Path $plugins 'modmee_garments\reference')) { throw 'a refused reference was kept' }
'PASS a release build refuses stand-in game files by their SHA-256 pins'
foreach ($d in Get-ChildItem (Join-Path $Fixtures 'damaged')) {
    $dj = Job ('damaged-' + $d.Name) $d.FullName
    $out = & $Exe inspect --job $dj 2>&1 | Out-String
    if ($d.Name -eq 'badtexture.glb') { if ($LASTEXITCODE -ne 0) { throw "badtexture`n$out" } }
    elseif ($LASTEXITCODE -ne 1 -or $out -notmatch 'FAIL ') { throw "damaged $($d.Name)`n$out" }
}
'PASS damaged files refused with reasons on Windows'
$null = Run @('remove', '--plugins', $plugins, '--lead', 'lucia', '--id', $id)
if (Test-Path (Join-Path $plugins "modmee_garments\library\lucia\$id")) { throw 'remove' }
$r = Run @('restore', '--plugins', $plugins, '--lead', 'lucia')
if ($r -notmatch "OK restore $id") { throw "restore`n$r" }
$after = Get-ChildItem -Recurse -File $Fixtures | ForEach-Object { (Get-FileHash $_.FullName).Hash }
if (Compare-Object $before $after) { throw 'a fixture changed' }
'PASS remove and put back; every picked file unchanged'
