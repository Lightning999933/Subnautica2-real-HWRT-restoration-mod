using UnrealBuildTool;
public class HWRTShaderCookEditorTarget : TargetRules {
 public HWRTShaderCookEditorTarget(TargetInfo Target):base(Target) {
  Type=TargetType.Editor;
  DefaultBuildSettings=BuildSettingsVersion.V6;
  IncludeOrderVersion=EngineIncludeOrderVersion.Unreal5_7;
 }
}
