#pragma once
#include <windows.h>
#include <cstring>
#include <string>
namespace chike {
#if __has_include("../../third_party/chike.h")
#include "../../third_party/chike.h"
// System JS runtime with no host objects or file/network bindings. Only
// the build-time SDK and hexadecimal battery frames enter the context.
class Codec {
    HMODULE dll=LoadLibraryExW(L"Chakra.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
    using Ref=void*;
    using Create=int(WINAPI*)(int,Ref,Ref*);
    using Context=int(WINAPI*)(Ref,Ref*);
    using Set=int(WINAPI*)(Ref);
    using Run=int(WINAPI*)(const wchar_t*,uintptr_t,const wchar_t*,Ref*);
    using String=int(WINAPI*)(Ref,const wchar_t**,size_t*);
    template<class Fn> Fn get(const char* name){
        auto p=dll?GetProcAddress(dll,name):nullptr;
        Fn fn=nullptr;
        static_assert(sizeof(fn)==sizeof(p));
        memcpy(&fn,&p,sizeof(p));
        return fn;
    }
    Set activate=get<Set>("JsSetCurrentContext"),dispose=get<Set>("JsDisposeRuntime");
    Run run=get<Run>("JsRunScript");
    String stringValue=get<String>("JsStringToPointer");
    Ref runtime=nullptr,context=nullptr;
    uintptr_t sequence=0;
    std::wstring eval(const wchar_t* code){
        Ref value=nullptr;
        const wchar_t* text=nullptr;
        size_t n=0;
        if(run(code,sequence++,L"battery.js",&value)||stringValue(value,&text,&n)||n>22)return {};
        return std::wstring(text,n);
    }
public:
    Codec()=default;
    Codec(const Codec&)=delete;
    Codec& operator=(const Codec&)=delete;
    ~Codec(){
        if(context)activate(nullptr);
        if(runtime)dispose(runtime);
        if(dll)FreeLibrary(dll);
    }
    std::wstring query(unsigned step=0){
        auto create=get<Create>("JsCreateRuntime");
        auto bind=get<Context>("JsCreateContext");
        if(!create||!bind||!activate||!dispose||!run||!stringValue||runtime)return {};
        if(create(1,nullptr,&runtime)||bind(runtime,&context)||activate(context))return {};
        std::wstring script=sdk;
        script+=L"\n(function(){var q='';for(var i=0;i<="+std::to_wstring(step&63)+L";++i)q=Chike.query();return q;})()";
        return eval(script.c_str());
    }
    int battery(const std::wstring& hex){
        if(!context||!activate||hex.size()<20||hex.size()>40||(hex.size()&1)||
           hex.find_first_not_of(L"0123456789ABCDEF")!=std::wstring::npos)return 0;
        if(activate(context))return 0;
        auto result=eval((L"Chike.battery('"+hex+L"')").c_str());
        return result.size()==1&&result[0]>=L'1'&&result[0]<=L'8'?result[0]-L'0':0;
    }
};
#endif
}
