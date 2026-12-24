param([string]$MinecraftJar, [string]$Libraries = "$env:APPDATA\ModrinthApp\meta\libraries")
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
if (!$MinecraftJar) {
    $MinecraftJar = Get-ChildItem "$env:APPDATA\ModrinthApp\profiles\*\.fabric\remappedJars\minecraft-1.21.11-*\client-intermediary.jar" |
        Select-Object -First 1 -ExpandProperty FullName
}
if (!$MinecraftJar) { throw 'Supply the Fabric 1.21.11 client-intermediary.jar using -MinecraftJar.' }
$out = Join-Path $root 'assets\hybrid'
$deps = Get-ChildItem $Libraries -Recurse -Filter '*.jar' | Where-Object {
    $_.Name -match '^(guava|datafixerupper|brigadier|fastutil|joml|authlib|slf4j-api|lwjgl-glfw|lwjgl)-[0-9]' -and $_.Name -notmatch 'natives'
} | Sort-Object Name -Descending | Select-Object -ExpandProperty FullName
$cp = (@($MinecraftJar, $out) + @($deps)) -join ';'
& javac --release 21 -proc:none -g:none -encoding UTF-8 -cp $cp -d $out `
    (Join-Path $root 'src\bridge\AutoClickerTimingState.java') `
    (Join-Path $root 'src\bridge\V421Timing.java') `
    (Join-Path $root 'src\bridge\V421Motion.java') `
    (Join-Path $root 'src\bridge\V421Rotation.java') `
    (Join-Path $root 'src\bridge\V421Game.java')
if ($LASTEXITCODE) { throw 'V421 Fabric 1.21.11 adapter compilation failed' }
(Get-Item (Join-Path $root 'assets.rc')).LastWriteTime = Get-Date
