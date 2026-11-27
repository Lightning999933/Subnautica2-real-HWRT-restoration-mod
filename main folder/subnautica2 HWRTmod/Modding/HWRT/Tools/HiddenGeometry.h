// Per-view logical visibility, before RT instance gathering. Does not consult
// raster occlusion, the camera frustum or previous-frame render timestamps.
static bool installHiddenGeometryFilter(HANDLE process,uintptr_t base,bool diagnostic,uintptr_t& state){
    constexpr uintptr_t Cull=0x03232cb0,IsShown=0x04bb8e80;
    constexpr uint32_t Proxies=0x2a38,ViewCulling=0x2238;
    const BYTE original[]={0x48,0x8b,0x82,0xc8,0x2a,0,0,0x4d,0x63,0xc0,0x41,0x0f,0xb6,0x04,0,0xa8,0x01,0x75,0x13,0xa8,0x02,0x75,0x0f,0x80,0x79,0x56,0,0x75,0x06,0xc0,0xe8,0x06,0x24,0x01,0xc3,0x32,0xc0,0xc3,0xb0,0x01,0xc3};
    const BYTE shownExpected[]={0x48,0x89,0x5c,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0xf6,0x41,0x4b,0x10};
    BYTE actual[sizeof(original)]{},shownActual[sizeof(shownExpected)]{};SIZE_T got=0;
    if(!ReadProcessMemory(process,(void*)(base+Cull),actual,sizeof(actual),&got)||got!=sizeof(actual)||std::memcmp(actual,original,sizeof(actual))||
       !ReadProcessMemory(process,(void*)(base+IsShown),shownActual,sizeof(shownActual),&got)||got!=sizeof(shownActual)||std::memcmp(shownActual,shownExpected,sizeof(shownActual)))return false;
    uintptr_t memory=(uintptr_t)VirtualAllocEx(process,nullptr,diagnostic?8192+65536*8:4096,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    if(!memory)return false;
    state=diagnostic?memory+4096:0;
    if(diagnostic){uint64_t enabled=1;if(!WriteProcessMemory(process,(void*)(state+48),&enabled,8,&got))return false;}
    std::vector<BYTE> code(original,original+sizeof(original));code.resize(64,0xcc);
    const uintptr_t stub=memory+code.size();
    std::map<std::string,size_t> labels;std::vector<std::pair<size_t,std::string>> branches;
    auto emit=[&](std::initializer_list<BYTE> b){code.insert(code.end(),b);};
    auto ptr=[&](uintptr_t v){auto p=(BYTE*)&v;code.insert(code.end(),p,p+8);};
    auto u32=[&](uint32_t v){auto p=(BYTE*)&v;code.insert(code.end(),p,p+4);};
    auto jump=[&](BYTE condition,const char* label){emit({0x0f,condition});branches.push_back({code.size(),label});u32(0);};
    auto always=[&](const char* label){emit({0xe9});branches.push_back({code.size(),label});u32(0);};
    auto call=[&](uintptr_t target){emit({0x48,0xb8});ptr(target);emit({0xff,0xd0});};
    emit({0x48,0x83,0xec,0x48,0x48,0x89,0x4c,0x24,0x20,0x48,0x89,0x54,0x24,0x28,0x4c,0x89,0x44,0x24,0x30});
    call(memory); // Preserve all original unsupported/excluded/far-field rules.
    emit({0x84,0xc0});jump(0x85,"finish");
    emit({0x48,0x8b,0x44,0x24,0x28,0x48,0x8b,0x80});u32(Proxies);
    emit({0x4c,0x63,0x44,0x24,0x30,0x4a,0x8b,0x0c,0xc0,0x48,0x89,0x4c,0x24,0x38});
    emit({0x48,0x8b,0x54,0x24,0x20,0x48,0x81,0xea});u32(ViewCulling);
    call(base+IsShown);
    emit({0x34,0x01}); // Cull exactly when the native view predicate says hidden.
    if(diagnostic){
        emit({0x44,0x0f,0xb6,0xc8,0x49,0xba});ptr(state);
        // Diagnostic selection uses the actual camera, so a distant similarly
        // named component cannot become the visibility regression target.
        emit({0x4c,0x8b,0x5c,0x24,0x20});
        for(BYTE part=0;part<3;part++)emit({0x41,0x0f,0x10,0x43,(BYTE)(0x18+part*16),0x41,0x0f,0x11,0x42,(BYTE)(0x40+part*16)});
        emit({0xf0,0x49,0xff,0x02,0x45,0x85,0xc9});jump(0x84,"countSelection");
        emit({0xf0,0x49,0xff,0x42,0x08});
        labels["countSelection"]=code.size();
        emit({0x4c,0x8b,0x5c,0x24,0x38,0x49,0x8b,0x83,0x30,0x02,0,0,0x49,0x3b,0x42,0x20});jump(0x85,"sample");
        emit({0x45,0x85,0xc9});jump(0x85,"selectedHidden");
        emit({0xf0,0x49,0xff,0x42,0x10});always("sample");
        labels["selectedHidden"]=code.size();emit({0xf0,0x49,0xff,0x42,0x18});
        labels["sample"]=code.size();
        emit({0x4c,0x89,0xd8,0x48,0xc1,0xe8,0x04,0x25,0xff,0xff,0,0,0x4d,0x09,0xcb,0x49,0xba});ptr(state+4096);
        emit({0x4d,0x89,0x1c,0xc2,0x49,0xba});ptr(state);
        emit({0x49,0x83,0x7a,0x30,0});jump(0x85,"filterEnabled");
        emit({0x45,0x33,0xc9});
        labels["filterEnabled"]=code.size();emit({0x45,0x85,0xc9});jump(0x84,"diagnosticResult");
        emit({0xf0,0x49,0xff,0x42,0x38});
        labels["diagnosticResult"]=code.size();emit({0x44,0x89,0xc8});
    }
    labels["finish"]=code.size();emit({0x48,0x83,0xc4,0x48,0xc3});
    for(const auto& branch:branches){int32_t delta=(int32_t)(labels.at(branch.second)-branch.first-4);std::memcpy(code.data()+branch.first,&delta,4);}
    DWORD old=0;if(code.size()>4096||!WriteProcessMemory(process,(void*)memory,code.data(),code.size(),&got)||got!=code.size()||!VirtualProtectEx(process,(void*)memory,4096,PAGE_EXECUTE_READ,&old))return false;
    FlushInstructionCache(process,(void*)memory,code.size());
    BYTE patch[15]={0xff,0x25,0,0,0,0};std::memcpy(patch+6,&stub,8);patch[14]=0x90;
    return write(process,base+Cull,patch,sizeof(patch));
}
static std::string hiddenComponentPath(HANDLE process,uintptr_t base,uintptr_t component){
    std::string path=shadowObjectName(process,base,component);uintptr_t outer=0;
    for(int i=0;i<12&&read(process,component+0x20,outer)&&outer;i++){
        path=shadowObjectName(process,base,outer)+"."+path;component=outer;
    }
    return path;
}
static void observeHiddenGeometry(HANDLE process,uintptr_t base,uintptr_t state,uintptr_t ticks){
    std::vector<uintptr_t> slots(65536);std::set<uintptr_t> named;uintptr_t selected=0;
    std::puts("VISIBILITY,tick,calls,logically_hidden,selected_visible,selected_hidden,actions,enabled,excluded");
    for(int i=0;i<600;i++){
        if(WaitForSingleObject(process,500)!=WAIT_TIMEOUT)break;
        SIZE_T got=0;uint64_t data[14]{};uint32_t tick=0;
        if(!ReadProcessMemory(process,(void*)state,data,sizeof(data),&got)||!read(process,ticks,tick))break;
        double camera[6]{};std::memcpy(camera,data+8,sizeof(camera));
        uintptr_t candidate=0;std::string candidatePath;double bestDistanceSq=10000.0*10000.0;
        if(ReadProcessMemory(process,(void*)(state+4096),slots.data(),slots.size()*8,&got)){
            for(uintptr_t tagged:slots)if(tagged){
                uintptr_t proxy=tagged&~uintptr_t(1),component=0;
                if(!read(process,proxy+0x230,component)||!component)continue;
                if((tagged&1)&&named.size()<100&&named.insert(component).second){
                    const std::string path=hiddenComponentPath(process,base,component);
                    if(path.find("/Game/")==0)std::printf("HIDDEN_COMPONENT,%s\n",path.c_str());
                }
                if(!selected&&tick>300&&!(tagged&1)){
                    std::string path=hiddenComponentPath(process,base,component);
                    BYTE flags=0;uintptr_t componentClass=0;double center[3]{};
                    if(path.find("/Game/")==0&&path.find("BaseModule")==std::string::npos&&
                       (path.find("Cicada")!=std::string::npos||path.find("CICADA")!=std::string::npos||path.find("Wreck")!=std::string::npos)&&
                       read(process,component+0x10,componentClass)&&shadowObjectName(process,base,componentClass).find("StaticMeshComponent")!=std::string::npos&&
                       read(process,component+0x28d,flags)&&!(flags&4)&&ReadProcessMemory(process,(void*)(proxy+352),center,sizeof(center),&got)){
                        double distanceSq=0,dot=0;
                        for(int axis=0;axis<3;axis++){double delta=center[axis]-camera[axis];distanceSq+=delta*delta;dot+=delta*camera[axis+3];}
                        if(distanceSq<bestDistanceSq&&dot>0&&dot*dot>distanceSq*0.36){candidate=component;candidatePath=path;bestDistanceSq=distanceSq;}
                    }
                }
            }
        }
        if(candidate){selected=candidate;if(!WriteProcessMemory(process,(void*)(state+32),&selected,8,&got))return;std::printf("VISIBILITY_SELECTED,%s,distance_sq=%.1f\n",candidatePath.c_str(),bestDistanceSq);}
        std::printf("VISIBILITY,%u,%llu,%llu,%llu,%llu,%llu,%llu,%llu\n",tick,data[0],data[1],data[2],data[3],data[5],data[6],data[7]);std::fflush(stdout);
    }
}
