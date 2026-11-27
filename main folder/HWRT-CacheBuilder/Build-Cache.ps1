param([Parameter(Mandatory)][string]$Game, [Parameter(Mandatory)][string]$Editor, [switch]$PrepareOnly)
$ErrorActionPreference = 'Stop'
$game = (Resolve-Path -LiteralPath $Game).Path
$editor = (Resolve-Path -LiteralPath $Editor).Path
$mod = Join-Path $game 'Modding\HWRT'
$manifestPath = Join-Path $mod 'build-manifest.json'
$m = Get-Content -LiteralPath $manifestPath -Raw | ConvertFrom-Json
$exe = Join-Path $game 'Subnautica2\Binaries\Win64\Subnautica2-Win64-Test.exe'
if ((Get-FileHash -LiteralPath $exe).Hash -ne $m.executable_sha256) { throw 'This game build is incompatible with the installed HWRT mod.' }
if ($m.executable_sha256 -ne '5D2E35B4FCFC6049436ECDC1FDC03A30A3C2E147FC793ED220739D9284FFAC14') { throw 'This builder has shader layouts for a different game build.' }
$v = Get-Content -LiteralPath (Join-Path $editor 'Engine\Build\Build.version') -Raw | ConvertFrom-Json
if ("$($v.MajorVersion).$($v.MinorVersion).$($v.PatchVersion)" -ne '5.7.4') { throw 'Select Unreal Engine 5.7.4.' }
function Invoke-Step($program, [string[]]$arguments) {
    & $program @arguments
    if ($LASTEXITCODE -ne 0) { throw "$(Split-Path $program -Leaf) failed with exit code $LASTEXITCODE." }
}
$stage = Join-Path $env:LOCALAPPDATA ('HWRTCacheBuilder\' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $stage -Force | Out-Null
Write-Host "Build workspace: $stage"
Copy-Item -Path (Join-Path $PSScriptRoot 'BuildFiles\*') -Destination $stage -Recurse
$original = Join-Path $stage 'Original'
New-Item -ItemType Directory -Path $original | Out-Null
$env:HWRT_GAME_ROOT = $game
$env:HWRT_EDITOR_ROOT = $editor
$python = Join-Path $editor 'Engine\Binaries\ThirdParty\Python3\Win64\python.exe'
$pak = Join-Path $game 'Subnautica2\Content\Paks\Subnautica2-Windows.pak'
Write-Host 'Reading the original shaders from your installation...'
Invoke-Step (Join-Path $editor 'Engine\Binaries\Win64\UnrealPak.exe') @($pak,'-Extract',$original,'-Filter=*GlobalShaderCache-PCD3D_SM6.bin')
$cache = 'GlobalShaderCache-PCD3D_SM6.bin'
if (!(Test-Path -LiteralPath (Join-Path $original "Engine\$cache"))) { throw 'The original cache was not found in the game archive.' }
Invoke-Step $python @((Join-Path $stage 'iostore_read.py'))
if (!(Test-Path -LiteralPath (Join-Path $original 'global-library-header.bin'))) { throw 'The matching game shader library was not found.' }
if ($PrepareOnly) { Write-Host 'Local inputs verified.'; return }
Write-Host 'Cooking shaders. Unreal may take several minutes...'
& (Join-Path $stage 'Cook-GameShaders.ps1') -EditorRoot $editor
if (!(Test-Path -LiteralPath (Join-Path $stage 'terrain-converter.bin'))) { throw 'The shader cook did not produce the terrain converter.' }
Write-Host 'Merging shader caches...'
$types = @(Get-Content (Join-Path $stage 'requested-types.json') -Raw | ConvertFrom-Json)
Invoke-Step $python (@((Join-Path $stage 'merge_shaders.py')) + $types)
$built = Join-Path $stage "Patch\Engine\$cache"
$hash = (Get-FileHash -LiteralPath $built).Hash
if (Get-Process Subnautica2-Win64-Test -ErrorAction SilentlyContinue) { throw "Close the game before installing. The generated cache is at $built." }
$lock = [IO.File]::Open((Join-Path $mod 'session.lock'), 'OpenOrCreate', 'ReadWrite', 'None')
try {
    if (Test-Path -LiteralPath (Join-Path $mod 'RunBackup\session-state.json')) { throw 'Run the mod session recovery before installing.' }
    $dest = Join-Path $mod 'Patch\Engine'
    New-Item -ItemType Directory -Path $dest -Force | Out-Null
    $target = Join-Path $dest $cache
    $previous = Join-Path $stage 'previous-cache.bin'
    $hadCache = Test-Path -LiteralPath $target
    if ($hadCache) { Copy-Item -LiteralPath $target -Destination $previous }
    $manifestBefore = [IO.File]::ReadAllBytes($manifestPath)
    try {
        Copy-Item -LiteralPath $built -Destination $target -Force
        if ((Get-FileHash -LiteralPath $target).Hash -ne $hash) { throw 'Installed cache checksum mismatch.' }
        $m.shader_override_sha256 = $hash
        $m | ConvertTo-Json | Set-Content -LiteralPath $manifestPath
    } catch {
        [IO.File]::WriteAllBytes($manifestPath, $manifestBefore)
        if ($hadCache) { Copy-Item -LiteralPath $previous -Destination $target -Force }
        elseif (Test-Path -LiteralPath $target) { Remove-Item -LiteralPath $target }
        throw
    }
} finally { $lock.Dispose() }
Write-Host 'Installed. You can now run Launch-HWRT.cmd.'
