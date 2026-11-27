$ErrorActionPreference='Stop'
$root=$PSScriptRoot
$statePath=Join-Path $root 'RunBackup\session-state.json'
if(!(Test-Path -LiteralPath $statePath)){return}
# A terminated process can remain enumerable while another process still owns
# its handle. Only a live game prevents restoration.
if(Get-Process 'Subnautica2-Win64-Test' -ErrorAction SilentlyContinue | Where-Object {!$_.HasExited}){throw 'Close the HWRT game before restoring its startup files.'}
$gameRoot=[IO.Path]::GetFullPath((Join-Path $root '..\..'))
$state=Get-Content -LiteralPath $statePath -Raw | ConvertFrom-Json
$ini=Join-Path $gameRoot 'Engine\Config\ConsoleVariables.ini'
$cache=Join-Path $gameRoot 'Engine\OverrideGlobalShaderCache-PCD3D_SM6.bin'
if($state.had_ini){Copy-Item -LiteralPath (Join-Path $root 'RunBackup\ConsoleVariables.bin') -Destination $ini -Force}
elseif(Test-Path -LiteralPath $ini){Remove-Item -LiteralPath $ini}
if($state.had_cache){Copy-Item -LiteralPath (Join-Path $root 'RunBackup\shader-cache.bin') -Destination $cache -Force}
elseif(Test-Path -LiteralPath $cache){Remove-Item -LiteralPath $cache}
if($state.disabled_proxy){
 $proxy=Join-Path $gameRoot 'Subnautica2\Binaries\Win64\dwmapi.dll'
 $disabled=$proxy+'.hwrt-session-disabled'
 if(Test-Path -LiteralPath $disabled){
  if(Test-Path -LiteralPath $proxy){throw 'Both proxy files exist; preserving both for manual review.'}
  Move-Item -LiteralPath $disabled -Destination $proxy
 }
}
Remove-Item -LiteralPath $statePath
Write-Output 'Restored normal startup files.'
