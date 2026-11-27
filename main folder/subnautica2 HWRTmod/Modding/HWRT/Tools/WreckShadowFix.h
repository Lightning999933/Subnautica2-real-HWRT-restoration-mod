// Restore RT-shadow eligibility only for opaque/masked instances of the exact
// trimsheet master used by the Cicada wreck. Component and mesh-section shadow
// flags remain enforced by the game's original mask/mesh-command builders.
static bool installWreckShadowFix(HANDLE process,uintptr_t base){
    constexpr uintptr_t Accessor=0x048d6490,GetBlendMode=0x048da600,NamePool=0x0d98e340;
    const BYTE expected[]={0x48,0x8b,0x41,0x40,0x0f,0xb6,0x80,0xf6,0x01,0,0,0x24,0x01,0xc3};
    const BYTE blendExpected[]={0x48,0x8b,0xc1,0x48,0x8b,0x49,0x48,0x48,0x85,0xc9,0x75,0x04};
    BYTE actual[sizeof(expected)]{},blendActual[sizeof(blendExpected)]{};SIZE_T got=0;
    if(!ReadProcessMemory(process,(void*)(base+Accessor),actual,sizeof(actual),&got)||got!=sizeof(actual)||std::memcmp(actual,expected,sizeof(actual))||
       !ReadProcessMemory(process,(void*)(base+GetBlendMode),blendActual,sizeof(blendActual),&got)||got!=sizeof(blendActual)||std::memcmp(blendActual,blendExpected,sizeof(blendActual)))return false;
    std::vector<BYTE> code;std::vector<size_t> reject;
    auto emit=[&](std::initializer_list<BYTE> b){code.insert(code.end(),b);};
    auto ptr=[&](uintptr_t v){auto p=(BYTE*)&v;code.insert(code.end(),p,p+8);};
    auto u32=[&](uint32_t v){auto p=(BYTE*)&v;code.insert(code.end(),p,p+4);};
    auto mismatch=[&](){emit({0x0f,0x85});reject.push_back(code.size());u32(0);};
    // Preserve every material that already permits RT shadows.
    emit({0x48,0x8b,0x51,0x40,0xf6,0x82,0xf6,0x01,0,0,0x01,0x74,0x03,0xb0,0x01,0xc3});
    auto matchName=[&](const std::string& name){
        // RDX = UObject; RCX remains FMaterialResource for GetBlendMode.
        emit({0x8b,0x42,0x18,0x44,0x8b,0xd0,0x41,0xc1,0xea,0x10,0x49,0xbb});ptr(base+NamePool);
        emit({0x4f,0x8b,0x5c,0xd3,0x10,0x0f,0xb7,0xc0,0x4d,0x8d,0x1c,0x43});
        emit({0x41,0x0f,0xb7,0x03,0xa8,0x01});mismatch(); // Exact ASCII asset names only.
        emit({0xc1,0xe8,0x06,0x3d});u32((uint32_t)name.size());mismatch();
        for(size_t i=0;i<name.size();i++){
            emit({0x41,0x80,0x7b,(BYTE)(i+2),(BYTE)name[i]});mismatch();
        }
    };
    matchName("M_Trimsheet_LayerStandard");
    emit({0x48,0x8b,0x52,0x20,0x48,0x85,0xd2,0x0f,0x84});reject.push_back(code.size());u32(0);
    matchName("/Game/Materials/_Master/Master/M_Trimsheet_LayerStandard");
    // Honor instance blend overrides; do not make translucent/additive materials
    // cast opaque shadows. Native enum: Opaque=0, Masked=1.
    emit({0x48,0x83,0xec,0x28,0x48,0xb8});ptr(base+GetBlendMode);
    emit({0xff,0xd0,0x48,0x83,0xc4,0x28,0x3c,0x01,0x0f,0x96,0xc0,0xc3});
    const size_t no=code.size();emit({0x31,0xc0,0xc3});
    for(size_t at:reject){int32_t delta=(int32_t)(no-at-4);std::memcpy(code.data()+at,&delta,4);}
    uintptr_t memory=(uintptr_t)VirtualAllocEx(process,nullptr,4096,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);DWORD old=0;
    if(!memory||code.size()>4096||!WriteProcessMemory(process,(void*)memory,code.data(),code.size(),&got)||got!=code.size()||!VirtualProtectEx(process,(void*)memory,4096,PAGE_EXECUTE_READ,&old))return false;
    FlushInstructionCache(process,(void*)memory,code.size());
    BYTE patch[14]={0xff,0x25,0,0,0,0};std::memcpy(patch+6,&memory,8);
    return write(process,base+Accessor,patch,sizeof(patch));
}
