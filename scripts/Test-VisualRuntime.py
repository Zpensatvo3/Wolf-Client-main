"""Run shipping scoreboard restore and cleanup code with inert platform fixtures."""
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parent.parent


def function(source, signature):
    start = source.index(signature)
    opening = source.index("{", start)
    depth = 1
    end = opening + 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[start:end]


common = r'''
#include <algorithm>
#include <array>
#include <atomic>
#include <cassert>
#include <chrono>
#include <cmath>
#include <iostream>
#include <map>
#include <memory>
#include <memory_resource>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>
using namespace std::chrono_literals;
'''
nametag = (ROOT / "src/modules/visual/nametag.cpp").read_text()
restore = common + r'''
bool exception=false, reject=false;
namespace platform::jni_context { bool clear_exception() { return std::exchange(exception,false); } }
namespace maps {
    struct String { std::string value; static String create(const char* s) { return {s}; } };
    struct Team {
        std::string name;
        explicit operator bool() const { return !name.empty(); }
        bool is_same_object(const Team& other) const { return name==other.name; }
    };
    struct Scoreboard {
        mutable std::map<std::string,std::string> players;
        explicit operator bool() const { return true; }
        Team getScoreHolderTeam(const String& name) const { return {players[name.value]}; }
        Team getTeam(const String& name) const { return {name.value=="deleted" ? "" : name.value}; }
        void addScoreHolderToTeam(const String& name,const Team& team) const {
            if (reject) exception=true; else players[name.value]=team.name;
        }
        void removeScoreHolderFromTeam(const String& name,const Team&) const { players[name.value]=""; }
    };
}
'''
restore += function(nametag, "    bool restore_team(")
restore += r'''
int main() {
    maps::Scoreboard board;
    maps::Team hidden{"hidden"};
    board.players["player"]="hidden";
    assert(restore_team(board,hidden,"player","red") && board.players["player"]=="red");
    board.players["player"]="new-server-team";
    assert(restore_team(board,hidden,"player","red") && board.players["player"]=="new-server-team");
    board.players["player"]="hidden"; reject=true;
    assert(!restore_team(board,hidden,"player","red") && board.players["player"]=="hidden");
    reject=false; assert(restore_team(board,hidden,"player","red"));
    board.players["player"]="hidden";
    assert(restore_team(board,hidden,"player","deleted") && board.players["player"].empty());
    std::cout << "PASS shipping scoreboard restore: original team, server override, retry, deleted team\n";
}
'''

cleanup = common + r'''
#include <unordered_set>
#include "src/modules/visual/runtime_budget.hpp"
using jobject=void*;
constexpr int JNI_TRUE=1;
struct JNIEnv {
    int deleted=0;
    int IsSameObject(void* a,void* b) { return a==b; }
    void DeleteGlobalRef(void*) { ++deleted; }
} environment;
bool attached=true, fail=false;
namespace jni { struct frame {}; JNIEnv* get_env() { return attached ? &environment : nullptr; } }
namespace platform::jni_context { bool clear_exception() { return std::exchange(fail,false); } }
struct board_state { std::map<std::string,std::string> players; bool hidden=true; int removals=0; };
namespace maps {
    struct String { std::string value; static String create(const char* s) { return {s}; } };
    struct Team {
        std::string name;
        explicit operator bool() const { return !name.empty(); }
        bool is_same_object(const Team& t) const { return name==t.name; }
    };
    struct Scoreboard {
        board_state* object_instance=nullptr;
        explicit operator bool() const { return object_instance!=nullptr; }
        Team getTeam(const String& s) const { return {s.value=="hidden" && !object_instance->hidden ? "" : s.value}; }
        Team getScoreHolderTeam(const String& s) const { return {object_instance->players[s.value]}; }
        void addScoreHolderToTeam(const String& s,const Team& t) const { object_instance->players[s.value]=t.name; }
        void removeScoreHolderFromTeam(const String& s,const Team&) const { object_instance->players[s.value]=""; }
        void removeTeam(const Team&) const { object_instance->hidden=false; ++object_instance->removals; }
    };
    struct World {
        board_state* board=nullptr;
        explicit operator bool() const { return board!=nullptr; }
        Scoreboard getScoreboard() const { return {board}; }
    };
}
struct cache { bool valid=true; maps::World world; bool is_valid() const { return valid; } };
std::map<std::string,std::string> original_team_by_player;
std::string retire_after,hidden_team_name;
void* scoreboard_identity=nullptr;
std::vector<int> suppressed_carriers;
bool cleanup_pending=false, reject=false;
int carrier_releases=0;
bool release_suppressed_carriers(bool, std::size_t=64) { ++carrier_releases; return true; }
bool restore_team(const maps::Scoreboard& board,const maps::Team&,const std::string& name,const std::string& original) {
    if (reject && name=="a") return false;
    if (board.object_instance->players[name]=="hidden") board.object_instance->players[name]=original;
    return true;
}
'''
cleanup += function(nametag, "    void process_tag_cleanup(")
cleanup += r'''
int main() {
    board_state board; board.players={{"a","hidden"},{"b","hidden"},{"c","server"}};
    cache game{true,{&board}};
    scoreboard_identity=&board; hidden_team_name="hidden"; cleanup_pending=true;
    original_team_by_player={{"a","red"},{"b","blue"},{"c","old"}};
    reject=true; process_tag_cleanup(game,false);
    assert(cleanup_pending && original_team_by_player.size()==1 && original_team_by_player.count("a"));
    assert(board.hidden && board.players["b"]=="blue" && board.players["c"]=="server");
    reject=false; process_tag_cleanup(game,false);
    assert(!cleanup_pending && board.players["a"]=="red" && !board.hidden && board.removals==1);
    assert(!scoreboard_identity && environment.deleted==1);
    process_tag_cleanup(game,false); assert(environment.deleted==1 && board.removals==1);
    board_state old_board,new_board;
    scoreboard_identity=&old_board; hidden_team_name="hidden"; cleanup_pending=true;
    original_team_by_player={{"a","red"}}; game.world.board=&new_board;
    process_tag_cleanup(game,false);
    assert(!cleanup_pending && new_board.removals==0 && environment.deleted==2);
    scoreboard_identity=&old_board; cleanup_pending=true; hidden_team_name="hidden";
    game.valid=false; process_tag_cleanup(game,false);
    assert(cleanup_pending && scoreboard_identity && environment.deleted==2);
    attached=false; process_tag_cleanup(game,true);
    assert(cleanup_pending && scoreboard_identity && environment.deleted==2);
    attached=true; process_tag_cleanup(game,true);
    assert(!cleanup_pending && !scoreboard_identity && environment.deleted==3);
    std::cout << "PASS shipping Nametag cleanup: failed retry, server team, world identity, invalid world, JNI shutdown\n";
}
'''
with tempfile.TemporaryDirectory(prefix="onestep-visual-runtime-") as directory:
    for name, fixture in (("restore", restore), ("cleanup", cleanup)):
        cpp = Path(directory) / (name + ".cpp")
        exe = Path(directory) / name
        cpp.write_text(fixture)
        subprocess.run([shutil.which("g++") or "g++", "-std=c++20", "-pthread", "-I", str(ROOT),
                        str(cpp), "-o", str(exe)], check=True)
        subprocess.run([str(exe)], check=True, timeout=30)
