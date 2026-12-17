param(
    [ValidateSet('1.21.1', '1.21.4', '1.21.8', '1.21.11', '26.1', '26.1.1', '26.1.2')]
    [string]$MinecraftVersion = '1.21.11',
    [switch]$CompilerCache,
    [switch]$Timing
)

$ErrorActionPreference = 'Stop'

$projectRoot = Split-Path -Parent $PSScriptRoot
$releaseBuilder = Join-Path $PSScriptRoot 'Build-Release.ps1'
$relativeOutput = if ($MinecraftVersion -eq '1.21.1') { 'build\Onestep.dll' } else { "build\minecraft\$MinecraftVersion\Onestep.dll" }
$output = Join-Path $projectRoot $relativeOutput
$backup = $null

# Keep MSBuild's per-target .obj/PCH files so it can compile only stale sources.
# Moving the DLL forces a fresh link while leaving the incremental build cache intact.
if (Test-Path -LiteralPath $output) {
    $stamp = Get-Date -Format 'yyyyMMdd-HHmmss-fff'
    $backup = "$output.previous-$stamp"
    Move-Item -LiteralPath $output -Destination $backup
}

try {
    $releaseArgs = @{ MinecraftVersion = $MinecraftVersion; SkipSign = $true }
    if ($CompilerCache) { $releaseArgs['CompilerCache'] = $true }
    if ($Timing) { $releaseArgs['Timing'] = $true }
    & $releaseBuilder @releaseArgs
}
catch {
    if ($backup -and (Test-Path -LiteralPath $backup)) {
        if (Test-Path -LiteralPath $output) {
            $stamp = Get-Date -Format 'yyyyMMdd-HHmmss-fff'
            Move-Item -LiteralPath $output -Destination "$output.failed-$stamp"
        }
        Move-Item -LiteralPath $backup -Destination $output
        Write-Warning "Derleme başarısız; önceki DLL geri yüklendi: $output"
    }
    throw
}

if ($backup) {
    Write-Host "Önceki DLL yedek olarak korundu: $backup"
}
