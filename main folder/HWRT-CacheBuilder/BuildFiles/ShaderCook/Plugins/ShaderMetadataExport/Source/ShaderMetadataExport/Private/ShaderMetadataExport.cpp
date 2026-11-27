#include "Modules/ModuleManager.h"
#include "GlobalShader.h"
#include "Shader.h"
#include "ShaderCore.h"
#include "ShaderCompiler.h"
#include "Interfaces/ITargetPlatformManagerModule.h"
#include "ShaderParameterMetadata.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "Misc/Compression.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/JsonSerializer.h"
#include "HAL/FileManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogLumenHWRTExport, Log, All);
#include "Misc/CoreDelegates.h"

static TSharedRef<FJsonObject> Metadata(const FShaderParametersMetadata* Meta, int Depth = 0) {
    auto Object = MakeShared<FJsonObject>();
    if (!Meta || Depth > 8) return Object;
    Object->SetStringField(TEXT("type"), Meta->GetStructTypeName());
    Object->SetNumberField(TEXT("size"), Meta->GetSize());
    if (Meta->GetUseCase()==FShaderParametersMetadata::EUseCase::UniformBuffer) {
        const auto& Layout=Meta->GetLayout();
        Object->SetNumberField(TEXT("layout_hash"),Layout.GetHash());
        Object->SetNumberField(TEXT("constant_bytes"),Layout.ConstantBufferSize);
        Object->SetNumberField(TEXT("binding_flags"),uint32(Layout.BindingFlags));
        Object->SetNumberField(TEXT("layout_flags"),uint32(Layout.Flags));
        Object->SetNumberField(TEXT("static_slot"),uint32(Layout.StaticSlot));
        TArray<TSharedPtr<FJsonValue>> Resources;
        for (const auto& R : Layout.Resources) {
            auto Item=MakeShared<FJsonObject>();
            Item->SetNumberField(TEXT("offset"),R.MemberOffset); Item->SetNumberField(TEXT("base_type"),uint32(R.MemberType));
            Resources.Add(MakeShared<FJsonValueObject>(Item));
        }
        Object->SetArrayField(TEXT("layout_resources"),Resources);
    }
    TArray<TSharedPtr<FJsonValue>> Members;
    for (const auto& Member : Meta->GetMembers()) {
        auto Item = MakeShared<FJsonObject>();
        Item->SetStringField(TEXT("name"), Member.GetName());
        Item->SetStringField(TEXT("shader_type"), Member.GetShaderType());
        Item->SetNumberField(TEXT("offset"), Member.GetOffset());
        Item->SetNumberField(TEXT("base_type"), int32(Member.GetBaseType()));
        Item->SetNumberField(TEXT("rows"), Member.GetNumRows());
        Item->SetNumberField(TEXT("columns"), Member.GetNumColumns());
        Item->SetNumberField(TEXT("array_elements"), Member.GetNumElements());
        if (Member.GetStructMetadata()) Item->SetObjectField(TEXT("struct"), Metadata(Member.GetStructMetadata(), Depth+1));
        Members.Add(MakeShared<FJsonValueObject>(Item));
    }
    Object->SetArrayField(TEXT("members"), Members);
    return Object;
}

void ApplyGameUniformLayouts(const FString& Filename);
void ExportTerrainConverter(const FString& Filename);
class FShaderMetadataExport : public IModuleInterface {
 FDelegateHandle Ready;
 void Export() {
  FString GameLayouts;
  if(FParse::Value(FCommandLine::Get(),TEXT("GameUniformLayouts="),GameLayouts))ApplyGameUniformLayouts(GameLayouts);
  FString TerrainFile;
  if(FParse::Value(FCommandLine::Get(),TEXT("TerrainConverterOutput="),TerrainFile))ExportTerrainConverter(TerrainFile);
  FString File;
  if(!FParse::Value(FCommandLine::Get(),TEXT("ShaderMetadataOutput="),File))return;
  auto Root=MakeShared<FJsonObject>();
  for(TLinkedList<FShaderType*>::TIterator It(FShaderType::GetTypeList());It;It.Next()) {
   FShaderType* Type=*It;
   if(Type->GetGlobalShaderType() && Type->GetRootParametersMetadata())Root->SetObjectField(Type->GetName(),Metadata(Type->GetRootParametersMetadata()));
  }
  FString Json;FJsonSerializer::Serialize(Root,TJsonWriterFactory<>::Create(&Json));
  FFileHelper::SaveStringToFile(Json,*File);
 }
 public:
 void StartupModule() override {Ready=FCoreDelegates::OnPostEngineInit.AddRaw(this,&FShaderMetadataExport::Export);}
 void ShutdownModule() override {FCoreDelegates::OnPostEngineInit.Remove(Ready);}
};
IMPLEMENT_MODULE(FShaderMetadataExport,ShaderMetadataExport)

