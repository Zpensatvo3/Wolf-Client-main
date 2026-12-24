#include "../src/modules/visual/visual_effects_logic.hpp"
#include <cassert>
#include <limits>

using namespace visual_effects_logic;

int main()
{
    assert(smoothstep(-1.) == 0. && smoothstep(2.) == 1.);
    assert(response(0., 14.) == 0.f && response(-1., 14.) == 0.f);
    assert(response(std::numeric_limits<double>::quiet_NaN(), 14.) == 0.f);
    const auto settle = [](int fps) {
        float value = 1.f;
        for (int frame = 0; frame < fps; ++frame)
            value += (.2f - value) * response(1. / fps, 4.5);
        return value;
    };
    // Health/color interpolation takes the same time at 30, 60 and 144 FPS.
    assert(std::abs(settle(30) - settle(60)) < .00001f);
    assert(std::abs(settle(60) - settle(144)) < .00001f);
    assert(std::abs(settle(30) - (.2 + .8 * std::exp(-4.5))) < .00001);
    assert(response(.2, 14.) > .9f); // A slow frame must not slow the animation clock.

    // Crossing +/-180 degrees must take the short route in either direction.
    const float clockwise=smooth_angle(179.f,-179.f,1./60.,false);
    const float counterclockwise=smooth_angle(-179.f,179.f,1./60.,false);
    assert(clockwise>179.f && clockwise<180.f);
    assert(counterclockwise< -179.f && counterclockwise> -180.f);
    assert(smooth_angle(10.f,350.f,1./60.,true)==-10.f);
    assert(smooth_angle(45.f,90.f,0.,false)==45.f);

    // Short, exactly fitting and normal vertical ESP bars at different font sizes.
    for (float glyph : {8.f, 15.f, 19.5f, 32.f}) {
        for (int pixels = 0; pixels <= 256; ++pixels) {
            const float top = 50.f, bottom = top + pixels;
            for (float hp : {0.f, .25f, .5f, .75f, 1.f}) {
                const float fill = bottom - pixels * hp;
                const float y = health_label_y(top, bottom, fill, glyph);
                assert(std::isfinite(y));
                if (pixels + 4.f < glyph)
                    assert(y + glyph * .5f == (top + bottom) * .5f);
                else
                    assert(y == std::clamp(fill - glyph * .5f, top - 2.f, bottom - glyph + 2.f));
            }
        }
    }

    health_animation health;
    health.update(1.f,0.,false);
    assert(health.shown==1.f && health.trailing==1.f);
    health.update(.4f,.1,false);
    assert(health.shown>.4f && health.shown<1.f && health.trailing==1.f);
    health.update(.4f,.1,false);
    assert(health.trailing<1.f && health.trailing>health.shown);
    for (int i=0;i<300;++i) health.update(.4f,1./60.,false);
    assert(std::abs(health.shown-.4f)<.00001f && std::abs(health.trailing-.4f)<.00001f);
    health.update(.9f,1./60.,false);
    assert(health.shown>.4f && health.shown<.9f && health.trailing>=health.shown);
    health.update(.1f,1./60.,true);
    assert(health.shown==.1f && health.trailing==.1f && health.hold==0.);
    health.update(2.f,0.,true);
    assert(health.shown==1.f && health.trailing==1.f);
    health.update(-1.f,0.,true);
    assert(health.shown==0.f && health.trailing==0.f);

    const auto damage_settle=[](int fps) {
        health_animation value;
        value.update(1.f,0.,false);
        for (int i=0;i<fps;++i) value.update(.2f,1./fps,false);
        return value;
    };
    const auto slow=damage_settle(30), fast=damage_settle(144);
    assert(std::abs(slow.shown-fast.shown)<.00001f);
    assert(std::abs(slow.trailing-fast.trailing)<.00001f);
}
