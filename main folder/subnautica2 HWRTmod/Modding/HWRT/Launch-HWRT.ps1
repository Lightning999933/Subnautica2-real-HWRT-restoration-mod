param([switch]$StartDisabled,[switch]$KeepUE4SS,[switch]$DiagnosticOffscreen,[switch]$DiagnosticWindowed,[switch]$DiagnosticTerrain,[switch]$DiagnosticCapture,[switch]$DiagnosticDebug,[switch]$DiagnosticPerformance,[switch]$DiagnosticShadowMaterials,[switch]$DiagnosticHiddenGeometry,[switch]$KeepHiddenRTGeometry,[string]$DiagnosticCommands,[Alias('DiagnosticNoSkeletal')][switch]$ExcludeSkeletal,[ValidatePattern('^savegame_[0-9]+$')][string]$DiagnosticSave,[ValidatePattern('^/Game/Maps/[A-Za-z0-9_/]+$')][string]$DiagnosticMap,[switch]$NRDReflections=$true,[switch]$NoNRD)
$ErrorActionPreference='Stop'
$useNrdReflections=$NRDReflections -and !$NoNRD
if($DiagnosticHiddenGeometry -and (!$DiagnosticMap -or !$DiagnosticSave -or $KeepHiddenRTGeometry)){throw 'The hidden-geometry probe requires an isolated diagnostic map/save and the filter enabled.'}
function Get-SHA256([string]$Path){
    $stream=[IO.File]::OpenRead($Path)
    $sha=[Security.Cryptography.SHA256]::Create()
    try{return [BitConverter]::ToString($sha.ComputeHash($stream)).Replace('-','')}
    finally{$sha.Dispose();$stream.Dispose()}
}
$root=$PSScriptRoot
$gameRoot=[IO.Path]::GetFullPath((Join-Path $root '..\..'))
$exe=Join-Path $gameRoot 'Subnautica2\Binaries\Win64\Subnautica2-Win64-Test.exe'
if(Get-Process 'Subnautica2-Win64-Test' -ErrorAction SilentlyContinue){throw 'Close Subnautica 2 before using the HWRT launcher.'}
$manifest=Get-Content (Join-Path $root 'build-manifest.json') -Raw | ConvertFrom-Json
if((Get-SHA256 $exe) -ne $manifest.executable_sha256){throw 'This game build is unsupported. Rebuild the HWRT mod for the new executable.'}
$payload=Join-Path $root 'Patch\Engine\GlobalShaderCache-PCD3D_SM6.bin'
if((Get-SHA256 $payload) -ne $manifest.shader_override_sha256){throw 'Shader override checksum mismatch.'}
if((Get-SHA256 (Join-Path $root 'Tools\HWRTLauncher.exe')) -ne $manifest.launcher_sha256){throw 'Native launcher checksum mismatch.'}
$nrdLoader=Join-Path $gameRoot 'Modding\NRD\Build\LoadReflections.exe'
if($useNrdReflections -and !(Test-Path -LiteralPath $nrdLoader -PathType Leaf)){throw 'The reflection bridge is missing. Run Modding\NRD\Build.cmd or launch with -NoNRD.'}
$lock=[IO.File]::Open((Join-Path $root 'session.lock'),[IO.FileMode]::OpenOrCreate,[IO.FileAccess]::ReadWrite,[IO.FileShare]::None)
$ini=Join-Path $gameRoot 'Engine\Config\ConsoleVariables.ini'
$override=Join-Path $gameRoot 'Engine\OverrideGlobalShaderCache-PCD3D_SM6.bin'
try{
    & (Join-Path $root 'Restore-Session.ps1')
    $backup=Join-Path $root 'RunBackup'
    New-Item -ItemType Directory -Force -Path $backup | Out-Null
    $proxy=Join-Path $gameRoot 'Subnautica2\Binaries\Win64\dwmapi.dll'
    $state=@{had_ini=(Test-Path -LiteralPath $ini);had_cache=(Test-Path -LiteralPath $override);disabled_proxy=((!$KeepUE4SS) -and (Test-Path -LiteralPath $proxy))}
    if($state.had_ini){Copy-Item -LiteralPath $ini -Destination (Join-Path $backup 'ConsoleVariables.bin') -Force}
    if($state.had_cache){Copy-Item -LiteralPath $override -Destination (Join-Path $backup 'shader-cache.bin') -Force}
    if($state.disabled_proxy -and (Test-Path -LiteralPath ($proxy+'.hwrt-session-disabled'))){throw 'A previous proxy backup already exists.'}
    $state | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $backup 'session-state.json')
    $enabled=if($StartDisabled){0}else{1}
    $settings=@"

[Startup]
r.RayTracing=1
r.RayTracing.EnableOnDemand=1
r.RayTracing.Enable=$enabled
r.SkinCache.CompileShaders=1
r.Lumen.HardwareRayTracing=1
r.PathTracing=0
NNEDenoiser=0
r.VolumetricFog.InjectRaytracedLights=0
r.RayTracing.AllowPipeline=0
r.RayTracing.AllowInline=1
r.Lumen.HardwareRayTracing.Inline=1
r.Lumen.HardwareRayTracing.LightingMode=0
rhi.Bindless=RayTracing
r.RayTracing.EnableMaterials=0
r.GTSyncType=1
r.OneFrameThreadLag=0
r.RayTracing.Geometry.Landscape.LODsUpdateEveryFrame=-1
"@
    if($ExcludeSkeletal){$settings+="`r`nr.RayTracing.Geometry.SkeletalMeshes=0`r`n"}
    if($useNrdReflections){$settings+="`r`nr.Lumen.Reflections.AsyncCompute=0`r`n"}
    $originalText=if($state.had_ini){[IO.File]::ReadAllText($ini)}else{''}
    [IO.File]::WriteAllText($ini,$originalText+$settings,[Text.UTF8Encoding]::new($false))
    Copy-Item -LiteralPath $payload -Destination $override
    if($state.disabled_proxy){Move-Item -LiteralPath $proxy -Destination ($proxy+'.hwrt-session-disabled')}
    $log=Join-Path $root 'HWRT-session.log'
    $launcherLog=Join-Path $root 'launcher-session.log'
    $launchArgs=@(('"'+$exe+'"'),('-abslog="'+$log+'"'))
    if($DiagnosticOffscreen){$launchArgs+=@('-unattended','-nosound','-RenderOffscreen','-HWRTAutoToggle')}
    if($DiagnosticWindowed){$launchArgs+=@('-unattended','-nosound','-windowed')}
    if($DiagnosticMap){
        $mapURL=$DiagnosticMap
        if($DiagnosticSave){$mapURL+='?SaveSlotName='+$DiagnosticSave+'?SaveCheckPoint=DefaultSaveGame?game=Creative'}
        $launchArgs+=@($mapURL,'-SaveToUserDir',('-UserDir="'+(Join-Path $root 'ProbeProfile')+'"'))
    }
    if($DiagnosticTerrain){$launchArgs+='-HWRTTerrainProbe'}
    if($DiagnosticHiddenGeometry){$launchArgs+='-HWRTHiddenGeometryProbe'}
    if($KeepHiddenRTGeometry){$launchArgs+='-HWRTKeepHiddenGeometry'}
    if($DiagnosticShadowMaterials){$launchArgs+='-HWRTShadowMaterialProbe'}
    if($DiagnosticCapture){$launchArgs+=@('-HWRTCapture','-ExecCmds="r.Lumen.Visualize 1"')}
    if($DiagnosticDebug){$launchArgs+='-d3ddebug'}
    if($DiagnosticCommands){$launchArgs+=('-HWRTCommandFile="'+[IO.Path]::GetFullPath($DiagnosticCommands)+'"')}
    if($DiagnosticPerformance){$launchArgs+=@('-HWRTObservePerformance','-csvGpuStats','-csvStatCounts','-csvCompression=0','-ExecCmds="stat unit"','-ResX=1920','-ResY=1080','-ForceRes')}
    $helper=Start-Process (Join-Path $root 'Tools\HWRTLauncher.exe') -ArgumentList $launchArgs -WorkingDirectory $gameRoot -WindowStyle Hidden -PassThru -RedirectStandardOutput $launcherLog -RedirectStandardError (Join-Path $root 'launcher-session-error.log')
    $helper.WaitForExit()
    if($helper.ExitCode){throw "HWRT startup gate failed. See $root\launcher-session-error.log"}
    $match=[regex]::Match((Get-Content $launcherLog -Raw),'Game PID=([0-9]+)')
    if(!$match.Success){throw 'Launcher did not report its game process.'}
    $game=Get-Process -Id ([int]$match.Groups[1].Value) -ErrorAction SilentlyContinue
    if($game){
        try{
            if($useNrdReflections){
                & $nrdLoader $game.Id
                if($LASTEXITCODE){Write-Warning 'NRD could not load. This session is using the native reflection denoiser.'}
            }
            Write-Output 'HWRT game is running. Keep this launcher open until the game exits.'
        }finally{$game.WaitForExit()}
    }
    if((Test-Path $log) -and (Select-String -LiteralPath $log -Pattern 'Fatal error|Unhandled Exception' -Quiet)){throw "The game reported a rendering error. See $log"}
}finally{
    try{& (Join-Path $root 'Restore-Session.ps1')}finally{$lock.Dispose()}
}
