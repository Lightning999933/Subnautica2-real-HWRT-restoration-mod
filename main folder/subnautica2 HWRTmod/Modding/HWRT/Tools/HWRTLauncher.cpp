#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdio>
#include <cstdint>
#include <vector>
#include <string>
#include <cstring>

// Offsets verified with this game's matching PDB and PE disassembly.
constexpr uintptr_t VerifyRva=0x04c6f010, FogTypeRva=0x0db8ce30;
constexpr uint64_t FogTypeHash=0x1aede93ffbcff44f;
static void fail(const char* message){std::fprintf(stderr,"HWRT launcher: %s (Win32 %lu)\n",message,GetLastError());}
template<class T> bool read(HANDLE p,uintptr_t address,T& value){SIZE_T got=0;return ReadProcessMemory(p,(void*)address,&value,sizeof(value),&got)&&got==sizeof(value);}
#include "MetadataSnapshot.h"
static bool write(HANDLE p,uintptr_t address,const void* data,SIZE_T size){
    DWORD old=0,unused=0;SIZE_T done=0;
    if(!VirtualProtectEx(p,(void*)address,size,PAGE_EXECUTE_READWRITE,&old))return false;
    bool ok=WriteProcessMemory(p,(void*)address,data,size,&done)&&done==size;
    VirtualProtectEx(p,(void*)address,size,old,&unused);FlushInstructionCache(p,(void*)address,size);return ok;
}
#include "TickControl.h"
#include "PerformanceProbe.h"
#include "TerrainProbe.h"
#include <set>
#include "ShadowProbe.h"
#include "WreckShadowFix.h"
#include "HiddenGeometry.h"
static bool restoreMeshProxies(HANDLE process,uintptr_t base,uintptr_t counters=0){
    constexpr uintptr_t InitResourcesRva=0x04da0f60,InitProxyRva=0x04da2a20;
    const BYTE expected[]={0x48,0x89,0x5c,0x24,0x10,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57};
    BYTE original[16]{};SIZE_T got=0;
    if(!ReadProcessMemory(process,(void*)(base+InitResourcesRva),original,16,&got)||got!=16||std::memcmp(original,expected,16))return false;
    std::vector<BYTE> code;
    if(counters)appendMeshInventory(code,counters);
    auto emit=[&](std::initializer_list<BYTE> bytes){code.insert(code.end(),bytes);};
    auto imm64=[&](uintptr_t value){auto p=(BYTE*)&value;code.insert(code.end(),p,p+8);};
    std::vector<size_t> jumps;
    auto skip=[&](BYTE opcode){emit({opcode,0});jumps.push_back(code.size()-1);};
    emit({0x4d,0x85,0xc0});skip(0x74); // owner exists
    emit({0x41,0xf6,0x80,0xe8,0x01,0,0,0x40});skip(0x74); // UStaticMesh::bSupportRayTracing
    emit({0x48,0x83,0x79,0x48,0});skip(0x75); // preserve existing proxy
    emit({0x83,0x79,0x08,0});skip(0x7e); // need render LODs
    emit({0x48,0x83,0xec,0x48,0x48,0x89,0x4c,0x24,0x20,0x48,0x89,0x54,0x24,0x28,0x4c,0x89,0x44,0x24,0x30});
    emit({0x48,0xb8});imm64(base+InitProxyRva);emit({0xff,0xd0});
    emit({0x48,0x8b,0x4c,0x24,0x20,0x48,0x8b,0x54,0x24,0x28,0x4c,0x8b,0x44,0x24,0x30,0x48,0x83,0xc4,0x48});
    for(size_t jump:jumps){size_t distance=code.size()-jump-1;if(distance>127)return false;code[jump]=(BYTE)distance;}
    code.insert(code.end(),original,original+16);
    emit({0xff,0x25,0,0,0,0});imm64(base+InitResourcesRva+16);
    void* remote=VirtualAllocEx(process,nullptr,4096,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    DWORD protection=0;
    if(!remote||!WriteProcessMemory(process,remote,code.data(),code.size(),&got)||got!=code.size()||!VirtualProtectEx(process,remote,4096,PAGE_EXECUTE_READ,&protection))return false;
    FlushInstructionCache(process,remote,code.size());
    BYTE patch[16]={0xff,0x25,0,0,0,0};uintptr_t destination=(uintptr_t)remote;std::memcpy(patch+6,&destination,8);patch[14]=patch[15]=0x90;
    return write(process,base+InitResourcesRva,patch,16);
}
int wmain(int argc,wchar_t** argv){
    if(argc<2){std::puts("HWRTLauncher <game executable> [game arguments]");return 2;}
    bool fullPipeline=false;for(int i=2;i<argc;i++)if(_wcsicmp(argv[i],L"-HWRTFullPipeline")==0)fullPipeline=true;
    bool shadowMaterialProbe=false;for(int i=2;i<argc;i++)if(_wcsicmp(argv[i],L"-HWRTShadowMaterialProbe")==0)shadowMaterialProbe=true;
    bool autoToggle=false;for(int i=2;i<argc;i++)if(_wcsicmp(argv[i],L"-HWRTAutoToggle")==0)autoToggle=true;
    bool terrainProbe=false;for(int i=2;i<argc;i++)if(_wcsicmp(argv[i],L"-HWRTTerrainProbe")==0)terrainProbe=true;
    bool capture=false;for(int i=2;i<argc;i++)if(_wcsicmp(argv[i],L"-HWRTCapture")==0)capture=true;
    bool hiddenDiagnostic=false;for(int i=2;i<argc;i++)if(_wcsicmp(argv[i],L"-HWRTHiddenGeometryProbe")==0)hiddenDiagnostic=true;
    bool keepHiddenGeometry=false;for(int i=2;i<argc;i++)if(_wcsicmp(argv[i],L"-HWRTKeepHiddenGeometry")==0)keepHiddenGeometry=true;
    bool performance=false;TimedCommands commands;
    for(int i=2;i<argc;i++){
        if(_wcsicmp(argv[i],L"-HWRTObservePerformance")==0)performance=true;
        if(wcsncmp(argv[i],L"-HWRTCommandFile=",17)==0 && !loadTimedCommands(argv[i]+17,commands)){fail("Cannot read timed command file");return 2;}
    }
    std::wstring command=L"\""+std::wstring(argv[1])+L"\"";
    for(int i=2;i<argc;i++)command+=L" \""+std::wstring(argv[i])+L"\"";
    std::vector<wchar_t> buffer(command.begin(),command.end());buffer.push_back(0);
    STARTUPINFOW si{sizeof(si)};PROCESS_INFORMATION pi{};
    std::wstring directory=argv[1];directory=directory.substr(0,directory.find_last_of(L"\\/"));
    if(!CreateProcessW(argv[1],buffer.data(),nullptr,nullptr,FALSE,DEBUG_ONLY_THIS_PROCESS,nullptr,directory.c_str(),&si,&pi)){fail("Cannot start game");return 3;}
    DebugSetProcessKillOnExit(TRUE);
    uintptr_t base=0,terrainCounters=0,tickCounter=0,shadowSlots=0,hiddenState=0;BYTE saved=0;bool patched=false;DWORD result=4;
    for(;;){
        DEBUG_EVENT event{};
        if(!WaitForDebugEvent(&event,60000)){fail("Timed out before shader startup");break;}
        DWORD status=DBG_CONTINUE;bool detach=false;
        if(event.dwDebugEventCode==CREATE_PROCESS_DEBUG_EVENT){
            base=(uintptr_t)event.u.CreateProcessInfo.lpBaseOfImage;
            IMAGE_DOS_HEADER dos{};IMAGE_NT_HEADERS64 nt{};
            if(!read(pi.hProcess,base,dos)||!read(pi.hProcess,base+dos.e_lfanew,nt)||nt.OptionalHeader.SizeOfImage!=0xec04000){fail("Unsupported game build");break;}
            if(!read(pi.hProcess,base+VerifyRva,saved)){fail("Cannot read shader startup");break;}
            BYTE trap=0xcc;
            if(!write(pi.hProcess,base+VerifyRva,&trap,1)){fail("Cannot set startup breakpoint");break;}
            if(event.u.CreateProcessInfo.hFile)CloseHandle(event.u.CreateProcessInfo.hFile);
        }else if(event.dwDebugEventCode==LOAD_DLL_DEBUG_EVENT){
            if(event.u.LoadDll.hFile)CloseHandle(event.u.LoadDll.hFile);
        }else if(event.dwDebugEventCode==EXCEPTION_DEBUG_EVENT){
            auto& ex=event.u.Exception.ExceptionRecord;
            if(ex.ExceptionCode==EXCEPTION_BREAKPOINT && (uintptr_t)ex.ExceptionAddress==base+VerifyRva){
                uint64_t namehash=0;uintptr_t original=0;
                for(int i=2;i<argc;i++)if(wcsncmp(argv[i],L"-HWRTMetadata=",14)==0){if(!dumpUniformMetadata(pi.hProcess,base,argv[i]+14)){fail("Metadata snapshot failed");break;}}
                if(!read(pi.hProcess,base+FogTypeRva+0x28,namehash)||namehash!=FogTypeHash||!read(pi.hProcess,base+FogTypeRva+0x68,original)||original<base||original>=base+0xec04000){fail("Fog shader registration does not match supported build");break;}
                // Reject only FRaytracedShadowsVolume permutations; forward every other
                // permutation to the game's original predicate. No global validation bypass.
                BYTE stub[]={0xf7,0x41,0x04,0x40,0,0,0,0x75,0x0c,0x48,0xb8,0,0,0,0,0,0,0,0,0xff,0xe0,0x31,0xc0,0xc3};
                std::memcpy(stub+11,&original,8);
                void* memory=VirtualAllocEx(pi.hProcess,nullptr,4096,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
                if(!memory){fail("Cannot allocate fog feature gate");break;}
                SIZE_T done=0;DWORD old=0;
                if(!WriteProcessMemory(pi.hProcess,memory,stub,sizeof(stub),&done)||done!=sizeof(stub)||!VirtualProtectEx(pi.hProcess,memory,4096,PAGE_EXECUTE_READ,&old)){fail("Cannot install fog feature gate");break;}
                FlushInstructionCache(pi.hProcess,memory,sizeof(stub));
                uintptr_t callback=(uintptr_t)memory;
                // The cooked game has no material hit shaders. Expose only native
                // inline DXR support so the renderer does not create full RTPSOs.
                BYTE noPipeline=0;
                if(!fullPipeline && !write(pi.hProcess,base+0x0dba8640+0x174+1,&noPipeline,1)){fail("Cannot select inline-only DXR support");break;}
                if(!fullPipeline){
                    BYTE mask[20]{};
                    if(!write(pi.hProcess,base+0x0dbbc1d8,mask,sizeof(mask))){fail("Cannot select inline-only shader platform support");break;}
                }
                uint32_t platformFlags=0;
                if(read(pi.hProcess,base+0x0dba3ec0+49*64+0x34,platformFlags))std::printf("SM6 static binding layout support=%u\n",platformFlags>>30);
                if(!(terrainCounters=installTerrainProbe(pi.hProcess,base,terrainProbe))){fail("Cannot install guarded terrain converter fallback");break;}
                if(!restoreMeshProxies(pi.hProcess,base,terrainProbe?terrainCounters:0)){fail("Cannot restore missing mesh RT proxies for this build");break;}
                if(shadowMaterialProbe){
                    if(!(shadowSlots=installShadowMaterialProbe(pi.hProcess,base))){fail("Shadow material diagnostic guard failed");break;}
                    std::puts("Diagnostic: all FMaterialResource RT shadow eligibility enabled");
                }else if(!installWreckShadowFix(pi.hProcess,base)){fail("Cannot restore targeted wreck material RT shadows");break;}
                if(!keepHiddenGeometry&&!installHiddenGeometryFilter(pi.hProcess,base,hiddenDiagnostic,hiddenState)){fail("Cannot install per-view hidden geometry filter");break;}
                if(!installTickControl(pi.hProcess,base,pi.dwProcessId,autoToggle,capture,commands,tickCounter,hiddenState)){fail("Cannot install game-thread RT controls");break;}
                if(!write(pi.hProcess,base+FogTypeRva+0x68,&callback,sizeof(callback))||!write(pi.hProcess,base+VerifyRva,&saved,1)){fail("Cannot activate fog feature gate");break;}
                HANDLE thread=OpenThread(THREAD_GET_CONTEXT|THREAD_SET_CONTEXT,FALSE,event.dwThreadId);
                CONTEXT context{};context.ContextFlags=CONTEXT_CONTROL;
                if(!thread||!GetThreadContext(thread,&context)){fail("Cannot resume shader startup");break;}
                context.Rip=base+VerifyRva;
                if(!SetThreadContext(thread,&context)){CloseHandle(thread);fail("Cannot restore startup instruction");break;}
                CloseHandle(thread);patched=true;detach=true;result=0;
                std::printf("Applied native render-LOD proxy restoration, Landscape converter fallback and fog RT feature gate. Global shader validation remains enabled. Game PID=%lu\n",pi.dwProcessId);
            }else if(ex.ExceptionCode!=EXCEPTION_BREAKPOINT){status=DBG_EXCEPTION_NOT_HANDLED;}
        }else if(event.dwDebugEventCode==EXIT_PROCESS_DEBUG_EVENT){
            std::fprintf(stderr,"Game exited before feature gate: %lu\n",event.u.ExitProcess.dwExitCode);result=5;break;
        }
        if(!ContinueDebugEvent(event.dwProcessId,event.dwThreadId,status)){fail("Cannot continue game");break;}
        if(detach){
            DebugSetProcessKillOnExit(FALSE);
            if(!DebugActiveProcessStop(pi.dwProcessId)){fail("Cannot detach launcher debugger");result=6;}
            break;
        }
    }
    if(!patched)TerminateProcess(pi.hProcess,7);
    if(patched && terrainProbe)observeTerrainProbe(pi.hProcess,base,terrainCounters);
    if(patched && shadowSlots)observeShadowMaterialProbe(pi.hProcess,base,shadowSlots);
    if(patched && hiddenState)observeHiddenGeometry(pi.hProcess,base,hiddenState,tickCounter);
    if(patched && performance)observePerformance(pi.hProcess,base,tickCounter);
    CloseHandle(pi.hThread);CloseHandle(pi.hProcess);return result;
}
