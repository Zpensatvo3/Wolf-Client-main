"""Compare the OneStep catalog to a local, unmodified Vape 4.21 source tree."""
from pathlib import Path
import re
import sys

root = Path(__file__).resolve().parents[1]
source = Path(sys.argv[1]) if len(sys.argv) > 1 else root.parent / "Vape-V4.21"
package = source / "src/main/java/gg/vape"
manager = (package / "manager/ModManager.java").read_text(encoding="utf-8")
catalog = (root / "src/modules/vape/v421_catalog.hpp").read_text(encoding="utf-8")
rows = re.findall(r'\{"(v421_\w+)", "([^"]+)", "(\w+)"', catalog)
expected = {"AutoAnchor", "AutoTotem"}
for path in (package / "module/combat").glob("*.java"):
    text = path.read_text(encoding="utf-8")
    if "Category.COMBAT" not in text and "extends ClickerMod" not in text:
        continue
    if "new " + path.stem + "(" not in manager:
        continue
    expected.add(re.search(r'super\("(\w+)"', text).group(1))
assert len(rows) == len(expected) == 17
assert {key for _, _, key in rows} == expected
assert len({id_ for id_, _, _ in rows}) == len(rows)
assert len({name for _, name, _ in rows}) == len(rows)
for folder, key in [("utility", "AutoTotem"), ("blatant", "AutoAnchor")]:
    assert f'super("{key}"' in (package / f"module/{folder}/{key}.java").read_text(encoding="utf-8")
    assert f"new {key}(" in manager
game = (root / "src/bridge/V421Game.java").read_text(encoding="utf-8")
schema = (root / "src/modules/vape/v421_runtime.hpp").read_text(encoding="utf-8")
names = [key for _, _, key in rows]
assert re.findall(r'"(\w+)"', game.split("NAMES = {")[1].split("};")[0]) == names
assert re.findall(r'^        \{"(\w+)",\{', schema, re.M) == names
assert "gg.vape." not in game
rotation = (root / "src/bridge/V421Rotation.java").read_text(encoding="utf-8")
def source_method(file, signature):
    text = (package / file).read_text(encoding="utf-8")
    start = text.index(signature)
    return text[start:text.index("\n    }", start)+6]
for signature in ["protected boolean isOutsideTolerance", "protected double applyYawAcceleration",
                  "protected double applyPitchAcceleration", "protected float addPendingStep"]:
    assert source_method("rotation/FixedRotationController.java", signature) in rotation
for signature in ["public boolean updateYaw", "public boolean updatePitch"]:
    assert source_method("rotation/AdaptiveRotationController.java", signature).replace("MathUtil.wrapAngleTo180","wrap") in rotation
assert source_method("rotation/RotationManager.java","public float getSensitivityTimeScale").replace("INSTANCE.getMouseSensitivity()","sensitivity") in rotation
assert source_method("module/control/ModuleControlClaim.java","public boolean tryAcquire").replace("Mod module","Integer module") in rotation
for module, key, priority in [("blatant/AutoAnchor","ANCHOR",8),("combat/CrystalAura","CRYSTAL",6),
                              ("combat/HitFlick","FLICK",6),("combat/AutoMace","MACE",5),("combat/SilentAura","AURA",5)]:
    assert f"rotationClaim.setPriority(this, {priority})" in (package / f"module/{module}.java").read_text(encoding="utf-8")
    assert f"rotation.setPriority({key},{priority})" in game
print("PASS upstream rotation priorities, ownership, sensitivity, acceleration and axis updates")
anchor = (package / "module/blatant/AutoAnchor.java").read_text(encoding="utf-8")
crystal = (package / "module/combat/CrystalAura.java").read_text(encoding="utf-8")
assert "(ModeSelection)this.onBindMode, this.onBindMode, this.onPlaceMode" in anchor
assert "(ModeSelection)this.autoSubModule.getSelectionValue(), this.autoSubModule.getSelectionValue()" in crystal
for prefix, labels in [("anchor", '"On bind","On place"'), ("crystal", '"Auto","Manual"')]:
    assert prefix + "_modes[]{" + labels + "}" in schema
    assert f'choice("{prefix}_mode","Mode",{prefix}_modes)' in schema
print("PASS AutoAnchor On bind and CrystalAura Auto defaults")
bridge = root / "src/bridge"
state = (package / "click/AutoClickerTimingState.java").read_text(encoding="utf-8")
assert state.replace("package gg.vape.click;", "package net.onestep.hybrid;").strip() == (
    bridge / "AutoClickerTimingState.java").read_text(encoding="utf-8").strip()
engine = (package / "click/ClickEngine.java").read_text(encoding="utf-8")
timing = (bridge / "V421Timing.java").read_text(encoding="utf-8")
for start in ("int cpsRangeSize =", "private long calculateLegacyRandomizedDelay("):
    fragment = engine[engine.index(start):].split("\n    }", 1)[0]
    assert fragment in timing, start
aura = (package / "module/combat/SilentAura.java").read_text(encoding="utf-8")
assert aura.split("    private void randomizeGainFactors() {")[1].split("\n    }")[0] in game
print("PASS upstream timing state, click delays and SilentAura gain factors")
manager_source = (package / "rotation/RotationManager.java").read_text(encoding="utf-8")
surface = (root / "src/bridge/V421Motion.java").read_text(encoding="utf-8")
planner = (package / "module/blatant/blockin/BlockPathPlanner.java").read_text(encoding="utf-8")
assert "return new BlockInEntityMovementController" in planner
physics = (package / "module/blatant/blockin/BlockInEntityMovementController.java").read_text(encoding="utf-8")
for expr in ["double targetUpdates = Math.round(50.0f * this.getSensitivityTimeScale());",
             "double remainingUpdates = Math.max(targetUpdates - (double)this.controllerUpdatesThisTick, 0.0);",
             "this.controllerUpdateAccumulator += updateCount;",
             "int wholeUpdates = (int)Math.round(this.controllerUpdateAccumulator);",
             "this.controllerUpdateAccumulator -= (double)wholeUpdates;"]:
    assert expr in manager_source and expr in rotation
for expr in ["float horizontalDrag = slipperiness * 0.91f;", "fluidEfficiency *= 0.5f;",
             "waterDrag += (0.54600006f - waterDrag) * fluidEfficiency;"]:
    assert expr in physics and expr in surface
assert "++this.blinkTicks >= 7" in (package / "module/combat/HitFlick.java").read_text(encoding="utf-8")
assert "++blinkTicks>=7" in game and "actions.size()" not in game and "t+350" not in game.replace("t+3500","")
print("PASS upstream controller scheduling, surface math and Blink tick limit")
print("PASS 17 separate Vape 4.21 entries match upstream registration names")
