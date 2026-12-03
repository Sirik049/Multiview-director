[CmdletBinding()]
param(
    [string]$ReleaseZip = 'C:\OBS-Dev\MultiviewDirector-Public\Multiview_Director_0.15.0-beta.1_Windows-x64.zip',
    [string]$OutputDirectory = 'C:\OBS-Dev\MultiviewDirector-Public',
    [string]$ISCC
)
$ErrorActionPreference = 'Stop'
$expectedZip = '922ad8e5468a437045a0905c5395042a13488c2b89b32dc2c98535ea4e228c9a'
$expectedDll = '96e6a3b2a74ee140c72a4a546da4a47cca7278992e6914174136359b63eaa65d'
if ((Get-FileHash -LiteralPath $ReleaseZip -Algorithm SHA256).Hash -ne $expectedZip) {
    throw 'Release ZIP SHA-256 does not match the verified public beta. No build performed.'
}
if (-not $ISCC) {
    $cmd = Get-Command ISCC.exe -ErrorAction SilentlyContinue
    if ($cmd) { $ISCC = $cmd.Source }
    else {
        $candidates = foreach ($base in @($env:ProgramFiles, ${env:ProgramFiles(x86)}, "$env:LOCALAPPDATA\Programs")) {
            if ($base) { foreach ($version in @('Inno Setup 6', 'Inno Setup 7')) { Join-Path $base "$version\ISCC.exe" } }
        }
        $ISCC = $candidates | Where-Object { Test-Path -LiteralPath $_ -PathType Leaf } | Select-Object -First 1
    }
}
if (-not $ISCC -or -not (Test-Path -LiteralPath $ISCC -PathType Leaf)) {
    throw 'ISCC.exe not found. Install Inno Setup 6.3+ or 7, or specify -ISCC with the full compiler path.'
}
$OutputDirectory = [IO.Path]::GetFullPath($OutputDirectory)
New-Item -ItemType Directory -Path $OutputDirectory -Force | Out-Null
$stage = Join-Path ([IO.Path]::GetTempPath()) ('MDV-Setup-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $stage | Out-Null
try {
    $payload = Join-Path $stage 'payload'
    Expand-Archive -LiteralPath $ReleaseZip -DestinationPath $payload
    $entries = @(Get-Content -LiteralPath (Join-Path $payload 'SHA256SUMS.txt') | Where-Object { $_.Trim() })
    if ($entries.Count -ne 10) { throw 'Unexpected release manifest count.' }
    foreach ($line in $entries) {
        if ($line -notmatch '^([a-fA-F0-9]{64})\s+(.+)$') { throw 'Invalid checksum entry.' }
        $expected = $Matches[1]; $relative = $Matches[2]
        if ((Get-FileHash -LiteralPath (Join-Path $payload $relative) -Algorithm SHA256).Hash -ne $expected) { throw "Checksum mismatch: $relative" }
    }
    foreach ($relative in @('OBS32\multiview-director\bin\64bit\multiview-director.dll','OBS33\multiview-director\multiview-director.dll')) {
        if ((Get-FileHash -LiteralPath (Join-Path $payload $relative)).Hash -ne $expectedDll) { throw "Unexpected DLL: $relative" }
    }
    Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'MultiviewDirector.iss') -Destination $stage
    Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'assets') -Destination $stage -Recurse
    $exe = Join-Path $OutputDirectory 'Multiview_Director_0.15.0-beta.1_Windows-x64_Setup-r2.exe'
    if (Test-Path -LiteralPath $exe) { throw "Output already exists: $exe. Move the previous test build before rebuilding." }
    & $ISCC "/O$OutputDirectory" (Join-Path $stage 'MultiviewDirector.iss')
    if ($LASTEXITCODE -ne 0 -or -not (Test-Path -LiteralPath $exe -PathType Leaf)) { throw "Inno Setup build failed (exit $LASTEXITCODE)." }
    $hash = (Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash.ToLowerInvariant()
    "$hash  $(Split-Path $exe -Leaf)" | Set-Content -LiteralPath "$exe.sha256" -Encoding ASCII
    Get-Item -LiteralPath $exe
    Get-Content -LiteralPath "$exe.sha256"
    Write-Host 'TEST BUILD ONLY: test install, uninstall, reinstall and antivirus before publishing.'
}
finally {
    Remove-Item -LiteralPath $stage -Recurse -Force
}
