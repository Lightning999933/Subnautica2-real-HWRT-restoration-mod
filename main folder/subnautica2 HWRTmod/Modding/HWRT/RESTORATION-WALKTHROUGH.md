# How this HWRT restoration was built

This is the process used for the experimental Subnautica 2 restoration, with enough detail to locate the implementation and reproduce a build. It is a case study and a starting point for other games, not a universal HWRT unlocker.

The result is native **inline DXR Lumen with Surface Cache lighting**, plus reconstructed static-mesh RT representations and a geometry-only Landscape converter. Full material hit lighting, path tracing, and material-specific terrain displacement/hole expressions are not restored. MegaLights hardware shader permutations are included, but that does not establish that MegaLights is enabled or validated.

## 1. Establish what is actually missing

"Ray tracing was compiled out" can describe several different situations. Check them independently:

| Layer | What to investigate | Finding in this game |
|---|---|---|
| GPU/RHI | DX12/SM6 support, actual DXR capability, geometry/scene creation | Native hardware support remained |
| Renderer code | Real Lumen HWRT function bodies and dispatch paths | Useful native paths remained |
| Shader registration | Shader classes and metadata in the executable | Many types remained registered |
| Cooked shader permutations | Actual serialized shader objects and executable shader code | Required RT permutations were missing |
| Mesh data | Render LODs, Nanite fallback data, RT proxy objects | Render LODs survived; inspected Nanite meshes arrived without RT proxies |
| Mesh-material shaders | Per-material/per-vertex-factory compute/hit shaders | Landscape converters were missing; global shader restoration did not supply them |
| Lighting representation | Lumen cards and Surface Cache coverage | Some RT-visible objects, especially skinned foreground geometry, had no coverage |

A string, symbol, or registered shader type is not proof of a usable compiled shader. A successful launch is not proof that the RT scene contains the terrain.

Epic's [shader-development documentation](https://dev.epicgames.com/documentation/unreal-engine/shader-development-in-unreal-engine) explains the distinction between global shaders, material shaders, and mesh-material shaders. That distinction was central to this restoration.

## 2. Record the exact target and preserve a baseline

This implementation targets the executable recorded in [build-manifest.json](build-manifest.json):

- Game: Subnautica 2, Win64 Test build, custom UE 5.7.4 branch, game CL 138154.
- Donor: stock UE 5.7.4, editor CL 51494982, installed here at E:\UE_5.7.
- Shader platform: PCD3D_SM6 / Direct3D 12.
- Game executable SHA-256: `5D2E35B4FCFC6049436ECDC1FDC03A30A3C2E147FC793ED220739D9284FFAC14`.

The game shipped a matching PDB. That made function addresses, structure sizes, member offsets and native type names much easier to establish. Editor debugging symbols were not required for the donor cook; the game's own matching symbols were the important advantage.

Before modifying anything, preserve executable hashes, original configuration, original global shader data and baseline logs/screenshots. Keep test saves separate from the user's real save. This project uses an isolated `ProbeProfile` for copied-save tests.

The original executable and PAK/IoStore archives were left unchanged on disk. Activation uses temporary startup files and in-memory hooks.

## 3. Inspect the native implementation

The tools were:

- UE's installed C++ source and shader source as a reference for the corresponding engine version.
- The game's matching PDB, queried through Microsoft's DIA SDK.
- MSVC `dumpbin /DISASM /RANGE` to check actual executable instructions.
- Small C++ and Python utilities for metadata, shader maps and container data.
- Game logs and the D3D12 debug layer for runtime failures.

[Tools/PdbLayout.cpp](Tools/PdbLayout.cpp) reads PDB type/member layouts. Public symbol RVAs were also catalogued into `game-symbols.tsv`. The DIA API supports those symbol queries; see Microsoft's [DIA getting-started documentation](https://learn.microsoft.com/en-us/visualstudio/debugger/debug-interface-access/getting-started-debug-interface-access-sdk?view=visualstudio).

Useful targets included:

- Global shader loading and `VerifyGlobalShaders`.
- `FShader`, shader-map contents, resource tables and frozen-pointer layouts.
- `FShaderParametersMetadata` and RHI uniform-buffer layouts.
- `FStaticMeshRenderData::InitResources` and its render-LOD RT reconstruction routine.
- `FLandscapeComponentSceneProxy::GetDynamicRayTracingInstances`.
- Dynamic geometry's material-shader lookup and dispatch code.
- `UGameEngine::Tick` and native console-command processing.

Check instructions, call signatures, structure offsets, enum values and target-platform indexing against the actual executable. Do not infer an ABI from an identically named stock UE class alone. For example, this UE version indexes `GGlobalShaderMap` by shader platform, not directly by feature level.

Every native hook in this implementation is specific to this build. It uses module-base-relative addresses, executable/hash checks and instruction/type checks. Replacing the expected executable hash alone does not port a hook.

## 4. Inventory the cooked shaders

Extract a copy of the original SM6 global shader cache from the game's packaged files using the appropriate UE archive tools. The logical engine asset is normally named `Engine/GlobalShaderCache-PCD3D_SM6.bin`. Preserve the game archives themselves.

Here the original map contained 473 source sections. Some referenced code in the game's shared IoStore shader library rather than carrying code inline.

The local tools are:

- [shader_sections.py](shader_sections.py): reads serialized global sections, frozen contents, dependencies, pointer tables, patch records and resource information.
- [iostore_read.py](iostore_read.py): reads this unencrypted UE 5.7 container layout and grouped shader bytecode, using the locally installed Oodle DLL when needed.
- [inventory.py](inventory.py): maps hashed shader/source names to names retained in the executable.
- [shader-inventory.json](shader-inventory.json): the original investigation's named inventory. Regenerate it when comparing different donor data.

The shader-name hash helper uses the matching engine's CityHash implementation and the normalization used by the scripts. Using another hash function or different case normalization gives incorrect matches.

These parsers have deliberate compatibility checks. In particular, the existing-section merger does not implement arbitrary shader pipelines or vertex-factory table merges. It asserts when it encounters an unsupported case. The IoStore script's library selection, including the 10,461-shader fingerprint, is specific to this game build. Do not remove assertions or reuse that count as a universal library identifier.

## 5. Force initialization experimentally and follow the first real failure

The initial startup experiment enabled the RT subsystem and on-demand switching:

```ini
r.RayTracing=1
r.RayTracing.EnableOnDemand=1
r.RayTracing.Enable=1
r.SkinCache.CompileShaders=1
r.Lumen.HardwareRayTracing=1
```

That exposed missing cooked global shaders, initially including `FTransferFunctionOidnCS`. Disabling a gameplay feature such as path tracing or a denoiser did not necessarily remove its startup shader-validation dependency.

The useful loop was:

1. Reproduce in a controlled launch.
2. Identify the first missing permutation or validation failure.
3. Restore or correct that dependency.
4. Launch again, keeping native validation enabled.

A startup dependency is not evidence that the corresponding feature is active in gameplay. We did not make `VerifyGlobalShaders` return success unconditionally.

## 6. Build a donor project, then make its shader interfaces compatible

The donor project is [ShaderCook/HWRTShaderCook.uproject](ShaderCook/HWRTShaderCook.uproject). It targets DX12/SM6 and enables the required RT compilation settings and NNEDenoiser plugin registrations.

Stock UE 5.7.4 shaders were only a starting point. The game has a custom engine branch. After the first missing shaders were supplied, rendering failed because the game's View uniform buffer did not match the donor's layout.

The fix was:

1. At a verified startup point, export the game's live registered uniform metadata, including nested members, offsets, types, array sizes, binding information and RHI layout hashes.
2. Save that snapshot as `game-uniform-metadata.json`.
3. In an editor-only plugin, reconstruct the corresponding donor metadata before the new compilation.
4. Rebuild uniform declarations, resource tables and RHI layouts.
5. Assert agreement with the captured native layout hashes.
6. Cook again.

Implementation:

- [Tools/MetadataSnapshot.h](Tools/MetadataSnapshot.h): native metadata capture; the helper exposes `-HWRTMetadata=<file>` for development captures.
- [GameUniformLayouts.cpp](ShaderCook/Plugins/ShaderMetadataExport/Source/ShaderMetadataExport/Private/GameUniformLayouts.cpp): cook-only metadata adaptation.
- [ShaderMetadataExport.cpp](ShaderCook/Plugins/ShaderMetadataExport/Source/ShaderMetadataExport/Private/ShaderMetadataExport.cpp): startup integration and metadata export.

The snapshot contained 204 records including nested definitions; 154 known global uniform definitions were reconstructed and checked against native RHI hashes. The numeric record IDs in the snapshot link records together; the editor does not dereference them as live game pointers.

We also compared selected pass parameter offsets and GPU-scene strides. Matching uniform hashes alone does not prove that every structured-buffer format, shader define or CPU/GPU data contract matches.

The editor adaptation is isolated to the donor project. It does not replace game DLLs with stock editor DLLs or modify the editor installation. Broad `#define private public` header tricks caused MSVC symbol problems during development; the adapter instead uses narrowly scoped member-pointer access while retaining the engine's original declarations.

## 7. Match project compile settings, not just memory layouts

A second important mismatch survived the uniform-layout repair:

```ini
r.LightFunctionAtlas.Format=1
```

Subnautica 2 used the colored light-function atlas, while the first donor cook used the scalar default. Lumen's shadow-mask encoding depends on that setting. A shader can have valid bindings and still write the wrong packed texel/channel layout.

The Satisfactory restoration's `AUXILIARY_HWRT.md` described this same class of scalar-versus-colored mask failure. That provided a useful lead. We checked this game's actual startup log, confirmed Format=1, and rebuilt the donor with that project setting.

Other project/platform defines must be investigated in the same way: bindless configuration, static binding layout, material system, light-function features and any game-specific renderer changes. ShaderCompiler can inject project globals after shader-type environment setup, so setting a define in the wrong place may not affect the final compile.

The D3D12 debug layer also identified a bindless root-signature mismatch during full-pipeline experiments. The session now uses `rhi.Bindless=RayTracing`. Removing validation would have hidden the mismatch rather than corrected it.

## 8. Merge additions without replacing the custom game shader map

Blindly installing the stock editor's entire global shader cache would replace game-specific shaders and layouts.

Instead, [merge_shaders.py](merge_shaders.py) selects requested additions, and [merge_section.py](merge_section.py) merges missing permutations into existing sections while preserving original permutations and their code.

The merger handles the relationships between:

- Shader type/permutation lookup arrays and hash tables.
- Frozen shader objects and relative pointers.
- Type dependencies and pointer-table indices.
- Vtable and name patch records.
- Shader resource indices, code hashes and compressed code.
- Original shared-library code versus the resulting inline section resources.

Unmodified sections remain byte-identical. Unsupported layouts stop the build. [requested-types.json](requested-types.json) records the chosen dependency set, and `merge-report.json` records the output.

For this Test build, the game supports a loose startup override:

```text
Engine/OverrideGlobalShaderCache-PCD3D_SM6.bin
```

That was the activation path used. Another game's Shipping build may not expose it. An arbitrary PAK containing a stock shader cache is not guaranteed to be a valid substitute.

## 9. Restore mesh geometry separately

Valid RT shaders still need a valid scene representation.

The startup helper hooks the native static-mesh resource initialization path. For eligible meshes with render LODs and no existing RT proxy, it calls the game's own `InitializeRayTracingRepresentationFromRenderingLODs` routine. Existing proxies are preserved.

Using the native initializer preserves the game's normal resource management and geometry ownership instead of inventing a separate BLAS/TLAS implementation.

In loaded samples, 1,835 Nanite mesh initializations in the isolated main map and 2,080 in the copied save arrived with null RT proxies. Those are samples, not proof about every cooked asset. Surviving render LODs allowed eligible RT representations to be reconstructed.

The native implementation is in [Tools/HWRTLauncher.cpp](Tools/HWRTLauncher.cpp).

## 10. Treat terrain as a separate missing dependency

The user's Lumen overview comparison exposed missing seafloor geometry despite a successful launch and working static props.

Runtime probes established that:

- Landscape RT was enabled by its CVar.
- Native Landscape collection ran.
- Every original `FRayTracingDynamicGeometryConverterCS` lookup failed.

That converter is a mesh-material shader. It is not supplied by a global-only shader cook.

[TerrainConverterExport.cpp](ShaderCook/Plugins/ShaderMetadataExport/Source/ShaderMetadataExport/Private/TerrainConverterExport.cpp) narrowly compiles a geometry-only donor material for `FLandscapeVertexFactory`. It exports distinct opaque and masked-dispatch converter variants with compatible vertex-factory/uniform bindings. The exported converter has no material uniform buffer bound.

Use distinct material/cache identities when changing the donor material definition or target profile. Verify the resulting code and bound parameters; an opaque shader reused for a masked dispatch can have the wrong vertex/index-buffer contract even when both serialize successfully.

The mesh shader objects are serialized in a native shader-map container for transport/loading; this does not turn them into ordinary material-independent global shaders.

At one verified dynamic-geometry lookup call site, [Tools/TerrainProbe.h](Tools/TerrainProbe.h):

1. Calls the original material lookup first.
2. Accepts the fallback only for the exact supported converter type and Landscape vertex factory.
3. Returns the compatible donor shader and its owning shader-map resource.
4. Leaves geometry collection, updates, BLAS creation and resource lifetime to native game code.

The fallback supplied tens of thousands of converter lookups, and copied-save HWRT overview captures visibly regained the terrain.

This geometry-only material does not reproduce the game's own WPO, displacement or visibility-hole expressions. Those require additional material-specific work. Do not generalize this fallback to other vertex factories or pass arbitrary donor material uniform buffers into the game.

## 11. Restrict the feature set to what is actually restored

The supported path is inline DXR Lumen with Surface Cache lighting.

The helper restricts full ray-generation/pipeline capability while retaining genuine inline DXR support. This avoids selecting full material-hit pipelines that the restoration has not supplied. Merely setting the lighting-mode CVar cannot restore missing game-specific material hit shaders.

The optional ray-traced volumetric-fog injection permutations also do not match the game's custom water-line-disocclusion fog variants. A narrowly guarded feature predicate rejects those RT-fog combinations and preserves the original raster fog. This is separate from whether fog appears in a Lumen scene visualization.

Pink in the overview means missing Surface Cache coverage. It is not automatically memory corruption. A skeletal-geometry exclusion experiment removed the large pink/black foreground hands/equipment shapes while retaining the terrain. The optional `-ExcludeSkeletal` switch exposes that tradeoff; it also removes skinned creatures from RT.

## 12. Add safe activation, runtime controls and recovery

[Launch-HWRT.ps1](Launch-HWRT.ps1) validates hashes, backs up startup files, installs the temporary cache/configuration and restores prior files when the game ends. It records recovery state before mutation. The launcher refuses concurrent game sessions.

The native helper starts its own game process, uses a verified startup breakpoint to install the guarded hooks, restores the instruction and detaches. It does not leave the game running under a debugger during ordinary play.

[Tools/TickControl.h](Tools/TickControl.h) executes the RT enable/disable console commands on the game thread. F8 disables and F9 enables, with the subsystem kept initialized. It avoids calling thread-sensitive engine code from an arbitrary remote thread.

The existing incompatible UE4SS proxy was temporarily disabled for these sessions and restored afterward. Other mod-loader combinations are not automatically compatible.

## 13. Validate images, scene contents and performance

Verification proceeded beyond startup:

- Preserve shader/type/uniform validation.
- Use the D3D12 debug layer.
- Render the frontend, then a real map.
- Compare SWRT and HWRT overview images from a copied save.
- Check terrain and other geometry classes separately.
- Exercise on/off/on and initialized-but-disabled startup.
- Check normal-startup recovery and original-save hashes.
- Profile after warmup with unchanged graphics settings.

GPU-based validation was attempted but did not complete the bounded instrumented-PSO run. It remains incomplete; that is different from a passed D3D12 debug-layer run.

The later latency report exposed two costs. Terrain was forced to regenerate every frame, and the engine's default frame queue amplified render time into a much larger reported Input time.

Controlled presented-window tests measured the same native `GInputLatencyTime` used by Stat Unit. Offscreen tests were useful for CPU/GPU work but not that presentation-latency measurement. Original/fixed/original/fixed testing confirmed the cause.

The installed session settings are:

```ini
r.GTSyncType=1
r.OneFrameThreadLag=0
r.RayTracing.Geometry.Landscape.LODsUpdateEveryFrame=-1
```

The terrain setting removes forced every-frame updates while retaining native LOD/fractional-LOD/heightmap-bias invalidation. In the tested save at 1080p/High, reported Input fell from roughly 81–83 ms to around 41 ms, and frame time improved slightly. [PERFORMANCE.md](PERFORMANCE.md) contains the matrix, repeat measurements and limits.

## Rebuilding this exact implementation

Prerequisites are the matching game build/data/PDB, the donor editor, MSVC x64 tools, a Windows SDK and DIA SDK, and Python. The UE installation supplies Python and the local shader/compression tooling used here.

The source already contains the captured metadata and original-data working copies for this installation. A new target requires its own inventory and metadata.

Run the following from PowerShell after checking paths:

```powershell
$GameRoot = 'C:\Program Files (x86)\Steam\steamapps\common\Subnautica2'
$EditorRoot = 'E:\UE_5.7'
$ModRoot = Join-Path $GameRoot 'Modding\HWRT'
$Py = Join-Path $EditorRoot 'Engine\Binaries\ThirdParty\Python3\Win64\python.exe'

& (Join-Path $ModRoot 'Tools\build.cmd')
& (Join-Path $ModRoot 'Cook-GameShaders.ps1') -EditorRoot $EditorRoot
& $Py (Join-Path $ModRoot 'inventory.py')
& (Join-Path $ModRoot 'Build-Patch.ps1')
```

The cook script builds the editor-only adapter, applies the native uniform snapshot, exports the terrain converters and cooks the global shaders. Build-Patch performs the selective merge. Its optional PAK output is not used by the installed launcher.

Important local assumptions to adjust before sharing/rebuilding elsewhere:

- Build-Patch, Python helpers and native build tools contain local editor/VS/DIA paths.
- Native hooks, metadata-reader offsets, enum/platform assumptions and shader serialization offsets are target-specific.
- The CityHash helper was built from the matching engine implementation with local compatibility headers; a clean source distribution must arrange that dependency from the recipient's engine installation.
- The IoStore library fingerprint and game-container path are target-specific.
- The metadata snapshot must correspond to the target game build.
- `Test-Restore.ps1` and `Install-TestPatch.ps1` are development tools with persistent overrides; the public session wrapper provides automatic cleanup.

After a same-build rebuild, refresh only the payload/helper hashes. Keep the executable guard:

```powershell
function Get-SHA256([string]$Path) {
    $stream = [IO.File]::OpenRead($Path)
    $sha = [Security.Cryptography.SHA256]::Create()
    try { [BitConverter]::ToString($sha.ComputeHash($stream)).Replace('-','') }
    finally { $sha.Dispose(); $stream.Dispose() }
}
$ManifestPath = Join-Path $ModRoot 'build-manifest.json'
$Manifest = Get-Content -LiteralPath $ManifestPath -Raw | ConvertFrom-Json
$Exe = Join-Path $GameRoot 'Subnautica2\Binaries\Win64\Subnautica2-Win64-Test.exe'
if ((Get-SHA256 $Exe) -ne $Manifest.executable_sha256) {
    throw 'Different game executable: re-establish compatibility before changing this guard.'
}
$Manifest.launcher_sha256 = Get-SHA256 (Join-Path $ModRoot 'Tools\HWRTLauncher.exe')
$Manifest.shader_override_sha256 = Get-SHA256 (Join-Path $ModRoot 'Patch\Engine\GlobalShaderCache-PCD3D_SM6.bin')
$Manifest | ConvertTo-Json | Set-Content -LiteralPath $ManifestPath
```

Then use Launch-HWRT.cmd for a controlled test and verify logs, images, switching, performance and cleanup again.

## What another game would require

Reuse the investigation order and evidence standards. Re-establish all of the following:

1. Whether the native RHI and renderer implementations actually exist.
2. Executable/PDB identity, ABI layouts and guarded hook sites.
3. Shader platform, container format, name hashing and frozen serialization.
4. Project shader defines, global uniform layouts and structured-buffer contracts.
5. Native geometry generation and shader availability for each vertex factory.
6. A supported early shader-loading path and correct resource lifetime.
7. A limited feature set that is supported by the recovered material data.
8. Real-scene visual, switching and latency validation.

If the renderer/RHI code itself was compiled out, this donor method cannot recreate it by supplying shaders. That becomes a renderer/backend integration project. If game-specific material hit shaders are absent, default editor materials cannot reproduce their appearance.

For sharing this work, share this walkthrough and selected source/configuration files. The complete local working directory also contains copied saves, account-bearing game logs, caches and temporary build products; it is not a prepared public source package.

## Follow-up: visible geometry can still reject shadow rays

The Cicada wreck provided a separate content-side failure after geometry restoration: its trimsheet master had its cooked RT-shadow flag disabled. Controlled tests ruled out forced two-sided rays and mesh-section filtering; a diagnostic override of the native material shadow accessor restored the missing occlusion. `SHADOWS.md` records the tests. The final `Tools/WreckShadowFix.h` correction matches the exact base material and package and accepts only its opaque/masked instances, retaining native component and section shadow controls. When porting this method, inspect material shadow eligibility and instance masks independently of reflection visibility; do not assume an asset visible in a normals/RT debug view must also cast RT shadows.

## Follow-up: logical visibility differs from RT retention

The native renderer can retain hidden primitives for shadows/indirect light, and RT gathering does not necessarily apply owner visibility the same way as the main view. The user requested exclusion of logically hidden geometry while preserving offscreen objects. `Tools/HiddenGeometry.h` adds a per-view native `IsShown` test to the early RT primitive filter, preserving the original exclusions. `HIDDEN-GEOMETRY.md` records the ABI checks and controlled hide/restore test. This is a scene-inclusion policy change, independent of shader restoration and resource allocation; port it only after verifying the target's view/proxy layouts and all relevant culling paths.
