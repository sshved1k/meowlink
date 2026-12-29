$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$metadata = Get-Content -LiteralPath (Join-Path $root 'cmake/cef.json') -Raw | ConvertFrom-Json
$version = $metadata.version
$name = "cef_binary_${version}_windows64"
$expectedSha1 = $metadata.windows64_standard_sha1
$directory = Join-Path $root '.deps'
$archive = Join-Path $directory "$name.tar.xz"
$cefRoot = Join-Path $directory $name

if ((Test-Path "$cefRoot/Release/bootstrap.exe") -and
    (Test-Path "$cefRoot/Release/libcef.dll") -and
    (Test-Path "$cefRoot/cmake/FindCEF.cmake")) {
    Write-Output "CEF $version is already available."
    return
}

New-Item -ItemType Directory -Force $directory | Out-Null
if (!(Test-Path $archive) -or (Get-FileHash $archive -Algorithm SHA1).Hash -ne $expectedSha1) {
    curl.exe --fail --location --retry 2 --output $archive "https://cef-builds.spotifycdn.com/$name.tar.xz"
    if ($LASTEXITCODE -ne 0) { throw 'CEF download failed.' }
}
if ((Get-FileHash $archive -Algorithm SHA1).Hash -ne $expectedSha1) {
    throw 'CEF archive checksum mismatch.'
}

tar.exe -xf $archive -C $directory
if ($LASTEXITCODE -ne 0) { throw 'CEF extraction failed.' }
Write-Output "CEF $version is ready."

