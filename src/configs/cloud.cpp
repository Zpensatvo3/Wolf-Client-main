#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "cloud.hpp"
#include "configs.hpp"
#include "keybind_profile.hpp"
#include "../modules/core/config_json.hpp"
#include <Windows.h>
#include <optional>
#include <winhttp.h>
#include <bcrypt.h>
#include <wincrypt.h>
#include <algorithm>
#include <condition_variable>
#include <thread>
#include <utility>
#include <stdexcept>
#pragma comment(lib,"winhttp.lib")
#pragma comment(lib,"crypt32.lib")
#pragma comment(lib,"bcrypt.lib")

namespace friends { void accept_cloud(const std::string&); }

namespace configs::cloud {
namespace {
constexpr size_t response_limit = 1024 * 1024 + 256;
namespace json = modules::config_json;
using namespace std::chrono_literals;
using failure = std::runtime_error;
const auto offline = "Offline - cloud unavailable";
std::function<void()> pending;
std::string active_configs;
int active_revision = 0;
struct job { action task; std::string code; int id; };
struct account { std::string seed; int rev = 0; };
std::mutex control;
std::condition_variable wake;
std::optional<job> queued;
bool stopping = true;
view ui;
std::string current_seed;

std::string hex(const unsigned char* bytes, size_t n) {
    constexpr char digits[] = "0123456789abcdef";
    std::string result;
    for (size_t i=0; i<n; ++i) {
        result += digits[bytes[i] >> 4];
        result += digits[bytes[i] & 15];
    }
    return result;
}
bool code_ok(const std::string& code, size_t size) {
    return code.size()==size && code.find_first_not_of("0123456789abcdef")==std::string::npos;
}
std::string digest(const std::string& value) {
    unsigned char bytes[32];
    DWORD size=sizeof bytes;
    if (!CryptHashCertificate2(BCRYPT_SHA256_ALGORITHM,0,nullptr,
        reinterpret_cast<const BYTE*>(value.data()),static_cast<DWORD>(value.size()),bytes,&size))
        throw failure("Cannot hash profile");
    return hex(bytes,32);
}
account load_account() {
    if (current_seed.empty()) throw failure("Sign in first");
    return {current_seed,active_revision};
}
struct handle {
    HINTERNET h;
    ~handle(){ if(h) WinHttpCloseHandle(h); }
};
struct response { DWORD status; std::string data; };
response http(const account& a, const wchar_t* method, std::wstring path, std::string body={}) {
    handle session{WinHttpOpen(L"OneStep/1",WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,nullptr,nullptr,0)};
    if (!session.h || !WinHttpSetTimeouts(session.h,3000,4000,5000,5000)) throw failure(offline);
    handle server{WinHttpConnect(session.h,L"onestep-sync.gogogamesas.workers.dev",443,0)};
    if (!server.h) throw failure(offline);
    handle req{WinHttpOpenRequest(server.h,method,path.c_str(),nullptr,nullptr,nullptr,WINHTTP_FLAG_SECURE)};
    DWORD policy=WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
    if (!req.h || !WinHttpSetOption(req.h,WINHTTP_OPTION_REDIRECT_POLICY,&policy,sizeof policy)) throw failure(offline);
    const auto key=digest("OneStep:access:v1:"+a.seed);
    std::wstring headers=L"Content-Type: application/json\r\nIf-Match: \""+std::to_wstring(a.rev)+L"\"\r\n";
    if (path.find(L"/shared/")==std::wstring::npos)
        headers+=L"Authorization: Bearer "+std::wstring(key.begin(),key.end())+L"\r\n";
    const DWORD len=static_cast<DWORD>(body.size());
    if (!WinHttpSendRequest(req.h,headers.c_str(),static_cast<DWORD>(headers.size()),
        len?body.data():nullptr,len,len,0) || !WinHttpReceiveResponse(req.h,nullptr)) throw failure(offline);
    response r{};
    DWORD size=sizeof(r.status);
    if (!WinHttpQueryHeaders(req.h,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,nullptr,&r.status,&size,nullptr))
        throw failure(offline);
    if (r.status==429) throw failure("Sync rate limited - retry later");
    if (r.status==422 || r.status==413) throw failure("Cloud rejected profile format or size");
    if (r.status!=200 && r.status!=404 && r.status!=409) throw failure(offline);
    char buffer[8192];
    for (;;) {
        DWORD read=0;
        if (!WinHttpReadData(req.h,buffer,sizeof buffer,&read)) throw failure(offline);
        if (!read) break;
        r.data.append(buffer,read);
        if (r.data.size()>response_limit) throw failure("Response too large");
    }
    return r;
}

const json::value& field(const json::value& v,const char* key,json::kind kind=json::kind::string) {
    const auto* f=v.find(key);
    if (!f || f->type!=kind) throw failure("Invalid profile field");
    return *f;
}
json::value parse(const std::string& str) {
    auto doc=json::parse(str,response_limit);
    if (!doc) throw failure("Invalid sync data");
    return std::move(*doc);
}
std::string active_names, active_keys, observed_keys;
// Older servers validate only id/keybind pairs. Keep secondary bindings in
// the session until the server advertises the extended profile format.
bool extended_hotkeys = false;
const std::string empty_keys=R"({"modules":[],"menu_key":45})";

std::string body_for(const std::string& names,const std::string& profiles,const std::string& keys) {
    return "{\"friends\":"+names+",\"configs\":"+profiles+",\"keybinds\":"+keys+"}";
}
void put(account& a,const std::string& names,const std::string& profiles,const std::string& keys) {
    auto r=http(a,L"PUT",L"/v1/profile",body_for(names,profiles,keys));
    if (r.status==409) throw failure("Cloud changed - refresh before saving");
    if (r.status!=200) throw failure(offline);
    a.rev=field(parse(r.data),"revision",json::kind::number).integer().value_or(0);
    if (!a.rev) throw failure("Invalid cloud revision");
}
void write_current(const std::string& names,const std::string& profiles,const std::string& keys) {
    auto a=load_account();
    if (!active_revision || a.rev!=active_revision) throw failure("Refresh cloud profiles first");
    put(a,names,profiles,keys);
    active_revision=a.rev;
}
void save_keys() {
    if (!active_revision) return;
    auto keys=keybind_profile::capture(extended_hotkeys);
    if (keys==observed_keys) return;
    write_current(active_names,active_configs,keys);
    observed_keys=active_keys=keys;
}
void sync(account& a,action task) {
    const bool restore=task==action::restore || task==action::create;
    auto remote=http(a,L"GET",L"/v1/profile");
    std::string names="[]", profiles="[]", keys=empty_keys;
    const auto result=parse(remote.data);
    const auto* version=result.find("hotkey_version");
    const bool supports_hotkeys=version && version->integer().value_or(0)>=1;
    if (remote.status==200) {
        int rev=field(result,"revision",json::kind::number).integer().value_or(0);
        if (rev<=0) throw failure("Invalid cloud revision");
        const auto& body=field(result,"body").text;
        const auto doc=parse(body);
        names=field(doc,"friends",json::kind::array).raw;
        profiles=field(doc,"configs",json::kind::array).raw;
        if(doc.find("keybinds")) keys=field(doc,"keybinds",json::kind::object).raw;
        if ((task==action::share || task==action::publish) && profiles!=active_configs)
            throw failure("Cloud changed - refresh and select the profile again");
        a.rev=rev;
    } else if (remote.status==404 && task==action::create) {
        keys=keybind_profile::capture(supports_hotkeys);
        put(a,names,profiles,keys);
    } else throw failure("Cloud profile not found");
    extended_hotkeys=supports_hotkeys;
    if (restore || active_keys!=keys) {
        if(task!=action::create && !keybind_profile::apply(keys)) throw failure("Invalid cloud keybinds");
        observed_keys=keybind_profile::capture(extended_hotkeys);
        active_keys=keys;
    }
    if (restore || names!=active_names) {
        friends::accept_cloud(names);
        active_names=names;
    }
    if (restore || profiles!=active_configs) {
        configs::accept_cloud(profiles);
        active_configs=profiles;
        std::lock_guard lock(control);
        ++ui.generation;
        ui.share_code.clear();
    }
    active_revision=a.rev;
}
std::string run(const job& j) {
    if (j.task==action::browse) {
        auto r=http(load_account(),L"GET",L"/v1/community/"+std::to_wstring(j.id));
        if (r.status!=200) throw failure("Community unavailable");
        const auto doc=parse(r.data);
        std::vector<listing> entries;
        for (const auto& item:field(doc,"entries",json::kind::array).items) {
            const auto& code=field(item,"code").text;
            if (!code_ok(code,32)) throw failure("Invalid community listing");
            entries.push_back({code,field(item,"name").text,field(item,"description").text});
        }
        std::lock_guard lock(control);
        ui.more=entries.size()>20;
        if (ui.more) entries.resize(20);
        ui.community=std::move(entries);
        ui.page=j.id;
        return {};
    }
    if (j.task==action::import_code) {
        if (!code_ok(j.code,32)) throw failure("Expected 32 character share code");
        auto r=http({},L"GET",L"/v1/shared/"+std::wstring(j.code.begin(),j.code.end()));
        if (r.status!=200) throw failure("Share not found");
        const auto item=parse(r.data);
        configs::import_shared(field(item,"name").text,field(item,"description").text,
            field(item,"payload").text,field(item,"module_count",json::kind::number).integer().value_or(-1));
        return "Imported to cloud - not applied";
    }
    if (j.task==action::restore && !code_ok(j.code,64)) throw failure("Expected 64 character recovery code");
    if (j.task==action::sign_out) {
        save_keys();
        configs::accept_cloud("[]");
        friends::accept_cloud("[]");
        keybind_profile::apply(empty_keys);
        active_names.clear(); active_configs.clear(); active_keys.clear(); observed_keys.clear();
        active_revision=0;
        std::lock_guard lock(control);
        SecureZeroMemory(current_seed.data(),current_seed.size());
        current_seed.clear();
        ui.community.clear(); ui.more=false; ui.page=0;
        ui.signed_in=ui.needs_backup=false;
        ++ui.generation;
        return "Signed out";
    }
    if (j.task==action::restore || j.task==action::create) {
        account session{j.code};
        if (j.task==action::create) {
            unsigned char bytes[32];
            if (BCryptGenRandom(nullptr,bytes,sizeof bytes,BCRYPT_USE_SYSTEM_PREFERRED_RNG)<0)
                throw failure("Account creation failed");
            session.seed=hex(bytes,sizeof bytes);
            SecureZeroMemory(bytes,sizeof bytes);
        }
        sync(session,j.task);
        std::lock_guard lock(control);
        current_seed=std::move(session.seed);
        ui.signed_in=true;
        ui.needs_backup=j.task==action::create;
        return {};
    }
    auto a=load_account();
    if (j.task!=action::revoke) sync(a,j.task);
    if (j.task==action::publish) {
        auto r=http(a,L"POST",L"/v1/community/"+std::to_wstring(j.id));
        if (r.status!=200) throw failure("Could not publish - refresh your profiles");
        return "Published to Community";
    }
    if (j.task==action::share || j.task==action::revoke) {
        const bool share=j.task==action::share;
        auto r=http(a,share?L"POST":L"DELETE",L"/v1/share/"+std::to_wstring(j.id));
        if (r.status!=200) throw failure("Share changed - try again");
        std::lock_guard lock(control);
        ui.share_code=share?field(parse(r.data),"code").text:"";
        return share?"Shared - copy code below":"Share revoked";
    }
    return {};
}

void loop() {
    std::unique_lock lock(control);
    auto refresh=std::chrono::steady_clock::now();
    auto retry=refresh;
    while (!stopping || pending || queued) {
        if (!ui.signed_in && !queued && !pending) {
            wake.wait(lock,[]{return stopping || queued.has_value();});
            continue;
        }
        const auto now=std::chrono::steady_clock::now();
        const bool poll=!pending && !queued && now<refresh;
        if(poll && (!active_revision || now<retry || keybind_profile::capture(extended_hotkeys)==observed_keys)) {
            wake.wait_for(lock,500ms,[]{return stopping || queued.has_value() || pending;});
            continue;
        }
        job next{action::sync,{},0};
        if (queued) { next=std::move(*queued); queued.reset(); }
        auto operation=std::exchange(pending,{});
        ui.busy=true;
        lock.unlock();
        std::string status;
        try {
            if (operation) {
                operation();
                status=configs::get_snapshot().status;
            } else if(poll) {
                retry=now+5s;
                save_keys();
                retry=now;
                status="Keybinds synced";
            } else {
                refresh=now+30s;
                status=run(next);
            }
        }
        catch (const failure& e) { status=e.what(); }
        catch (...) { status="Sync error - check profile"; }
        lock.lock();
        ui.status=std::move(status);
        ui.busy=false;
    }
    lock.unlock();
    try { save_keys(); } catch (...) { OutputDebugStringA("OneStep: keybind sync failed at shutdown"); }
}
}

std::string share_saved(int id, bool listed) {
    return run({listed ? action::publish : action::share, {}, id});
}

bool enqueue(std::function<void()> operation) {
    std::lock_guard lock(control);
    if (!ui.signed_in || stopping || ui.busy || queued || pending) return false;
    pending=std::move(operation);
    ui.busy=true;
    wake.notify_one();
    return true;
}
void commit_friends(const std::string& names) {
    write_current(names,active_configs,active_keys);
    friends::accept_cloud(names);
    active_names=names;
}
void commit(const std::string& profiles) {
    write_current(active_names,profiles,active_keys);
    active_configs=profiles;
    std::lock_guard lock(control);
    ui.share_code.clear();
}
void start(std::thread& worker) {
    std::lock_guard lock(control);
    if (!stopping || worker.joinable()) return;
    active_names.clear(); active_keys.clear(); observed_keys.clear();
    active_configs.clear();
    active_revision=0;
    ui={};
    worker=std::thread(loop);
    stopping=false;
}
void stop(std::thread& worker) {
    {
        std::lock_guard lock(control);
        stopping=true;

    }
    wake.notify_one();
    if (worker.joinable()) worker.join();
    std::lock_guard lock(control);
    SecureZeroMemory(current_seed.data(),current_seed.size());
    current_seed.clear();
    ui={};
}
void request(action task,std::string code,int id) {
    std::lock_guard lock(control);
    if (stopping || ui.busy || queued) return;
    const bool entering=task==action::restore || task==action::create;
    if (entering==ui.signed_in) return;
    queued=job{task,std::move(code),id};
    ui.busy=true;
    ui.share_code.clear();
    wake.notify_one();
}
view snapshot() { std::lock_guard lock(control); return ui; }
std::string recovery_code() { std::lock_guard lock(control); return current_seed; }
}
