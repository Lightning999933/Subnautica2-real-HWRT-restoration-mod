param([string]$EditorRoot='E:\UE_5.7')
$ErrorActionPreference='Stop'
$root=$PSScriptRoot
$project=Join-Path $root 'ShaderCook\HWRTShaderCook.uproject'
$snapshot=Join-Path $root 'game-uniform-metadata.json'
if(!(Test-Path -LiteralPath $snapshot)){throw 'Capture game-uniform-metadata.json with the supported game build first.'}
& (Join-Path $EditorRoot 'Engine\Build\BatchFiles\Build.bat') HWRTShaderCookEditor Win64 Development ('-Project='+$project) -NoEngineChanges -NoHotReloadFromIDE
if($LASTEXITCODE){throw 'Metadata adapter build failed'}
& (Join-Path $EditorRoot 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe') $project -run=CookGlobalShaders -platform=Windows -nullrhi -unattended -nop4 -nosplash -nosound ('-GameUniformLayouts='+$snapshot) ('-ShaderMetadataOutput='+(Join-Path $root 'adapted-metadata.json')) ('-TerrainConverterOutput='+(Join-Path $root 'terrain-converter.bin')) ('-abslog='+(Join-Path $root 'adapted-cook.log'))
if($LASTEXITCODE){throw 'Game-layout shader cook failed; inspect adapted-cook.log'}
Write-Output 'Game-layout donor shader cook completed.'
