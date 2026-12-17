#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "cloud.hpp"
#include "configs.hpp"
#include "local_profile_store.hpp"
#include <winhttp.h>
#include <bcrypt.h>
#include <wincrypt.h>
#include <dpapi.h>
#include <algorithm>
#include <condition_variable>
#include <thread>
#include <utility>
#include <stdexcept>
#pragma comment(lib,"winhttp.lib")
#pragma comment(lib,"crypt32.lib")
#pragma comment(lib,"bcrypt.lib")

namespace friends { void initialize(const std::filesystem::path&); }

namespace configs::cloud {
namespace {
namespace store = local_profile_store;
namespace json = modules::config_json;
using namespace std::chrono_literals;
using failure = std::runtime_error;
const auto offline = "Offline - cloud unavailable";
std::function<void()> pending;
std::string active_configs;
int active_revision = 0;
struct job { action task; std::string code; int id; };
struct account { std::string seed, base; int rev = 0; };
std::mutex control;
std::condition_variable wake;
std::optional<job> queued;
std::thread worker;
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
auto identity_file() { return store::default_path().parent_path()/L"sync.dpapi"; }

void save(const account& a) {
    auto data = a.seed + ":" + a.base + ":" + std::to_string(a.rev);
    DATA_BLOB src{static_cast<DWORD>(data.size()),reinterpret_cast<BYTE*>(data.data())}, dst{};
    if (!CryptProtectData(&src,L"OneStep",nullptr,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&dst))
        throw failure("Cannot protect account");
    std::string encrypted(reinterpret_cast<char*>(dst.pbData),dst.cbData);
    LocalFree(dst.pbData);
    std::string error;
    if (!store::detail::write_atomic(identity_file(),encrypted,error)) throw failure(error);
    std::lock_guard lock(control);
    current_seed = a.seed;
}
account load_account() {
    account a;
    const auto file = identity_file();
    if (!std::filesystem::exists(file)) {
        unsigned char bytes[32];
        if (BCryptGenRandom(nullptr,bytes,32,BCRYPT_USE_SYSTEM_PREFERRED_RNG)<0)
            throw failure("Account creation failed");
        a.seed=hex(bytes,32);
        save(a);
        return a;
    }
    if (std::filesystem::file_size(file)>4096) throw failure("Invalid account file");
    std::ifstream input(file,std::ios::binary);
    std::string encrypted((std::istreambuf_iterator<char>(input)),{});
    DATA_BLOB src{static_cast<DWORD>(encrypted.size()),reinterpret_cast<BYTE*>(encrypted.data())}, dst{};
    if (!CryptUnprotectData(&src,nullptr,nullptr,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&dst))
        throw failure("Account locked - restore with recovery code");
    std::string data(reinterpret_cast<char*>(dst.pbData),dst.cbData);
    SecureZeroMemory(dst.pbData,dst.cbData);
    LocalFree(dst.pbData);
    const auto split = data.rfind(':');
    if (split==std::string::npos || split<65) throw failure("Invalid account");
    a.seed=data.substr(0,64);
    a.base=data.substr(65,split-65);
    a.rev=std::stoi(data.substr(split+1));
    if (!code_ok(a.seed,64) || (a.rev && !code_ok(a.base,64))) throw failure("Invalid account");
    std::lock_guard lock(control);
    current_seed=a.seed;
    return a;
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
        if (r.data.size()>2*store::maximum_bytes+256) throw failure("Response too large");
    }
    return r;
}

const json::value& field(const json::value& v,const char* key,json::kind kind=json::kind::string) {
    const auto* f=v.find(key);
    if (!f || f->type!=kind) throw failure("Invalid profile field");
    return *f;
}
json::value parse(const std::string& str) {
    auto doc=json::parse(str,2*store::maximum_bytes+256);
    if (!doc) throw failure("Invalid sync data");
    return std::move(*doc);
}
std::string local_friends() {
    std::lock_guard guard(changes);
    std::optional<std::string> names;
    std::string error;
    if (!store::read_section(store::default_path(),"friends",names,error)) throw failure(error);
    if (!names) return "[]";
    const auto doc=parse(*names);
    if (doc.type!=json::kind::array) throw failure("Invalid friends list");
    return *names;
}

void install_friends(const std::string& before,const std::string& names) {
    const auto doc=parse(names);
    if(doc.type!=json::kind::array) throw failure("Invalid cloud friends");
    for (const auto& item:doc.items)
        if (item.type!=json::kind::string) throw failure("Invalid friend name");
    std::lock_guard guard(changes);
    if (local_friends()!=before) throw failure("Friends changed - retry sync");
    if (before==names) return;
    std::string error;
    const auto path=store::default_path();
    if (!store::update_section(path,"friends",names,error)) throw failure(error);
    friends::initialize(path);
}

std::string body_for(const std::string& names,const std::string& profiles) {
    return "{\"friends\":"+names+",\"configs\":"+profiles+"}";
}
void conflict() {
    std::lock_guard lock(control);
    ui.conflict=true;
    throw failure("Friends conflict - choose which list to keep");
}
void put(account& a,const std::string& names,const std::string& profiles) {
    auto r=http(a,L"PUT",L"/v1/profile",body_for(names,profiles));
    if (r.status==409) throw failure("Cloud changed - refresh before saving");
    if (r.status!=200) throw failure(offline);
    a.rev=field(parse(r.data),"revision",json::kind::number).integer().value_or(0);
    if (!a.rev) throw failure("Invalid cloud revision");
    a.base=digest(names);
    save(a);
}
void sync(account& a,action task) {
    const bool restore=task==action::restore;
    const auto before=local_friends();
    auto remote=http(a,L"GET",L"/v1/profile");
    std::string profiles;
    if (remote.status==200) {
        const auto result=parse(remote.data);
        int rev=field(result,"revision",json::kind::number).integer().value_or(0);
        if (rev<=0) throw failure("Invalid cloud revision");
        const auto& body=field(result,"body").text;
        const auto doc=parse(body);
        const std::string names(field(doc,"friends",json::kind::array).raw);
        profiles=field(doc,"configs",json::kind::array).raw;
        if (task==action::share && profiles!=active_configs)
            throw failure("Cloud changed - refresh and select the profile again");
        if (restore && std::filesystem::exists(identity_file()))
            std::filesystem::copy_file(identity_file(),identity_file().wstring()+L".before-restore",
                std::filesystem::copy_options::overwrite_existing);
        const auto hash=digest(names);
        if (restore || task==action::use_cloud || digest(before)==a.base ||
            digest(body_for(before,profiles))==a.base || names==before) {
            install_friends(before,names);
            if (restore || a.rev!=rev || a.base!=hash) {
                a.base=hash; a.rev=rev; save(a);
            }
        } else {
            if (rev!=a.rev && hash!=a.base && task!=action::keep_local) conflict();
            a.rev=rev;
            put(a,before,profiles);
        }
    } else if (remote.status==404 && !restore && !a.rev && task==action::sync) {
        profiles="[]";
        put(a,before,profiles);
    } else throw failure("Cloud profile not found");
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
    auto a=j.task==action::restore ? account{j.code,{},0} : load_account();
    if (j.task!=action::revoke) sync(a,j.task);
    {
        std::lock_guard lock(control);
        if (j.task!=action::revoke) ui.conflict=false;
    }
    if (j.task==action::share || j.task==action::revoke) {
        const bool share=j.task==action::share;
        auto r=http(a,share?L"POST":L"DELETE",L"/v1/share/"+std::to_wstring(j.id));
        if (r.status!=200) throw failure("Share changed - try again");
        std::lock_guard lock(control);
        ui.share_code=share?field(parse(r.data),"code").text:"";
        return share?"Shared - copy code below":"Share revoked";
    }
    return "Cloud synced";
}

void loop() {
    std::unique_lock lock(control);
    while (!stopping) {
        job next{action::sync,{},0};
        if (queued) { next=std::move(*queued); queued.reset(); }
        auto operation=std::exchange(pending,{});
        ui.busy=true;
        lock.unlock();
        std::string status;
        try { if (operation) { operation(); status=configs::get_snapshot().status; } else status=run(next); }
        catch (const std::filesystem::filesystem_error&) { status="Cannot access local cloud files"; }
        catch (const failure& e) { status=e.what(); }
        catch (...) { status="Sync error - check profile"; }
        lock.lock();
        ui.status=std::move(status);
        ui.busy=false;
        wake.wait_for(lock,30s,[]{return stopping || queued.has_value() || pending;});
    }
}
}

bool enqueue(std::function<void()> operation) {
    std::lock_guard lock(control);
    if (stopping || ui.busy || queued || pending) return false;
    pending=std::move(operation);
    ui.busy=true;
    wake.notify_one();
    return true;
}
void commit(const std::string& profiles) {
    auto a=load_account();
    if (!active_revision || a.rev!=active_revision)
        throw failure("Refresh cloud profiles first");
    // Both sections are protected by the same server-side revision.
    const auto names=local_friends();
    put(a,names,profiles);
    active_revision=a.rev;
    active_configs=profiles;
    std::lock_guard lock(control);
    ui.share_code.clear();
}
void start() {
    std::lock_guard lock(control);
    if (worker.joinable() || store::default_path().empty()) return;
    active_configs.clear();
    active_revision=0;
    ui.busy=true;
    stopping=false;
    worker=std::thread(loop);
}
void stop() {
    {
        std::lock_guard lock(control);
        stopping=true;
        queued.reset();
        pending={};
    }
    wake.notify_one();
    if (worker.joinable()) worker.join();
}
void request(action task,std::string code,int id) {
    std::lock_guard lock(control);
    if (stopping || ui.busy || queued) return;
    queued=job{task,std::move(code),id};
    ui.busy=true;
    ui.share_code.clear();
    wake.notify_one();
}
view snapshot() { std::lock_guard lock(control); return ui; }
std::string recovery_code() { std::lock_guard lock(control); return current_seed; }
}
