// Explicit opt-in: synthetic data, separate Windows profile directory, live Worker.
#include "../src/configs/cloud.cpp"
#include <cassert>
#include <iostream>
namespace friends { void initialize(const std::filesystem::path&) {} }

int main(int argc,char** argv) {
    using namespace configs::cloud;
    if(argc!=3 || std::string(argv[1])!="--live") return 2;
    auto root=std::filesystem::absolute(argv[2]);
    if(!std::filesystem::create_directory(root) ||
       !SetEnvironmentVariableW(L"LOCALAPPDATA",root.c_str()) ||
       store::default_path().parent_path()!=root/L"onestep") return 3;
    configs::initialize();
    try {
        std::string error;
        const auto path=store::default_path();
        assert(store::update_section(path,"friends","[\"Example\"]",error));
        assert(store::update_section(path,"keybinds","{}",error));
        auto wait=[] {
            for(int i=0;i<600 && snapshot().busy;++i) std::this_thread::sleep_for(50ms);
            assert(!snapshot().busy);
        };
        auto no_disk=[&] {
            std::optional<std::string> raw;
            assert(store::read_section(path,"configs",raw,error) && !raw);
            assert(store::read_section(path,"keybinds",raw,error) && raw=="{}");
            assert(!std::filesystem::exists(path.wstring()+L".before-sync"));
        };
        start(); wait();
        auto a=load_account();
        assert(a.rev==1);
        configs::publish(0,"Smoke","Test","Example",R"({"modules":[]})",0);
        wait();
        assert(configs::get_snapshot().entries.size()==1);
        no_disk();
        auto stale=a;
        assert(http(stale,L"PUT",L"/v1/profile",body_for("[]","[]")).status==409);
        request(action::share,{},1); wait();
        const auto link=snapshot().share_code;
        assert(code_ok(link,32));
        request(action::import_code,link); wait();
        assert(configs::get_snapshot().entries.size()==2);
        request(action::revoke,{},1); wait();
        no_disk();
        stop(); configs::shutdown();
        configs::initialize();
        assert(configs::get_snapshot().entries.empty());
        start(); wait();
        assert(configs::get_snapshot().entries.size()==2);
        request(action::restore,a.seed); wait();
        no_disk();
        assert(store::update_section(path,"friends","[]",error));
        configs::refresh(); wait();
        assert(configs::get_snapshot().entries.size()==2);
        configs::remove(1); wait();
        configs::remove(2); wait();
        assert(configs::get_snapshot().entries.empty());
        stop(); no_disk();
        std::cout<<"PASS: create, stale write, share, import, revoke, restart, recovery, friends sync and delete without disk configs\n";
    } catch(const std::exception& e) { stop(); std::cerr<<e.what()<<'\n'; return 1; }
}
