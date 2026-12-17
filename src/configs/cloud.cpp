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
const auto offline = "Offline - local copy kept";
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
std::string sections(const std::optional<json::value>& doc) {
    auto raw=[&](const char* key) {
        if (!doc || !doc->find(key)) return std::string("[]");
        return std::string(field(*doc,key,json::kind::array).raw);
    };
    return "{\"friends\":"+raw("friends")+",\"configs\":"+raw("configs")+"}";
}
std::string local() {
    std::lock_guard guard(changes);
    std::lock_guard lock(store::io_mutex());
    std::optional<std::string> storage;
    std::optional<json::value> doc;
    std::string error;
    if (!store::detail::read_object(store::default_path(),storage,doc,error)) throw failure(error);
    if (!doc) return {};
    return sections(doc);
}
void install(const std::string& before,const std::string& body) {
    const auto remote=parse(body);
    for (auto& s:field(remote,"friends",json::kind::array).items)
        if (s.type!=json::kind::string) throw failure("Invalid friends list");
    for (auto& c:field(remote,"configs",json::kind::array).items) {
        for (auto key:{"name","author_name","created_at","updated_at","description"}) field(c,key);
        if (field(c,"id",json::kind::number).integer().value_or(0)<=0 ||
            !json::without_keybinds(field(c,"payload").text)) throw failure("Invalid cloud config");
    }
    std::lock_guard guard(changes);
    const auto path=store::default_path();
    {
        std::lock_guard lock(store::io_mutex());
        std::optional<std::string> storage;
        std::optional<json::value> doc;
        std::string error;
        if (!store::detail::read_object(path,storage,doc,error)) throw failure(error);
        if ((doc ? sections(doc) : std::string{})!=before) throw failure("Local edits detected - retry sync");
        std::string out=sections(remote);
        out.pop_back();
        if (doc) {
            for (const auto& [k,v]:doc->members) {
                if (k=="friends" || k=="configs") continue;
                out+=",\""+json::escape(k)+"\":"+std::string(v.raw);
            }
            auto backup=path;
            backup+=L".before-sync";
            if (!store::detail::write_atomic(backup,*storage,error)) throw failure(error);
        }
        out+='}';
        if (!json::parse(out,store::maximum_bytes) || !store::detail::write_atomic(path,out,error))
            throw failure("Cannot install remote profile - local copy kept");
    }
    friends::initialize(path);
    configs::refresh();
    std::lock_guard lock(control);
    ++ui.generation;
    ui.share_code.clear();
}
void conflict() {
    std::lock_guard lock(control);
    ui.conflict=true;
    throw failure("Conflict - choose which copy to keep");
}
void sync(account& a,action task) {
    const bool restore=task==action::restore;
    const auto before=local();
    const std::string body=before.empty()?"{\"friends\":[],\"configs\":[]}":before;
    const auto hash=digest(body);
    auto remote=http(a,L"GET",L"/v1/profile");
    int rev=0;
    if (remote.status==200) {
        const auto result=parse(remote.data);
        rev=field(result,"revision",json::kind::number).integer().value_or(0);
        const auto& other=field(result,"body").text;
        if (rev<=0) throw failure("Invalid cloud revision");
        if (other==body && !restore) {
            if (a.base!=hash || a.rev!=rev) {
                a.base=hash; a.rev=rev; save(a);
            }
            return;
        }
        if (restore || task==action::use_cloud || before.empty() || hash==a.base) {
            if (task==action::share) throw failure("Cloud changed - sync and select the profile again");
            if (restore && std::filesystem::exists(identity_file())) {
                std::filesystem::copy_file(identity_file(),identity_file().wstring()+L".before-restore",
                    std::filesystem::copy_options::overwrite_existing);
            }
            install(before,other);
            a.base=digest(other); a.rev=rev; save(a); return;
        }
        if (rev!=a.rev && task!=action::keep_local) conflict();
    } else if (remote.status!=404 || restore || a.rev || task==action::use_cloud)
        throw failure("Cloud profile not found");
    auto expected=a;
    expected.rev=rev;
    const auto put=http(expected,L"PUT",L"/v1/profile",body);
    if (put.status==409) conflict();
    if (put.status!=200) throw failure(offline);
    a.rev=rev+1;
    a.base=hash;
    save(a);
}
std::string run(const job& j) {
    if (j.task==action::import_code) {
        if (!code_ok(j.code,32)) throw failure("Expected 32 character share code");
        auto r=http({},L"GET",L"/v1/shared/"+std::wstring(j.code.begin(),j.code.end()));
        if (r.status!=200) throw failure("Share not found");
        const auto item=parse(r.data);
        std::lock_guard guard(changes);
        configs::publish(0,field(item,"name").text,field(item,"description").text,"Shared",
            field(item,"payload").text,field(item,"module_count",json::kind::number).integer().value_or(-1));
        if (!configs::get_snapshot().success) throw failure("Import failed");
        return "Imported locally - not applied";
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
        ui.busy=true;
        lock.unlock();
        std::string status;
        try { status=run(next); }
        catch (const std::filesystem::filesystem_error&) { status="Cannot access local cloud files"; }
        catch (const failure& e) { status=e.what(); }
        catch (...) { status="Sync error - check profile"; }
        lock.lock();
        ui.status=std::move(status);
        ui.busy=false;
        wake.wait_for(lock,30s,[]{return stopping || queued.has_value();});
    }
}
}

void start() {
    std::lock_guard lock(control);
    if (worker.joinable() || store::default_path().empty()) return;
    stopping=false;
    worker=std::thread(loop);
}
void stop() {
    {
        std::lock_guard lock(control);
        stopping=true;
        queued.reset();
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
