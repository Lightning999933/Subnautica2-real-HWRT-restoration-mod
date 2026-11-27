using UnrealBuildTool;
public class ShaderMetadataExport : ModuleRules {
 public ShaderMetadataExport(ReadOnlyTargetRules Target):base(Target) {
  PCHUsage=PCHUsageMode.NoPCHs;
  bUseUnity=false;
  PrivateDependencyModuleNames.AddRange(new string[]{"Core","CoreUObject","Engine","RenderCore","RHI","Json"});
 }
}
