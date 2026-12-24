#Requires -Version 7.4
param([string]$Notes='launcher-notes.txt')
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
Push-Location $PSScriptRoot
try {
    $repo='Zpensatvo3/Wolf-Client-main'
    $tag='onestep-launcher'
    $feed="https://github.com/$repo/releases/download/"
    $key=Join-Path $env:LOCALAPPDATA 'OneStep/Signing/production'
    if ((Get-FileHash "$key.der").Hash -ne '71A62CA1C698D6AD31323C213B9BE486A84AF11153D0904FB3C31599C2CA39BA') { throw 'Unexpected public key' }
    $version=(Get-Content src/main/resources/launcher-version.txt -Raw).Trim()
    if ($version -notmatch '^[0-9]+\.[0-9]+\.[0-9]+$') { throw 'Expected major.minor.patch' }
    if (!(Get-Content -LiteralPath $Notes -Raw).Trim()) { throw 'Missing notes' }
    $existing=gh api --paginate "repos/$repo/releases?per_page=100" --jq '.[].tag_name' | Where-Object { $_ -eq $tag }
    $serial=[DateTimeOffset]::UtcNow.ToUnixTimeMilliseconds()
    $stage="build/publish/$serial"
    $cp='build/classes/java/main;build/classes/java/test;build/resources/main'
    & ./gradlew.bat verifyUpdates verifyLauncher jar "-PpublicKey=$key.der" "-Pfeed=$feed" --quiet
    if ($LASTEXITCODE) {throw 'Build failed'}
    $jar='build/libs/OneStepLauncher.jar'
    $hash=(Get-FileHash $jar).Hash.ToLowerInvariant()
    if ($existing) {
        gh release download $tag -R $repo -p latest.bin -D "$stage/previous"
        & java -cp $cp one.CheckLauncher --previous "$key.der" "$stage/previous/latest.bin" $serial
    }
    & java -cp $cp one.Publish "$key.key" $stage launcher $serial $version $jar $Notes @historyArgs
    $base=([uri](Resolve-Path $stage).Path).AbsoluteUri+'/'
    & java -cp $cp one.CheckLauncher $base "$key.der" $hash
    $dir="$stage/launcher"
    $title="OneStep Launcher $version"
    if (!$existing) {
        gh release create $tag "$dir/$hash.jar" "$dir/latest.bin" $jar --repo $repo --title $title --notes-file $Notes --latest=false
    } else {
        $assets=gh release view $tag --repo $repo --json assets --jq '.assets[].name'
        if ($assets -notcontains "$hash.jar") { gh release upload $tag "$dir/$hash.jar" -R $repo }
        try {
            gh release upload $tag "$dir/latest.bin" -R $repo --clobber
        } catch {
            gh release upload $tag "$stage/previous/latest.bin" -R $repo --clobber
            throw
        }
        gh release upload $tag $jar -R $repo --clobber
        gh release edit $tag -R $repo --title $title --notes-file $Notes
    }
    & java -cp $cp one.CheckLauncher $feed "$key.der" $hash
    curl.exe -fsSL --proto '=https' --proto-redir '=https' "$feed$tag/OneStepLauncher.jar" -o "$stage/OneStepLauncher.jar"
    if ((Get-FileHash "$stage/OneStepLauncher.jar").Hash -ne $hash) { throw 'Public JAR hash mismatch' }
    $out=New-Item -ItemType Directory -Force "build/production/$version"
    Copy-Item -LiteralPath "$stage/OneStepLauncher.jar" -Destination $out.FullName
    Write-Host "Verified $feed$tag/OneStepLauncher.jar"
} finally { Pop-Location }
