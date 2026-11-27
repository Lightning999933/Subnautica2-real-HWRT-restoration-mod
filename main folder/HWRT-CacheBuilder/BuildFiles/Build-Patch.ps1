param([string[]]$ShaderTypes = @(),[switch]$PackagePak)
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
if(!$ShaderTypes.Count){$ShaderTypes=@(Get-Content (Join-Path $root 'requested-types.json') -Raw | ConvertFrom-Json)}
$python = 'E:\UE_5.7\Engine\Binaries\ThirdParty\Python3\Win64\python.exe'
& $python (Join-Path $root 'merge_shaders.py') @ShaderTypes
if ($LASTEXITCODE) { throw 'Shader section merge failed' }
$cache = Join-Path $root 'Patch\Engine\GlobalShaderCache-PCD3D_SM6.bin'
Write-Output "Built loose shader payload: $cache"
if(!$PackagePak){return}
$response = Join-Path $root 'pak-files.txt'
('"' + $cache + '" "../../../Engine/GlobalShaderCache-PCD3D_SM6.bin"') | Set-Content -LiteralPath $response
$pak = Join-Path $root 'SubnauticaHWRT_P.pak'
& 'E:\UE_5.7\Engine\Binaries\Win64\UnrealPak.exe' $pak ('-Create=' + $response)
if ($LASTEXITCODE) { throw 'Shader patch packaging failed' }
Write-Output "Built $pak"
