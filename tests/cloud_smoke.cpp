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
        configs::publish(0,"Smoke","Test","Example",R"({"modules":[]})",0);
        std::string error;
        assert(store::update_section(store::default_path(),"friends","[\"Example\"]",error));
        assert(store::update_section(store::default_path(),"keybinds","{}",error));
        auto a=load_account();
        assert(a.seed==load_account().seed);
        sync(a,action::sync);
        assert(a.rev==1);
        auto old=a;
        std::cout<<"profile created\n";
        run({action::share,{},1});
        const auto link=snapshot().share_code;
        assert(code_ok(link,32));
        run({action::import_code,link,0});
        assert(configs::get_snapshot().entries.size()==2);
        run({action::revoke,{},1});
        std::cout<<"share/import/revoke passed\n";
        sync(a,action::sync);
        assert(a.rev==2);
        configs::remove(1);
        try { sync(old,action::sync); return 4; } catch (const failure&) { assert(snapshot().conflict); }
        run({action::restore,a.seed,0});
        assert(configs::get_snapshot().entries.size()==2);
        std::optional<std::string> keys;
        assert(store::read_section(store::default_path(),"keybinds",keys,error) && keys=="{}");
        std::cout<<"conflict, restore and keybind isolation passed\n";
        configs::remove(1);
        configs::remove(2);
        assert(store::update_section(store::default_path(),"friends","[]",error));
        sync(a,action::sync);
    } catch(const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
}
