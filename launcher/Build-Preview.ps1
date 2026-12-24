param([string]$Gradle = '.\gradlew.bat', [string]$Dll = '../build/local-test/1.21.11/Onestep-TEST.dll')
$ErrorActionPreference='Stop'
Push-Location $PSScriptRoot
try {
    if (!(Test-Path -LiteralPath $Dll -PathType Leaf)) { throw 'Build the 1.21.11 local test DLL first.' }
    & $Gradle classes verifyUpdates
    if ($LASTEXITCODE) { throw 'Compilation or verification failed.' }
    if (!(Test-Path build/preview.key)) {
        & java -cp build/classes/java/main one.Publish keys build/preview
        if ($LASTEXITCODE) { throw 'Preview key generation failed.' }
    }
    $serial = (Get-Item -LiteralPath $Dll).LastWriteTimeUtc.Ticks
    & java -cp build/classes/java/main one.Publish build/preview.key build/preview-feed 1.21.11 $serial dev.1 $Dll preview-notes.txt
    if ($LASTEXITCODE) { throw 'Signing failed.' }
    & $Gradle jar '-PpublicKey=build/preview.der'
    if ($LASTEXITCODE) { throw 'Packaging failed.' }
} finally { Pop-Location }
