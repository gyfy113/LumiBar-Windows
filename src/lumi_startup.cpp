#include "lumi_startup.h"
#include <sddl.h>
#include <wrl/client.h>
#include <initguid.h>
#include <taskschd.h>

namespace lumi::startup {
namespace {
using Microsoft::WRL::ComPtr;

struct String {
    BSTR data;
    explicit String(const wchar_t* text=nullptr):data(SysAllocString(text)){}
    ~String(){SysFreeString(data);}
    String(const String&)=delete;
    bool equals(const std::wstring& s) const {
        return SysStringLen(data)==s.size() && !_wcsicmp(data?data:L"",s.c_str());
    }
};

std::wstring directory(const std::wstring& exe) {
    auto pos=exe.find_last_of(L'\\');
    return exe.substr(0,pos==2?3:pos);
}

// Task Scheduler may return an account name even when registered by SID.
struct Account {
    alignas(TOKEN_USER) BYTE buffer[sizeof(TOKEN_USER)+SECURITY_MAX_SID_SIZE]{};
    PSID sid=nullptr;
    std::wstring id;
    Account(){
        HANDLE token=nullptr;
        if(!OpenProcessToken(GetCurrentProcess(),TOKEN_QUERY,&token))return;
        DWORD size=0;
        if(GetTokenInformation(token,TokenUser,buffer,sizeof(buffer),&size))
            sid=reinterpret_cast<TOKEN_USER*>(buffer)->User.Sid;
        CloseHandle(token);
        LPWSTR s=nullptr;
        if(sid && ConvertSidToStringSidW(sid,&s)){id=s;LocalFree(s);}
    }
    bool matches(const String& user) const {
        if(user.equals(id))return true;
        BYTE other[SECURITY_MAX_SID_SIZE];
        wchar_t domain[256];
        DWORD bytes=sizeof(other),chars=256;
        SID_NAME_USE use{};
        return user.data && *user.data &&
            LookupAccountNameW(nullptr,user.data,other,&bytes,domain,&chars,&use) && EqualSid(sid,other);
    }
};

struct Apartment {
    HRESULT result=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    ~Apartment(){if(SUCCEEDED(result))CoUninitialize();}
};

class Tasks {
    Apartment apartment;
    Account account;
    ComPtr<ITaskService> service;
    ComPtr<ITaskFolder> folder;
    String name{L"LumiBarLogon"};
public:
    Tasks(){
        if(account.id.empty() || !name.data ||
           (FAILED(apartment.result) && apartment.result!=RPC_E_CHANGED_MODE))return;
        VARIANT empty{};
        String root(L"\\");
        if(SUCCEEDED(CoCreateInstance(CLSID_TaskScheduler,nullptr,CLSCTX_INPROC_SERVER,
                                      IID_ITaskService,(void**)service.GetAddressOf())) &&
           SUCCEEDED(service->Connect(empty,empty,empty,empty)))
            service->GetFolder(root.data,&folder);
    }

    State inspect(const std::wstring& exe) {
        if(!folder || exe.empty())return State::Unknown;
        ComPtr<IRegisteredTask> task;
        HRESULT hr=folder->GetTask(name.data,&task);
        if(hr==HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND))return State::Off;
        if(FAILED(hr))return State::Unknown;
        ComPtr<ITaskDefinition> def;
        ComPtr<IPrincipal> principal;
        ComPtr<IActionCollection> actions;
        ComPtr<ITriggerCollection> triggers;
        ComPtr<ITaskSettings> settings;
        LONG na=0,nt=0;
        if(FAILED(task->get_Definition(&def)) || FAILED(def->get_Principal(&principal)) ||
           FAILED(def->get_Settings(&settings)) || FAILED(def->get_Actions(&actions)) ||
           FAILED(def->get_Triggers(&triggers)) || FAILED(actions->get_Count(&na)) ||
           FAILED(triggers->get_Count(&nt)))return State::Unknown;
        if(na!=1 || nt!=1)return State::Other;
        ComPtr<IAction> action;
        ComPtr<IExecAction> exec;
        ComPtr<ITrigger> trigger;
        ComPtr<ILogonTrigger> logon;
        if(FAILED(actions->get_Item(1,&action)) || FAILED(triggers->get_Item(1,&trigger)))return State::Unknown;
        if(FAILED(action.As(&exec)) || FAILED(trigger.As(&logon)))return State::Other;
        String path,args,dir,user,who,delay,limit;
        TASK_LOGON_TYPE type{};
        TASK_RUNLEVEL_TYPE level{};
        TASK_INSTANCES_POLICY instances{};
        VARIANT_BOOL enabled{},active{},battery{},stop{};
        if(FAILED(exec->get_Path(&path.data)) || FAILED(exec->get_Arguments(&args.data)) ||
           FAILED(exec->get_WorkingDirectory(&dir.data)) || FAILED(principal->get_UserId(&user.data)) ||
           FAILED(principal->get_LogonType(&type)) || FAILED(principal->get_RunLevel(&level)) ||
           FAILED(logon->get_UserId(&who.data)) || FAILED(logon->get_Delay(&delay.data)) ||
           FAILED(trigger->get_Enabled(&active)) || FAILED(task->get_Enabled(&enabled)) ||
           FAILED(settings->get_MultipleInstances(&instances)) ||
           FAILED(settings->get_DisallowStartIfOnBatteries(&battery)) ||
           FAILED(settings->get_StopIfGoingOnBatteries(&stop)) ||
           FAILED(settings->get_ExecutionTimeLimit(&limit.data)))return State::Unknown;
        return path.equals(exe) && args.equals(L"") && dir.equals(directory(exe)) &&
               account.matches(user) && account.matches(who) && type==TASK_LOGON_INTERACTIVE_TOKEN &&
               level==TASK_RUNLEVEL_LUA && enabled && active && (delay.equals(L"") || delay.equals(L"PT0S")) &&
               instances==TASK_INSTANCES_IGNORE_NEW && !battery && !stop && limit.equals(L"PT0S")
               ? State::Current : State::Other;
    }

    bool create(const std::wstring& exe) {
        ComPtr<ITaskDefinition> def;
        ComPtr<IPrincipal> principal;
        ComPtr<ITaskSettings> settings;
        ComPtr<ITriggerCollection> triggers;
        ComPtr<ITrigger> trigger;
        ComPtr<ILogonTrigger> logon;
        ComPtr<IActionCollection> actions;
        ComPtr<IAction> action;
        ComPtr<IExecAction> exec;
        String user(account.id.c_str()),zero(L"PT0S"),path(exe.c_str()),dir(directory(exe).c_str());
        if(!user.data || !zero.data || !path.data || !dir.data ||
           FAILED(service->NewTask(0,&def)) || FAILED(def->get_Principal(&principal)) ||
           FAILED(principal->put_UserId(user.data)) || FAILED(principal->put_LogonType(TASK_LOGON_INTERACTIVE_TOKEN)) ||
           FAILED(principal->put_RunLevel(TASK_RUNLEVEL_LUA)) || FAILED(def->get_Settings(&settings)) ||
           FAILED(settings->put_MultipleInstances(TASK_INSTANCES_IGNORE_NEW)) ||
           FAILED(settings->put_DisallowStartIfOnBatteries(VARIANT_FALSE)) ||
           FAILED(settings->put_StopIfGoingOnBatteries(VARIANT_FALSE)) ||
           FAILED(settings->put_ExecutionTimeLimit(zero.data)) ||
           FAILED(def->get_Triggers(&triggers)) || FAILED(triggers->Create(TASK_TRIGGER_LOGON,&trigger)) ||
           FAILED(trigger.As(&logon)) || FAILED(logon->put_UserId(user.data)) ||
           FAILED(logon->put_Delay(zero.data)) || FAILED(def->get_Actions(&actions)) ||
           FAILED(actions->Create(TASK_ACTION_EXEC,&action)) || FAILED(action.As(&exec)) ||
           FAILED(exec->put_Path(path.data)) || FAILED(exec->put_WorkingDirectory(dir.data)))return false;
        VARIANT empty{},id{};
        id.vt=VT_BSTR;
        id.bstrVal=user.data;
        ComPtr<IRegisteredTask> registered;
        // CREATE only: never replace a foreign task that appeared after inspection.
        return SUCCEEDED(folder->RegisterTaskDefinition(name.data,def.Get(),TASK_CREATE,id,empty,
                         TASK_LOGON_INTERACTIVE_TOKEN,empty,&registered));
    }
    bool remove(const std::wstring& exe) {
        return inspect(exe)==State::Current && SUCCEEDED(folder->DeleteTask(name.data,0));
    }
};
}

State inspect(HKEY root,const std::wstring& exe) {
    return combine(inspectRun(root,exe),Tasks{}.inspect(exe));
}
bool change(HKEY root,const std::wstring& exe,bool enable) {
    Tasks tasks;
    return changeWith(root,exe,enable,tasks);
}
}
