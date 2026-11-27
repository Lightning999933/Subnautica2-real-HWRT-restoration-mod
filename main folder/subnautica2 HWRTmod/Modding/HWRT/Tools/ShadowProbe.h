// Diagnostic only: identify material resources that opt out of RT shadows.
static uintptr_t installShadowMaterialProbe(HANDLE process,uintptr_t base){
    const BYTE expected[]={0x48,0x8b,0x41,0x40,0x0f,0xb6,0x80,0xf6,0x01,0,0,0x24,0x01,0xc3};
    BYTE actual[sizeof(expected)]{};SIZE_T got=0;
    if(!ReadProcessMemory(process,(void*)(base+0x048d6490),actual,sizeof(actual),&got)||got!=sizeof(actual)||std::memcmp(actual,expected,sizeof(actual)))return 0;
    uintptr_t memory=(uintptr_t)VirtualAllocEx(process,nullptr,4096+65536*8,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    if(!memory)return 0;
    uintptr_t slots=memory+4096;
    std::vector<BYTE> code={0x48,0x8b,0x41,0x40,0xf6,0x80,0xf6,0x01,0,0,0x01,0x75,0x1c,
        0x49,0x89,0xc2,0x49,0xc1,0xea,0x04,0x41,0x81,0xe2,0xff,0xff,0,0,0x49,0xbb};
    auto p=(BYTE*)&slots;code.insert(code.end(),p,p+8);
    code.insert(code.end(),{0x4b,0x89,0x04,0xd3,0xb0,0x01,0xc3});
    DWORD old=0;
    if(!WriteProcessMemory(process,(void*)memory,code.data(),code.size(),&got)||got!=code.size()||!VirtualProtectEx(process,(void*)memory,4096,PAGE_EXECUTE_READ,&old))return 0;
    BYTE patch[14]={0xff,0x25,0,0,0,0};std::memcpy(patch+6,&memory,8);
    if(!write(process,base+0x048d6490,patch,sizeof(patch)))return 0;
    return slots;
}
static std::string shadowObjectName(HANDLE process,uintptr_t base,uintptr_t object){
    uint32_t index=0,number=0;uintptr_t block=0;uint16_t header=0;
    if(!read(process,object+0x18,index)||!read(process,object+0x1c,number)||(index>>16)>=8192||!read(process,base+0x0d98e340+0x10+(index>>16)*8,block))return {};
    uintptr_t entry=block+(index&65535)*2;
    if(!read(process,entry,header)||!(header>>6)||(header>>6)>1023)return {};
    int length=header>>6;std::string result;
    if(header&1){
        std::vector<wchar_t> chars(length);SIZE_T got=0;
        if(!ReadProcessMemory(process,(void*)(entry+2),chars.data(),length*2,&got))return {};
        int n=WideCharToMultiByte(CP_UTF8,0,chars.data(),length,nullptr,0,nullptr,nullptr);
        result.resize(n);WideCharToMultiByte(CP_UTF8,0,chars.data(),length,&result[0],n,nullptr,nullptr);
    }else{result.resize(length);SIZE_T got=0;if(!ReadProcessMemory(process,(void*)(entry+2),&result[0],length,&got))return {};}
    if(number)result+="_"+std::to_string(number-1);
    return result;
}
static void observeShadowMaterialProbe(HANDLE process,uintptr_t base,uintptr_t slots){
    std::set<uintptr_t> seen;std::vector<uintptr_t> pointers(65536);
    for(int i=0;i<600;i++){
        if(WaitForSingleObject(process,500)!=WAIT_TIMEOUT)break;
        SIZE_T got=0;if(!ReadProcessMemory(process,(void*)slots,pointers.data(),pointers.size()*8,&got))break;
        for(uintptr_t material:pointers)if(material&&seen.insert(material).second){
            std::string path=shadowObjectName(process,base,material);uintptr_t outer=0;
            for(int depth=0;depth<12&&read(process,material+0x20,outer)&&outer;depth++){
                path=shadowObjectName(process,base,outer)+"."+path;material=outer;
            }
            std::printf("RT_SHADOW_DISABLED,%s\n",path.c_str());
        }
        std::fflush(stdout);
    }
}
