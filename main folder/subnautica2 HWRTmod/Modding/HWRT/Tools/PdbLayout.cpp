#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <dia2.h>
#include <cstdio>
#include <cwchar>
#include <wrl/client.h>
#include <set>
#include <vector>
#include <string>
using Microsoft::WRL::ComPtr;

int wmain(int argc, wchar_t** argv) {
    if (argc < 3) return 2;
    if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) return 3;
    HMODULE dll = LoadLibraryW(L"C:\\Program Files\\Microsoft Visual Studio\\2022\\Community\\DIA SDK\\bin\\amd64\\msdia140.dll");
    if (!dll) return 4;
    using GetClass = HRESULT(__stdcall*)(REFCLSID, REFIID, void**);
    auto getClass = reinterpret_cast<GetClass>(GetProcAddress(dll, "DllGetClassObject"));
    if (!getClass) return 5;
    ComPtr<IClassFactory> factory;
    ComPtr<IDiaDataSource> source;
    ComPtr<IDiaSession> session;
    HRESULT hr = getClass(__uuidof(DiaSource), IID_PPV_ARGS(&factory));
    if (SUCCEEDED(hr)) hr = factory->CreateInstance(nullptr, IID_PPV_ARGS(&source));
    if (SUCCEEDED(hr)) hr = source->loadDataFromPdb(argv[1]);
    if (SUCCEEDED(hr)) hr = source->openSession(&session);
    if (FAILED(hr)) { std::fprintf(stderr, "DIA failed: %08lx\n", hr); return 6; }
    ComPtr<IDiaSymbol> global;
    session->get_globalScope(&global);
    std::vector<ComPtr<IDiaSymbol>> queue;
    for(int i=2;i<argc;i++){
        ComPtr<IDiaEnumSymbols> types;global->findChildren(SymTagUDT,argv[i],nsCaseSensitive,&types);
        ULONG count=0;ComPtr<IDiaSymbol> type;
        while(types && types->Next(1,&type,&count)==S_OK && count){queue.push_back(type);type.Reset();}
    }
    std::set<DWORD> seen;std::puts("[");bool firstType=true;
    for(size_t at=0;at<queue.size();at++){
        auto type=queue[at];DWORD id=0;type->get_symIndexId(&id);if(!seen.insert(id).second)continue;
        BSTR name=nullptr;ULONGLONG size=0;type->get_name(&name);type->get_length(&size);
        std::wprintf(L"%ls{\"name\":\"%ls\",\"size\":%llu,\"fields\":[",firstType?L"":L",",name,size);SysFreeString(name);firstType=false;
        ComPtr<IDiaEnumSymbols> fields;type->findChildren(SymTagData,nullptr,nsNone,&fields);ULONG got=0;ComPtr<IDiaSymbol> field;bool firstField=true;
        while(fields && fields->Next(1,&field,&got)==S_OK && got){
            DWORD location=0;field->get_locationType(&location);
            if(location!=LocIsThisRel && location!=LocIsBitField){field.Reset();continue;}
            LONG offset=0;field->get_offset(&offset);field->get_name(&name);
            ComPtr<IDiaSymbol> ft;field->get_type(&ft);DWORD tag=0;BSTR typeName=nullptr;ULONGLONG length=0;
            if(ft){ft->get_symTag(&tag);ft->get_name(&typeName);ft->get_length(&length);if(tag==SymTagUDT)queue.push_back(ft);}
            DWORD bitPosition=0;ULONGLONG bitLength=0;
            if(location==LocIsBitField){field->get_bitPosition(&bitPosition);field->get_length(&bitLength);}
            std::wprintf(L"%ls{\"name\":\"%ls\",\"offset\":%ld,\"size\":%llu,\"type\":\"%ls\",\"tag\":%lu,\"bit_position\":%lu,\"bit_length\":%llu}",firstField?L"":L",",name,offset,length,typeName?typeName:L"",tag,bitPosition,bitLength);
            firstField=false;SysFreeString(name);SysFreeString(typeName);field.Reset();
        }
        std::puts("]}");
    }
    std::puts("]");return 0;
}
