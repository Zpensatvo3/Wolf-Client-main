"""Run the standalone V421 behavior fixture and verify the installed Fabric event bindings."""
import os
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

root = Path(__file__).resolve().parents[1]
modrinth = Path(os.environ["APPDATA"]) / "ModrinthApp"
mc = next(modrinth.glob("profiles/*/.fabric/remappedJars/minecraft-1.21.11-*/client-intermediary.jar"))
glfw = next(p for p in (modrinth / "meta/libraries/org/lwjgl/lwjgl-glfw").rglob("lwjgl-glfw-*.jar") if "natives" not in p.name)
asm = subprocess.check_output(["pwsh", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", "scripts/Resolve-AsmClasspath.ps1"], cwd=root, text=True).strip()

def run(*args):
    subprocess.run(args, cwd=root, check=True)

with TemporaryDirectory(prefix="onestep-v421-") as temp:
    run("javac", "--release", "21", "-proc:none", "-cp", f"{mc};{glfw}", "-d", temp,
        "tests/v421/V421Test.java", "src/bridge/AnchorEvents.java", "src/bridge/AutoClickerTimingState.java", "src/bridge/V421Timing.java", "src/bridge/V421Motion.java", "src/bridge/V421Rotation.java", "src/bridge/V421Game.java")
    run("java", "-Xverify:all", "-ea", "-cp", f"{temp};{glfw}", "net.onestep.hybrid.V421Test")
run("java", "-cp", f"assets/hybrid;{asm}", "tests/v421/InspectV421.java", mc, "assets/hybrid/net/onestep/hybrid/V421Game.class")
