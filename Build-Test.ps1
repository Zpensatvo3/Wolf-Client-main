param(
    [ValidateSet('1.21.1', '1.21.4', '1.21.8', '1.21.11', '26.1', '26.1.1', '26.1.2')]
    [string]$MinecraftVersion = '1.21.11'
)
$ErrorActionPreference = 'Stop'
$msbuildCandidates = @(
    'C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\MSBuild\Current\Bin\MSBuild.exe',
    'C:\Program Files\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe',
    'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\MSBuild\Current\Bin\MSBuild.exe'
)
$msbuild = $msbuildCandidates | Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1
if (-not $msbuild) {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (Test-Path -LiteralPath $vswhere) {
        $msbuild = & $vswhere -latest -products '*' -requires Microsoft.Component.MSBuild -find 'MSBuild\**\Bin\MSBuild.exe' | Select-Object -First 1
    }
}
if (-not $msbuild) { throw 'MSBuild bulunamadi. Visual Studio C++ Build Tools kurulumunu kontrol et.' }

Push-Location $PSScriptRoot
$backup = $null
$dll = Join-Path $PSScriptRoot "build\local-test\$MinecraftVersion\Onestep-TEST.dll"
try {
    if (Test-Path -LiteralPath $dll) {
        $stamp = Get-Date -Format 'yyyyMMdd-HHmmss-fff'
        $backup = "$dll.previous-$stamp"
        Move-Item -LiteralPath $dll -Destination $backup
    }
    & $msbuild 'OneStep.vcxproj' /m /t:Build /nologo /v:minimal /p:Configuration=Debug /p:Platform=x64 "/p:MinecraftVersion=$MinecraftVersion" /p:LocalTestDll=true
    if ($LASTEXITCODE -ne 0) { throw "Test DLL build failed ($LASTEXITCODE)." }
    if (-not (Test-Path -LiteralPath $dll)) { throw 'Test DLL was not produced.' }
    Write-Host "Local test DLL (Fabric $MinecraftVersion): $dll"
}
catch {
    if ($backup -and (Test-Path -LiteralPath $backup)) {
        Move-Item -LiteralPath $backup -Destination $dll -Force
        Write-Warning "Test derlemesi başarısız; önceki DLL geri yüklendi: $dll"
    }
    throw
}
finally { Pop-Location }
