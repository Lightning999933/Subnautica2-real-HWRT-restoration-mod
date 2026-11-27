#include <fstream>
static bool loadTimedCommands(const wchar_t* path,TimedCommands& result){
    std::ifstream file(path);if(!file)return false;std::string line;
    while(std::getline(file,line)){
        if(!line.empty()&&line.back()=='\r')line.pop_back();
        if(line.empty()||line[0]=='#')continue;
        size_t tab=line.find('\t');if(tab==std::string::npos)return false;
        unsigned long tick=0;try{tick=std::stoul(line.substr(0,tab));}catch(...){return false;}
        std::string command=line.substr(tab+1);if(!tick||tick>10000000||command.empty()||command.size()>2048||result.size()>=100)return false;
        int count=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,command.data(),(int)command.size(),nullptr,0);if(!count)return false;
        std::wstring text(count,L'\0');MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,command.data(),(int)command.size(),&text[0],count);
        result.emplace_back((uint32_t)tick,std::move(text));
    }
    return !result.empty();
}
static void observePerformance(HANDLE process,uintptr_t base,uintptr_t counter){
    double secondsPerCycle=0;if(!read(process,base+0x0d93e4d8,secondsPerCycle)||secondsPerCycle<=0)return;
    std::puts("PERF,tick,input_ms,game_ms,render_ms,rhi_ms,gpu_ms,rt_wait_ms,game_wait_ms");std::fflush(stdout);
    for(int i=0;i<600;i++){
        if(WaitForSingleObject(process,500)!=WAIT_TIMEOUT)break;
        uint64_t input=0;uint32_t tick=0,game=0,render=0,rhi=0,gpu=0,rtWait=0,gameWait=0;
        if(!read(process,counter,tick))break;
        read(process,base+0x0dba74e8,input);read(process,base+0x0dbbbda4,game);read(process,base+0x0dbbbd98,render);
        read(process,base+0x0dbbbda0,rhi);read(process,base+0x0dba74c8,gpu);
        read(process,base+0x0dbbbd9c,rtWait);read(process,base+0x0dbbbda8,gameWait);
        const double ms=secondsPerCycle*1000;
        std::printf("PERF,%u,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f\n",tick,input*ms,game*ms,render*ms,rhi*ms,gpu*ms,rtWait*ms,gameWait*ms);std::fflush(stdout);
    }
}
