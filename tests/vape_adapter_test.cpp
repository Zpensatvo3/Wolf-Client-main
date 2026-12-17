#include "../src/modules/vape/engines/aimassist/AimAssist.hpp"
#include <cassert>
#include <cmath>
#include <iostream>

// Offline decision and regression checks. No game process, injection, server or inputs.
int main()
{
    using namespace Vape;
    const Math::Vector3 eye{0, 1.62, 0};
    const Math::BoundingBox bounds{{1.7, 0, 2.7}, {2.3, 1.8, 3.3}};

    // 1. Baseline Simple & Adaptive tracking + mining pause guard.
    {
        Combat::AimAssist aim;
        aim.requireMouseDown = false;
        aim.weaponsOnly = false;
        const std::vector<Combat::AimTargetCandidate> targets{{7, bounds}};
        float yaw = 0, pitch = 0;
        const auto* selected = aim.findBestTarget(eye, yaw, targets);
        assert(selected && selected->entityId == 7);
        for (int frame = 0; frame < 120; ++frame) {
            aim.updateFrame(eye, yaw, pitch, 0, false, false, false, selected, {}, true, 1. / 120);
            aim.applyRenderTick(yaw, pitch, .5f);
        }
        assert(yaw < -1 && std::isfinite(yaw));

        aim.reset();
        yaw = 0;
        aim.updateTick(eye, yaw, pitch, 0, false, false, true, selected);
        aim.applyRenderTick(yaw, pitch, .5f);
        assert(yaw == 0); // Actual mining pauses aim assist.

        aim.reset();
        yaw = 0;
        aim.mode = Combat::AimAssist::EngineMode::ADAPTIVE;
        for (int frame = 0; frame < 120; ++frame) {
            aim.updateFrame(eye, yaw, pitch, 0, false, false, false, selected, {}, true, 1. / 120);
            aim.applyRenderTick(yaw, pitch, .5f);
        }
        assert(yaw < -1 && std::isfinite(yaw));
        aim.reset();
        yaw = 0;
        aim.applyRenderTick(yaw, pitch, .5f);
        assert(yaw == 0);
    }

    // 2. Adaptive speed monotonicity across the full 0.1..20.0 slider range (no low-speed inversion or 13.4+ cap).
    {
        auto measure_adaptive_turn = [&](double speed) {
            Combat::AimAssist aim;
            aim.requireMouseDown = false;
            aim.weaponsOnly = false;
            aim.mode = Combat::AimAssist::EngineMode::ADAPTIVE;
            aim.getSimpleRotation().horizontalSpeed = speed;
            const Combat::AimTargetCandidate target{1, bounds};
            float yaw = 0.0f, pitch = 0.0f;
            for (int f = 0; f < 10; ++f) {
                aim.updateFrame(eye, yaw, pitch, 0.0f, false, false, false, &target, {}, true, 1.0 / 60.0);
                aim.applyRenderTick(yaw, pitch, 0.5f);
            }
            return std::abs(yaw);
        };
        const float turn_low = measure_adaptive_turn(0.2);
        const float turn_mid = measure_adaptive_turn(5.0);
        const float turn_high = measure_adaptive_turn(13.0);
        const float turn_max = measure_adaptive_turn(20.0);
        assert(turn_low < turn_mid && turn_mid < turn_high && turn_high < turn_max);
    }

    // 3. Strafe Increase direction consistency: strafing AWAY from target boosts rotation more than strafing TOWARD in both modes.
    {
        // Target is at +X,+Z => yaw < 0 (left of yaw=0). Strafing RIGHT (+1) moves away from target; LEFT (-1) moves toward.
        auto measure_adaptive_strafe = [&](float strafe) {
            Combat::AimAssist aim;
            aim.requireMouseDown = false;
            aim.weaponsOnly = false;
            aim.mode = Combat::AimAssist::EngineMode::ADAPTIVE;
            aim.getSimpleRotation().strafeIncrease = true;
            const Combat::AimTargetCandidate target{2, bounds};
            float yaw = 0.0f, pitch = 0.0f;
            for (int f = 0; f < 8; ++f) {
                aim.updateFrame(eye, yaw, pitch, strafe, false, false, false, &target, {}, true, 1.0 / 60.0);
                aim.applyRenderTick(yaw, pitch, 0.5f);
            }
            return std::abs(yaw);
        };
        assert(measure_adaptive_strafe(+1.0f) > measure_adaptive_strafe(-1.0f));
    }

    // 4. Target Area: Closest uses closest hitbox point for range/FOV, whereas Center uses hitbox center.
    {
        // Box center is at (0, 0.9, 5.2) => dist > 5.0; closest point is at (0, 1.62, 4.9) => dist = 4.9 <= 5.0.
        const Math::BoundingBox edge_box{{-0.3, 0.0, 4.9}, {0.3, 1.8, 5.5}};
        const std::vector<Combat::AimTargetCandidate> list{{9, edge_box}};
        Combat::AimAssist aim;
        aim.distance = 5.0;
        aim.getAdaptiveTargeting().targetArea = Combat::AimAssistTargeting::TargetArea::CLOSEST;
        assert(aim.findBestTarget(eye, 0.0f, list) != nullptr);

        aim.getAdaptiveTargeting().targetArea = Combat::AimAssistTargeting::TargetArea::CENTER;
        assert(aim.findBestTarget(eye, 0.0f, list) == nullptr);
    }

    // 5. Simple Vertical Aim reacts to realistic 8-degree PvP pitch differences (< 15 deg).
    {
        // Target slightly elevated (~8-10 degrees above eye).
        const Math::BoundingBox high_box{{-0.3, 1.8, 2.7}, {0.3, 3.6, 3.3}};
        const Combat::AimTargetCandidate target{4, high_box};
        Combat::AimAssist aim;
        aim.requireMouseDown = false;
        aim.weaponsOnly = false;
        aim.mode = Combat::AimAssist::EngineMode::SIMPLE;
        aim.getSimpleRotation().aimVertically = true;
        aim.getSimpleRotation().verticalSpeed = 8.0;
        float yaw = 0.0f, pitch = 0.0f;
        for (int f = 0; f < 60; ++f) {
            aim.updateFrame(eye, yaw, pitch, 0.0f, false, false, false, &target, {}, true, 1.0 / 60.0);
            aim.applyRenderTick(yaw, pitch, 0.5f);
        }
        assert(pitch < -1.0f && std::isfinite(pitch));
    }

    // 6. Simple mode velocity lead uses target.velocity across 1 ms substeps instead of decaying to 0.
    {
        const Math::BoundingBox straight_box{{-0.3, 0.0, 2.7}, {0.3, 1.8, 3.3}};
        Combat::AimTargetCandidate moving{5, straight_box};
        moving.velocity = {0.25, 0.0, 0.0}; // Moving toward +X (left of yaw=0)
        Combat::AimAssist aim;
        aim.requireMouseDown = false;
        aim.weaponsOnly = false;
        aim.mode = Combat::AimAssist::EngineMode::SIMPLE;
        aim.getSimpleRotation().horizontalSpeed = 8.0;
        float yaw = 0.0f, pitch = 0.0f;
        for (int f = 0; f < 40; ++f) {
            aim.updateFrame(eye, yaw, pitch, 0.0f, false, false, false, &moving, {}, true, 1.0 / 60.0);
            aim.applyRenderTick(yaw, pitch, 0.5f);
        }
        assert(yaw < -0.5f && std::isfinite(yaw)); // Leads in the +X (negative yaw) direction.
    }

    // Equal elapsed time should give similar turns even at high refresh rates.
    auto turn = [&](int fps) {
        Combat::AimAssist aim;
        aim.mode = Combat::AimAssist::EngineMode::ADAPTIVE;
        const Combat::AimTargetCandidate target{7, bounds};
        float yaw=0, pitch=0;
        for (int i=0; i<fps; ++i) {
            float before=yaw;
            aim.updateFrame(eye,yaw,pitch,0,true,true,false,&target,{},true,1./fps);
            aim.applyRenderTick(yaw,pitch,.5f);
            assert(yaw <= before && pitch == 0);
            if (!i) assert(std::abs(yaw) < .2f);
        }
        std::cerr << fps << " FPS: " << yaw << "\n";
        return yaw;
    };
    // A small target step should be filtered over time, not over frame count.
    auto filteredX = [](int fps) {
        Combat::AimAssistTargeting tracker;
        tracker.calculatePredictiveAim({0,1,3}, {}, {}, 3., 1./fps);
        double x=0;
        for (int i=0; i<fps/10; ++i)
            x=tracker.calculatePredictiveAim({.2,1,3}, {}, {}, 3., 1./fps).x;
        tracker.reset();
        assert(tracker.calculatePredictiveAim({0,1,3}, {}, {}, 3., 1./fps).x == 0);
        return x;
    };
    assert(std::abs(filteredX(60)-filteredX(240)) < .0001);
    const float baseline=turn(60);
    for (int fps : {240, 144, 30}) assert(std::abs(turn(fps)-baseline) < .6f);
    std::cout << "Vape aim engine checks passed (baseline, adaptive speed monotonicity, strafe direction, closest range, vertical aim, velocity lead)\n";
    return 0;
}
