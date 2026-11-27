#include <set>
static std::string remoteString(HANDLE process,uintptr_t pointer){
    if(!pointer)return {};
    wchar_t text[1024]{};SIZE_T got=0;
    if(!ReadProcessMemory(process,(void*)pointer,text,sizeof(text)-2,&got))return {};
    text[1023]=0;int bytes=WideCharToMultiByte(CP_UTF8,0,text,-1,nullptr,0,nullptr,nullptr);
    if(bytes<=1)return {};std::string result(bytes,0);WideCharToMultiByte(CP_UTF8,0,text,-1,&result[0],bytes,nullptr,nullptr);result.pop_back();return result;
}
static void jsonString(FILE* out,const std::string& text){
    std::fputc('"',out);for(unsigned char c:text){if(c=='"'||c=='\\')std::fputc('\\',out);if(c<32)std::fprintf(out,"\\u%04x",c);else std::fputc(c,out);}std::fputc('"',out);
}
static bool dumpUniformMetadata(HANDLE process,uintptr_t base,const wchar_t* filename){
    FILE* out=nullptr;if(_wfopen_s(&out,filename,L"wb"))return false;
    uintptr_t node=0;if(!read(process,base+0x0dbc44c8,node)){std::fclose(out);return false;}
    std::vector<uintptr_t> queue;std::set<uintptr_t> visited;
    for(int n=0;node&&n<4096;n++){
        uintptr_t meta=0,next=0;if(!read(process,node+16,meta)||!read(process,node,next))break;
        if(meta)queue.push_back(meta);if(next==node)break;node=next;
    }
    std::fputs("[",out);bool first=true;
    for(size_t i=0;i<queue.size();i++){
        uintptr_t meta=queue[i];if(!visited.insert(meta).second)continue;
        BYTE head[128]{};SIZE_T got=0;if(!ReadProcessMemory(process,(void*)meta,head,sizeof(head),&got)||got!=sizeof(head))continue;
        auto pointer=[&](size_t offset){uintptr_t value=0;std::memcpy(&value,head+offset,8);return value;};
        auto u32=[&](size_t offset){uint32_t value=0;std::memcpy(&value,head+offset,4);return value;};
        if(!first)std::fputc(',',out);first=false;
        std::fprintf(out,"{\"id\":%llu,\"size\":%u,\"use_case\":%u,\"binding_flags\":%u,\"usage_flags\":%u,\"struct_hash\":%u,",(unsigned long long)meta,u32(0x3c),head[0x40],head[0x41],head[0x42],u32(0x78));
        std::fputs("\"type\":",out);jsonString(out,remoteString(process,pointer(0x10)));
        std::fputs(",\"layout_name\":",out);jsonString(out,remoteString(process,pointer(8)));
        std::fputs(",\"shader_variable\":",out);jsonString(out,remoteString(process,pointer(0x18)));
        std::fputs(",\"static_slot\":",out);jsonString(out,remoteString(process,pointer(0x20)));
        uint32_t hash=0,constants=0;uintptr_t layout=pointer(0x48);
        if(layout){read(process,layout+0x80,hash);read(process,layout+0x84,constants);}
        std::fprintf(out,",\"layout_hash\":%u,\"constant_bytes\":%u,\"members\":[",hash,constants);
        uintptr_t members=pointer(0x50);uint32_t count=u32(0x58);if(count>4096)count=0;
        for(uint32_t m=0;m<count;m++){
            BYTE member[48]{};SIZE_T done=0;if(!ReadProcessMemory(process,(void*)(members+m*48),member,48,&done)||done!=48)break;
            uintptr_t name=0,shader=0,child=0;std::memcpy(&name,member,8);std::memcpy(&shader,member+8,8);std::memcpy(&child,member+40,8);
            auto val=[&](int offset){uint32_t v;std::memcpy(&v,member+offset,4);return v;};
            if(m)std::fputc(',',out);std::fputs("{\"name\":",out);jsonString(out,remoteString(process,name));std::fputs(",\"shader_type\":",out);jsonString(out,remoteString(process,shader));
            std::fprintf(out,",\"offset\":%u,\"base_type\":%u,\"precision\":%u,\"rows\":%u,\"columns\":%u,\"array_elements\":%u,\"struct_id\":%llu}",val(20),member[24],member[25],val(28),val(32),val(36),(unsigned long long)child);
            if(child)queue.push_back(child);
        }
        std::fputs("]}",out);
    }
    std::fputs("]",out);std::fclose(out);return !visited.empty();
}
