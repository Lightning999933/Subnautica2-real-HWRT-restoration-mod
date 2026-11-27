// Geometry-only Landscape converter fallback, with optional diagnostic counters.
struct TerrainProbeCounters {uint64_t visits,lookups,found,lastProxy,meshInits,naniteInits,naniteHasProxy,naniteMissingProxy,fallbacks,lastVF,lastType,lastPermutation;};
static void appendMeshInventory(std::vector<BYTE>& code,uintptr_t counters){
    auto emit=[&](std::initializer_list<BYTE> b){code.insert(code.end(),b);};
    auto ptr=[&](uintptr_t v){auto p=(BYTE*)&v;code.insert(code.end(),p,p+8);};
    std::vector<size_t> finish;
    emit({0x9c,0x50,0x41,0x52,0x49,0xba});ptr(counters+32);
    emit({0xf0,0x49,0xff,0x02,0x48,0x8b,0x41,0x40,0x48,0x85,0xc0,0x74,0});finish.push_back(code.size()-1);
    emit({0x83,0xb8,0xd4,0,0,0,0,0x7e,0});finish.push_back(code.size()-1);
    emit({0xf0,0x49,0xff,0x42,0x08,0x48,0x83,0x79,0x48,0,0x75,0x07});
    emit({0xf0,0x49,0xff,0x42,0x18,0xeb,0x05,0xf0,0x49,0xff,0x42,0x10});
    for(size_t i:finish)code[i]=(BYTE)(code.size()-i-1);
    emit({0x41,0x5a,0x58,0x9d});
}
static uintptr_t installTerrainProbe(HANDLE process,uintptr_t base,bool diagnostic){
    const BYTE landscape[]={0x4c,0x8b,0xdc,0x55,0x41,0x55,0x49,0x8d,0xab,0x88,0xfc,0xff,0xff,0x48,0x81,0xec,0x68,0x04,0,0};
    BYTE actual[sizeof(landscape)]{};SIZE_T done=0;
    if(!ReadProcessMemory(process,(void*)(base+0x039d8f10),actual,sizeof(actual),&done)||std::memcmp(actual,landscape,sizeof(actual)))return 0;
    const BYTE lookup[]={0xe8,0xd5,0x42,0x6f,0x01};BYTE callBytes[5]{};
    if(!ReadProcessMemory(process,(void*)(base+0x031f0b76),callBytes,5,&done)||std::memcmp(callBytes,lookup,5))return 0;
    uintptr_t memory=0;
    for(uintptr_t offset=0x20000000;offset<0x70000000;offset+=0x10000){
        memory=(uintptr_t)VirtualAllocEx(process,(void*)(base+offset),8192,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
        if(memory)break;
    }
    if(!memory)return 0;
    const uintptr_t counters=memory+4096;
    std::vector<BYTE> code;
    auto emit=[&](std::initializer_list<BYTE> b){code.insert(code.end(),b);};
    auto ptr=[&](uintptr_t v){auto p=(BYTE*)&v;code.insert(code.end(),p,p+8);};
    if(diagnostic){
      emit({0x9c,0x50,0x48,0xb8});ptr(counters);emit({0xf0,0x48,0xff,0x00,0x48,0x89,0x48,0x18,0x58,0x9d});
      code.insert(code.end(),landscape,landscape+sizeof(landscape));emit({0xff,0x25,0,0,0,0});ptr(base+0x039d8f10+sizeof(landscape));
    }
    const uintptr_t lookupStub=memory+code.size();
    std::map<std::string,size_t> labels;std::vector<std::pair<size_t,std::string>> fixups;
    auto branch=[&](BYTE condition,const char* label){emit({0x0f,condition});fixups.push_back({code.size(),label});emit({0,0,0,0});};
    auto jump=[&](const char* label){emit({0xe9});fixups.push_back({code.size(),label});emit({0,0,0,0});};
    auto call=[&](uintptr_t target){emit({0x48,0xb8});ptr(target);emit({0xff,0xd0});};
    emit({0x48,0x83,0xec,0x68,0x48,0x89,0x54,0x24,0x20,0x4c,0x89,0x44,0x24,0x28,0x4c,0x89,0x4c,0x24,0x30});
    if(diagnostic){emit({0x49,0xba});ptr(counters);emit({0x4d,0x89,0x42,0x48,0x48,0x8b,0x42,0x30,0x49,0x89,0x42,0x50,0x8b,0x42,0x7c,0x49,0x89,0x42,0x58});}
    call(base+0x048e4e50); // Always prefer the game's actual material converter.
    if(diagnostic){emit({0x49,0xba});ptr(counters);emit({0xf0,0x49,0xff,0x42,0x08});}
    emit({0x84,0xc0});branch(0x84,"fallback");
    if(diagnostic)emit({0xf0,0x49,0xff,0x42,0x10});
    jump("finish");
    labels["fallback"]=code.size();
    emit({0x48,0x8b,0x44,0x24,0x28,0x49,0xba});ptr(base+0x0dbc95f0);emit({0x4c,0x39,0xd0});branch(0x85,"failed");
    emit({0x48,0x8b,0x44,0x24,0x20,0x4c,0x8b,0x40,0x30,0x49,0xba});ptr(base+0x0db514f0);emit({0x4d,0x39,0xd0});branch(0x85,"failed");
    emit({0x44,0x8b,0x48,0x7c,0x41,0x83,0xf9,0x01});branch(0x87,"failed");
    emit({0x48,0xb9});ptr(base+0x0dba9dd0+49*8);emit({0x48,0x8b,0x09,0x48,0x85,0xc9});branch(0x84,"failed");
    emit({0x48,0x8d,0x54,0x24,0x40});call(base+0x0388f890);
    emit({0x48,0x8b,0x44,0x24,0x40,0x48,0x85,0xc0});branch(0x84,"failed");
    emit({0x4c,0x8b,0x54,0x24,0x30,0x4c,0x8b,0x5c,0x24,0x48,0x4d,0x89,0x1a,0x49,0x89,0x42,0x38});
    if(diagnostic){emit({0x49,0xbb});ptr(counters+64);emit({0xf0,0x49,0xff,0x03});}
    emit({0xb0,0x01});jump("finish");
    labels["failed"]=code.size();emit({0x31,0xc0});
    labels["finish"]=code.size();emit({0x48,0x83,0xc4,0x68,0xc3});
    for(auto& item:fixups){int32_t relative=(int32_t)(labels.at(item.second)-item.first-4);std::memcpy(code.data()+item.first,&relative,4);}
    if(!WriteProcessMemory(process,(void*)memory,code.data(),code.size(),&done)||done!=code.size())return 0;
    DWORD old=0;if(!VirtualProtectEx(process,(void*)memory,4096,PAGE_EXECUTE_READ,&old))return 0;
    FlushInstructionCache(process,(void*)memory,code.size());
    BYTE jumpPatch[sizeof(landscape)]={0xff,0x25,0,0,0,0};std::memcpy(jumpPatch+6,&memory,8);for(size_t i=14;i<sizeof(jumpPatch);i++)jumpPatch[i]=0x90;
    if(diagnostic && !write(process,base+0x039d8f10,jumpPatch,sizeof(jumpPatch)))return 0;
    BYTE callPatch[5]={0xe8};int32_t relative=(int32_t)(lookupStub-(base+0x031f0b76+5));std::memcpy(callPatch+1,&relative,4);
    if(!write(process,base+0x031f0b76,callPatch,5))return 0;
    return counters;
}
static void observeTerrainProbe(HANDLE process,uintptr_t base,uintptr_t counters){
    uintptr_t cvar=0;int32_t enabled=-1;
    if(read(process,base+0x0dbc9550,cvar))read(process,cvar+4,enabled);
    std::printf("Terrain probe: Landscape CVar=%d\n",enabled);std::fflush(stdout);
    for(int i=0;i<12;i++){
        if(WaitForSingleObject(process,5000)!=WAIT_TIMEOUT)break;
        TerrainProbeCounters values{};if(!read(process,counters,values))break;
        BYTE registered=0;int32_t materials=-1;
        if(values.lastProxy){read(process,values.lastProxy+0x289,registered);read(process,values.lastProxy+0x510,materials);}
        std::printf("Terrain probe: visits=%llu converter_lookups=%llu converter_found=%llu registered=%u materials=%d\n",values.visits,values.lookups,values.found,registered,materials);std::fflush(stdout);
        std::printf("Mesh probe: init_calls=%llu nanite=%llu existing_RT_proxy=%llu missing_RT_proxy=%llu\n",values.meshInits,values.naniteInits,values.naniteHasProxy,values.naniteMissingProxy);std::fflush(stdout);
        std::printf("Terrain fallback: successful_shader_lookups=%llu\n",values.fallbacks);std::fflush(stdout);
        std::printf("Lookup identity: VF_RVA=%llx type_RVA=%llx permutation=%llu\n",values.lastVF-base,values.lastType-base,values.lastPermutation);std::fflush(stdout);
    }
}
