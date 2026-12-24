#include "../src/modules/combat/blatant_aim_math.hpp"
#include "../src/modules/combat/click_aim_config.hpp"
#include <cassert>
#include <cstdio>

int main()
{
    using namespace blatant_aim_engine;
    click_aim::config profile;
    auto c=profile.blatant();
    assert(c.deadzone==.5f);
    assert(speed_scale(c,0)==.25f && speed_scale(c,8)==1 && speed_scale(c,90)==1);
    assert(speed_scale(c,1)<speed_scale(c,3) && speed_scale(c,3)<speed_scale(c,7));
    c.slowdown_strength=100;
    assert(std::abs(speed_scale(c,0)-.15f)<.001f);
    c.slowdown=false;
    assert(speed_scale(c,0)==1);
    assert(step(c,.1f,.1f,.01f,1).yaw==0);
    const auto normal=step(c,.2f,0,.01f,1);
    assert(std::abs(normal.yaw-.2f*(1-std::exp(-.194f)))<1e-6);
    c.deadzone=0;
    assert(step(c,.45f,.4f,.01f,1).yaw==0);
    assert(step(c,5,.07f,.01f,1).pitch==0);
    c.deadzone=.75f;
    const auto micro=step(c,0,0,.01f,1);
    c.deadzone=1;
    assert(std::abs(step(c,0,0,.01f,1).yaw)>std::abs(micro.yaw));
    assert(step(c,5,0,.01f,1).pitch==0);
    assert(zone_score(.5,0,0)<zone_score(.1,1,0));
    assert(zone_score(1,0,0)>zone_score(.1,1,0));
    assert(inside_column(1.2,0,1.8) && inside_column(1.2,.8,1.8));
    assert(!inside_column(1.2,1.15,1.8));
    adaptive_track track;
    assert(track.follow(1,2,4,.01f)>0);
    assert(track.follow(1,0,0,.01f)==0);
    assert(track.follow(1,1,-2,.01f)<0);
    assert(track.follow(2,2,1,.01f)>0);
    assert(std::abs(mouse_step(0)-.0096f)<1e-6f);
    assert(std::abs(mouse_step(.5)-.15f)<1e-6f);
    assert(std::abs(mouse_step(1)-.6144f)<1e-6f);
    mouse_motion mouse;
    mouse.begin(1,.5);
    c.deadzone=.5f;
    c.slowdown=true;
    float error=.2f;
    for (int i=0;i<500;++i) {
        auto delta=step(c,error,-error,.005f,0,&mouse);
        assert(delta.yaw==0 || delta.yaw==mouse.unit);
        assert(delta.pitch==-delta.yaw);
        error-=delta.yaw;
    }
    assert(std::abs(error-.05f)<1e-6f);
    assert(mouse.remainder.yaw==0);
    auto& pending=mouse.remainder.yaw;
    assert(mouse.axis(.14f,1,pending)==0);
    assert(mouse.axis(-.02f,-1,pending)==0 && pending==-.02f);
    mouse.begin(2,.5);
    assert(pending==0);
    mouse.axis(.13f,1,pending);
    mouse.begin(2,1);
    assert(pending==0);
    for (int i=0;i<100;++i) assert(step(c,.3f,0,.005f,0,&mouse).yaw==0);
    assert(mouse.axis(-2,-.4f,pending)==-mouse.unit);
    puts("PASS Blatant zones, jump height, slowdown, micro movement and mouse steps");
}
