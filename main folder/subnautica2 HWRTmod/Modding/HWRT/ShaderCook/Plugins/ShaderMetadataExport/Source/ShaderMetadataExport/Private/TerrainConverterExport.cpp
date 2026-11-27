// Cook one non-WPO landscape geometry converter; material shading is unchanged.
#include "CoreMinimal.h"
#include "Materials/Material.h"
#include "Engine/EngineTypes.h"
#include "MaterialDomain.h"
#include "UObject/Package.h"
#include "MaterialShared.h"
#include "MaterialShaderType.h"
#include "GlobalShader.h"
#include "ShaderCompiler.h"
#include "VertexFactory.h"
#include "Interfaces/ITargetPlatformManagerModule.h"
#include "Serialization/MemoryWriter.h"
#include "Serialization/ArchiveSavePackageDataBuffer.h"
#include "Misc/FileHelper.h"

class FTerrainConverterMaterial final : public FMaterialResource {
 bool Masked;
public:
 explicit FTerrainConverterMaterial(bool InMasked):Masked(InMasked){}
 virtual bool IsSpecialEngineMaterial() const override {return true;}
 virtual bool IsUsedWithLandscape() const override {return true;}
 virtual bool ShouldCache(const FShaderType* Type,const FVertexFactoryType* VF) const override {
  return VF && FCString::Strcmp(VF->GetName(),TEXT("FLandscapeVertexFactory"))==0
   && FCString::Strcmp(Type->GetName(),TEXT("FRayTracingDynamicGeometryConverterCS"))==0;
 }
 virtual FGuid GetMaterialId() const override {return FGuid(0x781702b1,0x5a734bc7,0xa793ec13,0xca020030+Masked);}
 virtual EBlendMode GetBlendMode() const override {return Masked ? (EBlendMode)1 : (EBlendMode)0;}
 virtual FString GetFriendlyName() const override {return TEXT("HWRTLandscapeGeometryOnly");}
};

void ExportTerrainConverter(const FString& Filename){
 auto* Export=new FGlobalShaderMap(SP_PCD3D_SM6);
 auto* Type=FindShaderTypeByName(TEXT("FRayTracingDynamicGeometryConverterCS"));check(Type);
 auto* Section=Export->FindOrAddSection(Type);
 FString Hashes;
 for(int32 Permutation=0;Permutation<2;Permutation++){
 auto* Material=new FTerrainConverterMaterial(Permutation!=0);
 auto* Source=DuplicateObject<UMaterial>(UMaterial::GetDefaultMaterial(MD_Surface),GetTransientPackage());
 Source->AddToRoot();Source->BlendMode=Permutation ? BLEND_Masked : BLEND_Opaque;
 Material->SetMaterial(Source,nullptr,SP_PCD3D_SM6,EMaterialQualityLevel::High);
 checkf(Material->CacheShaders(),TEXT("Terrain converter material compilation could not start"));
 GShaderCompilingManager->FinishAllCompilation();
 Material->FinishCacheShaders();
 auto* Map=Material->GetGameThreadShaderMap();check(Map);
 Map->GetMutableContent(); // Thaw shader type/VF pointers before reserializing.
 auto* VF=FVertexFactoryType::GetVFByName(FHashedName(TEXT("FLandscapeVertexFactory")));
 check(VF);
 auto* MeshMap=Map->GetMeshShaderMap(VF);check(MeshMap);
 FShader* Shader=MeshMap->GetShader(Type,Permutation);check(Shader);
 const int32 Index=Map->GetResourceCode()->ShaderHashes.IndexOfByKey(Shader->GetOutputHash());check(Index!=INDEX_NONE);
 // This separate, process-lifetime container borrows the material shader object.
 // It is never registered as an editor global map or destroyed independently.
 auto* Code=Section->GetResourceCode();
 Hashes+=Shader->GetOutputHash().ToString()+TEXT(" ");
 Code->ShaderHashes.Add(Shader->GetOutputHash());
 Code->ShaderCodeResources.Add(Map->GetResourceCode()->ShaderCodeResources[Index]);
#if WITH_EDITORONLY_DATA
 if(Map->GetResourceCode()->ShaderEditorOnlyDataEntries.IsValidIndex(Index))Code->ShaderEditorOnlyDataEntries.Add(Map->GetResourceCode()->ShaderEditorOnlyDataEntries[Index]);
#endif
 Export->FindOrAddShader(Type,Permutation,Shader);
 }
 Section->FinalizeContent();
 TArray<uint8> Bytes;FMemoryWriter Ar(Bytes);
 FArchiveSavePackageDataBuffer SaveData(GetTargetPlatformManagerRef().FindTargetPlatform(TEXT("Windows")));
 Ar.SetSavePackageData(&SaveData);
 Ar.SetFilterEditorOnly(true);
 Export->SaveToGlobalArchive(Ar);
 checkf(FFileHelper::SaveArrayToFile(Bytes,*Filename),TEXT("Cannot write terrain converter map"));
 UE_LOG(LogTemp,Display,TEXT("Exported landscape converter: %d bytes, shaders %s"),Bytes.Num(),*Hashes);
}
