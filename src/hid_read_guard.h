#pragma once
#ifdef _WIN32
#include "hid.h"
#include <atomic>
#include <memory>
#include <process.h>

// The monitor is single-threaded. Only synchronous feature/input reads are
// delegated; the UI, CLI, event listeners and overlapped I/O remain independent.
namespace hid_guard {
using Reader=decltype(&HidD_GetFeature);
inline std::atomic<unsigned> timeouts{0},skipped{0},late{0};
constexpr DWORD timeoutMs=2000, cooldownMs=30000;
constexpr size_t maxOutstanding=4;

struct Request {
    HANDLE device=nullptr;
    Reader reader=nullptr;
    std::vector<BYTE> data;
    bool ok=false;
    ~Request(){if(device)CloseHandle(device);}
    static unsigned __stdcall perform(void* arg){
        std::unique_ptr<std::shared_ptr<Request>> ref(static_cast<std::shared_ptr<Request>*>(arg));
        auto& r=**ref;
        r.ok=r.reader(r.device,r.data.data(),static_cast<ULONG>(r.data.size()))!=FALSE;
        return 0;
    }
};

// One owner on the polling thread. A timed-out operation owns its own handle
// and buffer until it really returns, even if the caller or monitor has gone.
class Monitor {
    struct Pending {std::wstring path; HANDLE thread; ULONGLONG until;};
    std::vector<Pending> pending;
    HANDLE stop;
    DWORD timeout,cooldown;
public:
    explicit Monitor(HANDLE stopEvent,DWORD budget=timeoutMs,DWORD pause=cooldownMs)
        :stop(stopEvent),timeout(budget),cooldown(pause){}
    Monitor(const Monitor&)=delete;
    Monitor& operator=(const Monitor&)=delete;
    ~Monitor(){for(auto& item:pending)if(item.thread)CloseHandle(item.thread);}
    bool blocked(const std::wstring& path){
        if(WaitForSingleObject(stop,0)!=WAIT_TIMEOUT)return true;
        const auto now=GetTickCount64();
        for(auto it=pending.begin();it!=pending.end();){
            if(it->thread&&WaitForSingleObject(it->thread,0)==WAIT_OBJECT_0){
                CloseHandle(it->thread);
                it->thread=nullptr;
                ++late;
            }
            if(!it->thread&&now>=it->until){it=pending.erase(it);continue;}
            if(it->path==path)return true;
            ++it;
        }
        return false;
    }
    bool read(const std::wstring& path,HANDLE device,std::vector<BYTE>& data,Reader reader){
        if(blocked(path)){++skipped;return false;}
        size_t active=0;
        for(auto& item:pending)if(item.thread)++active;
        if(active>=maxOutstanding){++skipped;return false;}
        auto job=std::make_shared<Request>();
        job->data=data;
        job->reader=reader;
        if(!DuplicateHandle(GetCurrentProcess(),device,GetCurrentProcess(),&job->device,
                            0,FALSE,DUPLICATE_SAME_ACCESS))return false;
        auto* ref=new std::shared_ptr<Request>(job);
        HANDLE thread=reinterpret_cast<HANDLE>(_beginthreadex(nullptr,0,Request::perform,ref,0,nullptr));
        if(!thread){delete ref;return false;}
        HANDLE events[]={stop,thread};
        DWORD result=WaitForMultipleObjects(2,events,FALSE,timeout);
        if(result==WAIT_OBJECT_0+1){
            CloseHandle(thread);
            if(job->ok)data.swap(job->data);
            return job->ok;
        }
        CancelSynchronousIo(thread);
        if(result==WAIT_TIMEOUT)++timeouts;
        pending.push_back({path,thread,GetTickCount64()+cooldown});
        return false;
    }
};
inline thread_local Monitor* current=nullptr;
struct Scope {
    Monitor* previous;
    explicit Scope(Monitor& m):previous(current){current=&m;}
    ~Scope(){current=previous;}
};
inline bool read(const std::wstring& path,HANDLE h,std::vector<BYTE>& data,Reader fn){
    return current?current->read(path,h,data,fn):fn(h,data.data(),static_cast<ULONG>(data.size()))!=FALSE;
}
inline bool blocked(const std::wstring& path){return current&&current->blocked(path);}
}
#endif
