#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <tlhelp32.h>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <vector>
#include <cwchar>

// Read-only telemetry for the executable/PDB guarded by build-manifest.json.
// Active counts are native asynchronous GPU readbacks, not traversal hit counts.
template<class T> static bool read(HANDLE p,uintptr_t a,T& v){SIZE_T n=0;return ReadProcessMemory(p,(void*)a,&v,sizeof(v),&n)&&n==sizeof(v);}
struct Array {uintptr_t data;int32_t count,capacity;};
static bool valid(const Array& a,int32_t maximum){return a.count>=0&&a.count<=maximum&&a.capacity>=a.count&&(!a.count||a.data);}
template<class T> static T at(const BYTE* data,size_t offset){T value{};std::memcpy(&value,data+offset,sizeof(value));return value;}
struct Row {int layer,view;uint32_t gpu,cpu,slots,active,blas;int descriptors;};
int wmain(int argc,wchar_t** argv){
    if(argc!=4){std::fputs("TLASObserver <PID> <seconds> <output.csv>\n",stderr);return 2;}
    DWORD pid=wcstoul(argv[1],nullptr,10);unsigned seconds=wcstoul(argv[2],nullptr,10);
    HANDLE process=OpenProcess(PROCESS_VM_READ|PROCESS_QUERY_LIMITED_INFORMATION|SYNCHRONIZE,FALSE,pid);
    if(!process)return 3;
    HANDLE snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPMODULE|TH32CS_SNAPMODULE32,pid);
    MODULEENTRY32W module{};module.dwSize=sizeof(module);uintptr_t base=0;
    if(snapshot!=INVALID_HANDLE_VALUE){if(Module32FirstW(snapshot,&module))base=(uintptr_t)module.modBaseAddr;CloseHandle(snapshot);}
    IMAGE_DOS_HEADER dos{};IMAGE_NT_HEADERS64 nt{};
    if(!base||!read(process,base,dos)||!read(process,base+dos.e_lfanew,nt)||nt.OptionalHeader.SizeOfImage!=0xec04000){CloseHandle(process);return 4;}
    FILE* out=nullptr;if(_wfopen_s(&out,argv[3],L"wb")){CloseHandle(process);return 5;}
    std::fputs("elapsed_ms,render_frame,gpu_scene_frame,world_primitives,world_gpu_instances,world_gpu_allocator_span,layer,view,rt_native_gpu,rt_native_cpu,tlas_build_slots,gpu_active_instances,geometry_descriptors,distinct_blas\n",out);
    const ULONGLONG start=GetTickCount64();uint32_t lastFrame=UINT32_MAX;uint64_t sampled=0,missed=0;
    while(GetTickCount64()-start<seconds*1000ULL&&WaitForSingleObject(process,1)==WAIT_TIMEOUT){
        uint32_t frame=0,after=0,gpuFrame=0;uintptr_t world=0,scene=0,sceneWorld=0;BYTE initialized=0;
        if(!read(process,base+0x0d646428,frame)||frame==lastFrame||!read(process,base+0x0dc38808,world)||!world||
           !read(process,world+592,scene)||!scene||!read(process,scene+16,sceneWorld)||sceneWorld!=world)continue;
        const uintptr_t rt=scene+14944,gpuScene=scene+13904;
        int32_t primitives=0,gpuInstances=0,gpuSpan=0;
        if(!read(process,rt+259,initialized)||!initialized||!read(process,scene+10768+8,primitives)||
           !read(process,gpuScene+632,gpuInstances)||!read(process,gpuScene+636,gpuSpan)||!read(process,gpuScene+956,gpuFrame))continue;
        Array layers{};if(!read(process,rt+32,layers)||!valid(layers,3)||layers.count!=3)continue;
        std::vector<Row> rows;bool usable=false,complete=true;
        for(int layer=0;layer<layers.count;layer++){
            uintptr_t p=layers.data+112*layer;Array views{},instances{};
            if(!read(process,p+88,views)||!valid(views,16)||!read(process,p+32,instances)||!valid(instances,10000000)){complete=false;break;}
            for(int view=0;view<views.count;view++){
                BYTE bytes[392]{};SIZE_T got=0;
                if(!ReadProcessMemory(process,(void*)(views.data+392*view),bytes,sizeof(bytes),&got)||got!=sizeof(bytes)){complete=false;break;}
                Row r{layer,view,at<uint32_t>(bytes,96),at<uint32_t>(bytes,100),at<uint32_t>(bytes,388),at<uint32_t>(bytes,384),at<uint32_t>(bytes,184),instances.count};
                // Reject snapshots taken during builder reset/initialization.
                if(r.gpu+r.cpu!=r.slots){complete=false;break;}
                if(layer==0&&r.slots>0)usable=true;
                rows.push_back(r);
            }
            if(!complete)break;
        }
        if(!complete||!usable||!read(process,base+0x0d646428,after)||after!=frame||!read(process,rt+259,initialized)||!initialized)continue;
        if(lastFrame!=UINT32_MAX&&frame>lastFrame+1)missed+=frame-lastFrame-1;
        lastFrame=frame;sampled++;
        for(const auto& r:rows)std::fprintf(out,"%llu,%u,%u,%d,%d,%d,%d,%d,%u,%u,%u,%u,%d,%u\n",GetTickCount64()-start,frame,gpuFrame,primitives,gpuInstances,gpuSpan,r.layer,r.view,r.gpu,r.cpu,r.slots,r.active,r.descriptors,r.blas);
        if(sampled%60==0)std::fflush(out);
    }
    std::fclose(out);CloseHandle(process);
    std::printf("Sampled %llu render frames; %llu intervening frames not captured. GPU active counts have native readback latency.\n",sampled,missed);
    return sampled?0:6;
}
