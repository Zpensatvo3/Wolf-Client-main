// Explicit opt-in: synthetic data, separate Windows profile directory, live Worker.
#include "../src/configs/cloud.cpp"
#include <filesystem>
#include <cassert>
#include <iostream>
namespace friends {
    std::string names;
    void accept_cloud(const std::string& value) { names=value; }
}
namespace configs::keybind_profile {
    std::string keys=cloud::empty_keys;
    std::string capture(){ return keys; }
    bool apply(const std::string& payload){keys=payload;return true;}
}

int main(int argc,char** argv) {
    using namespace configs::cloud;
    if(argc!=3 || std::string(argv[1])!="--live") return 2;
    auto root=std::filesystem::absolute(argv[2]);
    if(!std::filesystem::create_directory(root) ||
       !SetEnvironmentVariableW(L"LOCALAPPDATA",root.c_str()) ) return 3;
    configs::initialize();
    try {
        auto wait=[] {
            for(int i=0;i<600 && snapshot().busy;++i) std::this_thread::sleep_for(50ms);
            assert(!snapshot().busy);
        };
        auto no_disk=[&] {
            assert(std::filesystem::is_empty(root));
        };
        start(); wait();
        assert(!snapshot().signed_in);
        request(action::restore,"bad"); wait();
        assert(!snapshot().signed_in && recovery_code().empty());
        request(action::create); wait();
        assert(snapshot().signed_in);
        auto a=load_account();
        assert(a.rev==1);
        configs::publish(0,"Smoke","Test","Example",R"({"modules":[]})",0);
        wait();
        assert(configs::get_snapshot().entries.size()==1);
        no_disk();
        auto stale=a;
        assert(http(stale,L"PUT",L"/v1/profile",body_for("[]","[]",empty_keys)).status==409);
        request(action::share,{},1); wait();
        const auto link=snapshot().share_code;
        assert(code_ok(link,32));
        request(action::import_code,link); wait();
        assert(configs::get_snapshot().entries.size()==2);
        request(action::revoke,{},1); wait();
        no_disk();
        assert(enqueue([]{commit_friends("[\"Example\"]");})); wait();
        const std::string custom=R"({"menu_key":46,"modules":[{"id":"watermark","keybind":65}]})";
        assert(enqueue([&]{configs::keybind_profile::keys=custom; save_keys();})); wait();
        stop();
        configs::keybind_profile::keys=empty_keys;
        friends::names.clear();
        configs::shutdown();
        configs::initialize();
        assert(configs::get_snapshot().entries.empty());
        start(); wait();
        assert(!snapshot().signed_in && recovery_code().empty());
        request(action::restore,a.seed); wait();
        assert(configs::get_snapshot().entries.size()==2);
        no_disk();
        assert(friends::names=="[\"Example\"]");
        assert(configs::keybind_profile::keys==custom);
        assert(enqueue([]{commit_friends("[]");})); wait();
        assert(friends::names=="[]");
        configs::refresh(); wait();
        assert(configs::get_snapshot().entries.size()==2);
        configs::remove(1); wait();
        configs::remove(2); wait();
        assert(configs::get_snapshot().entries.empty());
        request(action::sign_out); wait();
        assert(!snapshot().signed_in && recovery_code().empty() && friends::names=="[]");
        stop(); no_disk();
        std::cout<<"PASS: create, stale write, share, import, revoke, restart, recovery, friends sync and delete without disk configs\n";
    } catch(const std::exception& e) { stop(); std::cerr<<e.what()<<'\n'; return 1; }
}
