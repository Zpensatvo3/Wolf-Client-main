param(
    [Parameter(Mandatory)][ValidatePattern('^(0|[1-9][0-9]{0,4})([.](0|[1-9][0-9]{0,4})){2}$')][string]$Version,
    [ValidateSet('1.21.1','1.21.4','1.21.8','1.21.11','26.1','26.1.1','26.1.2')][string]$Game='1.21.11',
    [string]$Notes='release-notes.txt',
    [switch]$Build
)
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
$repo='Zpensatvo3/Wolf-Client-main'
$feed="https://github.com/$repo/releases/download/"
$tag="onestep-fabric-$Game"
$key=Join-Path $env:LOCALAPPDATA 'OneStep/Signing/production'
Push-Location $PSScriptRoot
try {
    if ((Get-FileHash "$key.der").Hash -ne '71A62CA1C698D6AD31323C213B9BE486A84AF11153D0904FB3C31599C2CA39BA') { throw 'Unexpected public key.' }
    if (!(Get-Content -LiteralPath $Notes -Raw).Trim()) { throw 'Please supply release notes.' }
    if ($Build) { & ../scripts/Build-Release.ps1 -MinecraftVersion $Game -SkipSign }
    $dll=if($Game -eq '1.21.1'){'../build/Onestep.dll'}else{"../build/minecraft/$Game/Onestep.dll"}
    & ./gradlew.bat verifyUpdates --quiet
    if ($LASTEXITCODE) { throw 'Update tests failed.' }
    $hash=(Get-FileHash -LiteralPath $dll).Hash.ToLowerInvariant()
    $serial=[DateTimeOffset]::UtcNow.ToUnixTimeMilliseconds()
    $stage="build/publish/$serial"
    $existing=gh api --paginate "repos/$repo/releases?per_page=100" --jq '.[].tag_name' | Where-Object { $_ -eq $tag }
    if ($existing) {
        gh release download $tag -R $repo -p latest.bin -D "$stage/previous"
    }
    $historyArgs=@()
    if ($existing) { $historyArgs=@("$stage/previous/latest.bin","$key.der") }
    & java -cp build/classes/java/main one.Publish "$key.key" $stage $Game $serial $Version $dll $Notes @historyArgs
    $dir="$stage/$Game"
    $base=([uri](Resolve-Path $stage).Path).AbsoluteUri+'/'
    $cp='build/classes/java/main;build/classes/java/test;build/resources/main'
    & java -cp $cp one.CheckRelease $base "$key.der" $Game $hash $Version
    if (!$existing) {
        gh release create $tag "$dir/$hash.dll" "$dir/latest.bin" --repo $repo --title "OneStep Fabric $Game" --notes-file $Notes --latest=false
    } else {
        $assets=gh release view $tag --repo $repo --json assets --jq '.assets[].name'
        if ($assets -notcontains "$hash.dll") { gh release upload $tag "$dir/$hash.dll" --repo $repo }
        try {
            gh release upload $tag "$dir/latest.bin" --repo $repo --clobber
        } catch {
            if (Test-Path "$stage/previous/latest.bin") {
                gh release upload $tag "$stage/previous/latest.bin" --repo $repo --clobber
            }
            throw
        }
        gh release edit $tag --repo $repo --notes-file $Notes
    }
    & java -cp $cp one.CheckRelease $feed "$key.der" $Game $hash $Version
} finally { Pop-Location }
