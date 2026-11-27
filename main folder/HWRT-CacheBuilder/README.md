# HWRT Cache Builder

1. Install the HWRT launcher files for the supported Subnautica 2 build.
2. Open `Open-CacheBuilder.cmd` and select the game and Unreal Engine 5.7.4 installation folders.
3. Close the game, select **Build and install**, and wait for confirmation. Then start the game with `Launch-HWRT.cmd`.

The first build compiles the shader cook plugin. It requires a UE-compatible Visual Studio C++ toolchain and Windows SDK in addition to the editor. Editor debug symbols are unnecessary. The builder uses the game's install and your local editor to generate the cache. It includes the existing shader-name hash helper and game layout metadata. The helper's redistribution provenance should be reviewed before publishing this builder.

Build workspaces and logs are under `%LOCALAPPDATA%\HWRTCacheBuilder`. The cache is installed only after the extraction, cook, and merge succeed. The installed launcher and game must match the build this builder supports.

For command-line use, run `Build-Cache.ps1 -Game PATH -Editor PATH`. Add `-PrepareOnly` to verify local shader extraction without cooking or installing.
