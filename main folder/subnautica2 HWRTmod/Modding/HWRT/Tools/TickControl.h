#include <map>
// Executes UE console commands on the game thread, preserving the native tick ABI.
// F8 disables HWRT, F9 enables it. Automated tests exercise both transitions.
using TimedCommands=std::vector<std::pair<uint32_t,std::wstring>>;
static bool installTickControl(HANDLE process,uintptr_t base,DWORD pid,bool automated,bool capture,const TimedCommands& commands,uintptr_t& tickCounter,uintptr_t hiddenProbe=0){
    constexpr uintptr_t Tick=0x046a40a0,ConsoleInput=0x01384500,ConsoleSingleton=0x0d93b478,GetLog=0x014fe550;
    const BYTE expected[]={0x4c,0x8b,0xdc,0x55,0x49,0x8d,0xab,0x68,0xfe,0xff,0xff,0x48,0x81,0xec,0x90,0x02,0,0};
    BYTE original[sizeof(expected)]{};SIZE_T done=0;
    if(!ReadProcessMemory(process,(void*)(base+Tick),original,sizeof(original),&done)||done!=sizeof(original)||std::memcmp(original,expected,sizeof(original)))return false;
    uintptr_t remote=(uintptr_t)VirtualAllocEx(process,nullptr,65536,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    if(!remote)return false;
    uintptr_t off=remote+4096,on=remote+4352,counter=remote+4608,diagnostic=remote+4864;
    tickCounter=counter;
    std::vector<uintptr_t> commandAddresses;uintptr_t commandData=remote+5120;
    for(const auto& entry:commands){
        SIZE_T bytes=(entry.second.size()+1)*sizeof(wchar_t);
        if(commandData+bytes>remote+65536||!WriteProcessMemory(process,(void*)commandData,entry.second.c_str(),bytes,&done)||done!=bytes)return false;
        commandAddresses.push_back(commandData);commandData+=bytes;
    }
    const wchar_t offText[]=L"r.RayTracing.Enable 0",onText[]=L"r.RayTracing.Enable 1";
    if(!WriteProcessMemory(process,(void*)off,offText,sizeof(offText),&done)||!WriteProcessMemory(process,(void*)on,onText,sizeof(onText),&done))return false;
    const wchar_t diagnosticText[]=L"D3D12.DumpRayTracingGeometries";
    if(!WriteProcessMemory(process,(void*)diagnostic,diagnosticText,sizeof(diagnosticText),&done))return false;
    std::vector<BYTE> code;std::map<std::string,size_t> labels;std::vector<std::pair<size_t,std::string>> fixups;
    auto emit=[&](std::initializer_list<BYTE> data){code.insert(code.end(),data);};
    auto imm=[&](uintptr_t value){auto p=(BYTE*)&value;code.insert(code.end(),p,p+8);};
    auto u32=[&](DWORD value){auto p=(BYTE*)&value;code.insert(code.end(),p,p+4);};
    auto branch=[&](BYTE condition,const char* label){emit({0x0f,condition});fixups.push_back({code.size(),label});u32(0);};
    auto jump=[&](const char* label){emit({0xe9});fixups.push_back({code.size(),label});u32(0);};
    auto call=[&](uintptr_t address){emit({0x48,0xb8});imm(address);emit({0xff,0xd0});};
    auto import=[&](uintptr_t address){emit({0x48,0xb8});imm(address);emit({0xff,0x10});};
    emit({0x48,0x83,0xec,0x78});
    emit({0x48,0x89,0x4c,0x24,0x20,0x48,0x89,0x54,0x24,0x28,0x4c,0x89,0x44,0x24,0x30,0x4c,0x89,0x4c,0x24,0x38});
    emit({0xf3,0x0f,0x7f,0x4c,0x24,0x40});
    if(!commands.empty()){
        emit({0x49,0xba});imm(counter);emit({0x41,0xff,0x02});
        for(size_t i=0;i<commands.size();i++){
            emit({0x41,0x81,0x3a});u32(commands[i].first);std::string label="command"+std::to_string(i);branch(0x84,label.c_str());
        }
        jump("finish");
    }else if(automated){
        emit({0x49,0xba});imm(counter);emit({0x41,0xff,0x02,0x41,0x81,0x3a});u32(capture?1800:120);branch(0x84,"off");
        if(capture){emit({0x41,0x81,0x3a});u32(2100);branch(0x84,"screenshot");}
        emit({0x41,0x81,0x3a});u32(capture?2400:240);branch(0x84,"on");
        emit({0x41,0x81,0x3a});u32(capture?3360:360);branch(0x84,"diagnostic");
        if(capture){emit({0x41,0x81,0x3a});u32(3000);branch(0x84,"screenshot");}
        jump("finish");
    }else{
        import(base+0x0a0cb5b0);emit({0x48,0x89,0xc1,0x48,0x8d,0x54,0x24,0x60});import(base+0x0a0cb778);
        emit({0x81,0x7c,0x24,0x60});u32(pid);branch(0x85,"finish");
        emit({0xb9});u32(VK_F8);import(base+0x0a0cb660);emit({0x66,0xa9,0x01,0});branch(0x85,"off");
        emit({0xb9});u32(VK_F9);import(base+0x0a0cb660);emit({0x66,0xa9,0x01,0});branch(0x85,"on");jump("finish");
    }
    labels["off"]=code.size();emit({0x48,0xba});imm(off);jump("execute");
    labels["on"]=code.size();emit({0x48,0xba});imm(on);jump("execute");
    labels["diagnostic"]=code.size();emit({0x48,0xba});imm(diagnostic);
    labels["execute"]=code.size();emit({0x48,0x89,0x54,0x24,0x58});call(base+GetLog);emit({0x49,0x89,0xc0});
    emit({0x48,0xb8});imm(base+ConsoleSingleton);emit({0x48,0x8b,0x08,0x48,0x85,0xc9});branch(0x84,"finish");
    emit({0x48,0x8b,0x54,0x24,0x58,0x45,0x33,0xc9});call(base+ConsoleInput);
    jump("finish");
    labels["screenshot"]=code.size();emit({0x31,0xc9});call(base+0x04ecd330);
    jump("finish");
    for(size_t i=0;i<commands.size();i++){
        labels["command"+std::to_string(i)]=code.size();
        if(commands[i].second==L"@screenshot"){jump("screenshot");}
        else if(hiddenProbe&&(commands[i].second==L"@visibility-only-owner"||commands[i].second==L"@visibility-restore-owner")){
            // Diagnostic profile only. Same flag update + render-state rebuild
            // as the native SetOnlyOwnerSee setter, on the game thread.
            emit({0x49,0xba});imm(hiddenProbe);emit({0x49,0x8b,0x4a,0x20,0x48,0x85,0xc9});branch(0x84,"finish");
            if(commands[i].second==L"@visibility-only-owner")emit({0x80,0x89,0x8d,0x02,0,0,0x04});
            else emit({0x80,0xa1,0x8d,0x02,0,0,0xfb});
            call(base+0x04436670);
            emit({0x49,0xba});imm(hiddenProbe);emit({0x49,0xff,0x42,0x28});jump("finish");
        }
        else if(hiddenProbe&&(commands[i].second==L"@visibility-filter-off"||commands[i].second==L"@visibility-filter-on")){
            emit({0x49,0xba});imm(hiddenProbe);emit({0x49,0xc7,0x42,0x30});u32(commands[i].second==L"@visibility-filter-on"?1:0);jump("finish");
        }
        else{emit({0x48,0xba});imm(commandAddresses[i]);jump("execute");}
    }
    labels["finish"]=code.size();emit({0xf3,0x0f,0x6f,0x4c,0x24,0x40});
    emit({0x48,0x8b,0x4c,0x24,0x20,0x48,0x8b,0x54,0x24,0x28,0x4c,0x8b,0x44,0x24,0x30,0x4c,0x8b,0x4c,0x24,0x38,0x48,0x83,0xc4,0x78});
    code.insert(code.end(),original,original+sizeof(original));emit({0xff,0x25,0,0,0,0});imm(base+Tick+sizeof(original));
    for(auto& fixup:fixups){int32_t relative=(int32_t)(labels.at(fixup.second)-fixup.first-4);std::memcpy(code.data()+fixup.first,&relative,4);}
    if(code.size()>4096||!WriteProcessMemory(process,(void*)remote,code.data(),code.size(),&done)||done!=code.size())return false;
    DWORD old=0;if(!VirtualProtectEx(process,(void*)remote,4096,PAGE_EXECUTE_READ,&old))return false;FlushInstructionCache(process,(void*)remote,code.size());
    BYTE patch[sizeof(original)]={0xff,0x25,0,0,0,0};std::memcpy(patch+6,&remote,8);for(size_t i=14;i<sizeof(patch);i++)patch[i]=0x90;
    return write(process,base+Tick,patch,sizeof(patch));
}
