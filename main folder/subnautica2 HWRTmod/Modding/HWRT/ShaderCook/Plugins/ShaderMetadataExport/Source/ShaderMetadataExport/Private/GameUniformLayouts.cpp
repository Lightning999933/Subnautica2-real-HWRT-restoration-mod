// Editor-only donor adaptation. No game executable or editor installation files are changed.
#include "CoreMinimal.h"
// UE exposes no API to replace a registered uniform definition. This isolated
// cook-only module rebuilds its metadata before compiling the donor SM6 map.
#include "ShaderParameterMetadata.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonSerializer.h"

// Explicit template instantiation grants access without changing the engine
// declarations or the access-sensitive MSVC symbol names of private methods.
template<class Tag,typename Tag::Type Value> struct MetadataAccess {
 friend typename Tag::Type Access(Tag){return Value;}
};
#define META_FIELD(Name,FieldType) \
 struct Name##Tag {using Type=FieldType FShaderParametersMetadata::*;friend Type Access(Name##Tag);}; \
 template struct MetadataAccess<Name##Tag,&FShaderParametersMetadata::Name>;
META_FIELD(Layout,FUniformBufferLayoutRHIRef)
META_FIELD(Members,TArray<FShaderParametersMetadata::FMember>)
META_FIELD(Size,const uint32)
META_FIELD(ResourceTableCache,TArray<FUniformResourceEntry>)
struct InitLayoutTag {using Type=void(FShaderParametersMetadata::*)(FRHIUniformBufferLayoutInitializer*);friend Type Access(InitLayoutTag);};
template struct MetadataAccess<InitLayoutTag,&FShaderParametersMetadata::InitializeLayout>;
struct InitDeclarationTag {using Type=void(FShaderParametersMetadata::*)();friend Type Access(InitDeclarationTag);};
template struct MetadataAccess<InitDeclarationTag,&FShaderParametersMetadata::InitializeUniformBufferDeclaration>;

static const TCHAR* KeepString(const FString& Text, bool NullIfEmpty=false) {
 if(NullIfEmpty && Text.IsEmpty())return nullptr;
 TCHAR* Copy=(TCHAR*)FMemory::Malloc((Text.Len()+1)*sizeof(TCHAR));FCString::Strncpy(Copy,*Text,Text.Len()+1);return Copy;
}

void ApplyGameUniformLayouts(const FString& Filename) {
 FString Text;checkf(FFileHelper::LoadFileToString(Text,*Filename),TEXT("Cannot read game uniform metadata"));
 TArray<TSharedPtr<FJsonValue>> Values;
 checkf(FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Values),TEXT("Invalid game metadata JSON"));
 TMap<uint64,TSharedPtr<FJsonObject>> Records;
 TMap<FString,FShaderParametersMetadata*> Existing;
 TMap<uint64,FShaderParametersMetadata*> Built;
 for(auto& Value:Values){auto R=Value->AsObject();Records.Add((uint64)R->GetNumberField(TEXT("id")),R);}
 for(auto& Entry:FShaderParametersMetadata::GetNameStructMap()){
  auto* M=Entry.Value;if(M->GetShaderVariableName())Existing.Add(M->GetShaderVariableName(),M);
 }
 TFunction<FShaderParametersMetadata*(uint64)> Build;
 Build=[&](uint64 Id)->FShaderParametersMetadata* {
  if(!Id)return nullptr;
  if(auto** Found=Built.Find(Id))return *Found;
  auto R=Records.FindChecked(Id);
  FString Variable=R->GetStringField(TEXT("shader_variable"));
  auto* Old=Existing.FindRef(Variable);
  if(Old)Built.Add(Id,Old);
  TArray<FShaderParametersMetadata::FMember> Members;
  for(auto& MemberValue:R->GetArrayField(TEXT("members"))){
   auto M=MemberValue->AsObject();
   Members.Emplace(KeepString(M->GetStringField(TEXT("name"))),KeepString(M->GetStringField(TEXT("shader_type"))),0,
    (uint32)M->GetNumberField(TEXT("offset")),(EUniformBufferBaseType)(uint8)M->GetNumberField(TEXT("base_type")),
    (EShaderPrecisionModifier::Type)(uint8)M->GetNumberField(TEXT("precision")),
    (uint32)M->GetNumberField(TEXT("rows")),(uint32)M->GetNumberField(TEXT("columns")),(uint32)M->GetNumberField(TEXT("array_elements")),Build((uint64)M->GetNumberField(TEXT("struct_id"))));
  }
  uint32 Size=(uint32)R->GetNumberField(TEXT("size"));
  if(Old){
   // Preserve the registered metadata object so all existing shader parameter
   // structs continue to refer to the same object, with the game's definition.
   (Old->*Access(LayoutTag{})).SafeRelease();(Old->*Access(MembersTag{}))=MoveTemp(Members);FMemory::Memcpy((void*)&(Old->*Access(SizeTag{})),&Size,sizeof(Size));
   (Old->*Access(ResourceTableCacheTag{})).Empty();
   (Old->*Access(InitDeclarationTag{}))();(Old->*Access(InitLayoutTag{}))(nullptr);
  }else{
   Old=new FShaderParametersMetadata((FShaderParametersMetadata::EUseCase)(uint8)R->GetNumberField(TEXT("use_case")),
    (EUniformBufferBindingFlags)(uint8)R->GetNumberField(TEXT("binding_flags")),KeepString(R->GetStringField(TEXT("layout_name"))),
    KeepString(R->GetStringField(TEXT("type"))),KeepString(Variable,true),KeepString(R->GetStringField(TEXT("static_slot")),true),
    __FILE__,0,Size,Members,true,nullptr,(FShaderParametersMetadata::EUsageFlags)(uint8)R->GetNumberField(TEXT("usage_flags")));
   Built.Add(Id,Old);
  }
  uint32 Expected=(uint32)R->GetNumberField(TEXT("layout_hash"));
  if(Expected && Old->GetUseCase()==FShaderParametersMetadata::EUseCase::UniformBuffer){
   checkf(Old->GetLayout().GetHash()==Expected,TEXT("Game uniform layout mismatch for %s: generated %u expected %u"),*Variable,Old->GetLayout().GetHash(),Expected);
  }
  return Old;
 };
 int32 Count=0;
 // Adapt only globally registered definitions that this editor knows about.
 // Game-only nested definitions are constructed on demand from the snapshot.
 for(auto& Pair:Records){
  auto R=Pair.Value;
  if(Existing.Contains(R->GetStringField(TEXT("shader_variable")))){Build(Pair.Key);++Count;}
 }
 UE_LOG(LogTemp,Display,TEXT("Applied and verified %d game uniform buffer definitions"),Count);
}
