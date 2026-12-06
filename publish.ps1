# Build the game and its two tools on Windows, and lay them out as an
# install. The same thing publish.sh does on Linux, through Visual
# Studio rather than through CMake.
#
#   .\publish.ps1                      a release x64 build
#   .\publish.ps1 -Config Debug
#   .\publish.ps1 -Arch x86
#   .\publish.ps1 -NoSelfContained     tools that need .NET installed
#   .\publish.ps1 -SkipDotnet          the game alone, no .NET needed
#   .\publish.ps1 -NoZip               leave it as a folder
#   .\publish.ps1 -MSBuild <path>      a particular MSBuild.exe
#
# Everything lands in publish\<arch>-<config>, laid out the way the game
# expects to be run: the executable, engine.ini and data\ beside each
# other, because the game asks for its shaders, its fonts and its
# special array next to the executable rather than in the working
# directory.
#
#   irisEng.exe                 the game
#   SDL3.dll                    built from the vendored source by the
#                               solution, and loaded at run time
#   avcodec-*.dll and the rest  the ffmpeg shared build the game links
#   irisEngSettings.exe         the display settings
#   engine.ini                  the install's settings
#   data\shaders                the OpenGL renderer's shaders
#   data\fonts                  the overlay's fonts, and their licence
#   tools\irisEngAiCompiler.exe the AI script and variable compilers
#   irisEng.pdb                 the symbols a minidump needs
#   LICENSE                     the engine's own licence
#   licenses\                    one file per vendored library
#   data\bge_ai_sourcecode_full  the AI sources, in source form
#   compile_ai_sources.bat / .sh compile them into data\
#
# What it cannot put there is the game's own data: the big file and the
# special array are the player's and are named at the end of a run.
#
# The folder is then packaged beside itself as
# irisEng-windows-<config>-<arch>-<version>.zip, with its contents at
# the root of the archive, and the version read out of version.h so
# there is no second place to bump.
#
# Needs Visual Studio with the C++ workload, and the .NET SDK for the
# two tools. ffmpeg's import libraries have to be in
# thirdparty\ffmpeg\x64 or x32, as the build says if they are not.

[CmdletBinding()]
param(
    [ValidateSet('Debug', 'Release', 'DebugWithASAN')]
    [string] $Config = 'Release',

    [ValidateSet('x64', 'x86')]
    [string] $Arch = 'x64',

    [switch] $NoSelfContained,

    [switch] $SkipDotnet,

    [switch] $NoZip,

    [string] $MSBuild
)

$ErrorActionPreference = 'Stop'

$root = $PSScriptRoot
$configLower = $Config.ToLowerInvariant()
$out = Join-Path $root "publish\$Arch-$configLower"

# The .NET side takes Debug or Release and nothing else, so a
# configuration with debug information in it publishes the tools as
# Release.
if ($Config -eq 'Debug') { $dotnetConfig = 'Debug' } else { $dotnetConfig = 'Release' }
$rid = "win-$Arch"
if ($NoSelfContained) { $selfContained = 'false' } else { $selfContained = 'true' }

# The version, out of version.h, which is the one place it lives. Read
# rather than written here, so a release is still one edit.
$versionText = Get-Content (Join-Path $root 'version.h')
$version = @('MAJOR', 'MINOR', 'PATCH') | ForEach-Object {
    $line = $versionText |
        Select-String -Pattern "^#define IRISENG_VERSION_$_\s+(\d+)" |
        Select-Object -First 1
    if (-not $line) {
        Write-Error "version.h has no IRISENG_VERSION_$_"
    }
    $line.Matches[0].Groups[1].Value
}
$version = $version -join '.'

function Say([string] $what) {
    Write-Host ""
    Write-Host "== $what"
}

# ------------------------------------------------------------ MSBuild

# vswhere ships with the installer and is the documented way to find an
# installation; a Developer Command Prompt has MSBuild on the path
# already, which is the other way people get here.
function Find-MSBuild {
    if ($MSBuild) {
        if (-not (Test-Path $MSBuild)) {
            Write-Error "no MSBuild at $MSBuild"
        }
        return $MSBuild
    }

    $onPath = Get-Command msbuild.exe -ErrorAction SilentlyContinue
    if ($onPath) { return $onPath.Source }

    $programFiles = ${env:ProgramFiles(x86)}
    if (-not $programFiles) { $programFiles = $env:ProgramFiles }
    if ($programFiles) {
        $vswhere = Join-Path $programFiles 'Microsoft Visual Studio\Installer\vswhere.exe'
        if (Test-Path $vswhere) {
            $found = & $vswhere -latest -prerelease -products * `
                -requires Microsoft.Component.MSBuild `
                -find 'MSBuild\**\Bin\MSBuild.exe'
            if ($found) { return @($found)[0] }
        }
    }

    Write-Error ("MSBuild was not found. Open a Developer Command " +
        "Prompt, or pass -MSBuild with the path to MSBuild.exe.")
}

$msbuildExe = Find-MSBuild

if (-not $SkipDotnet) {
    if (-not (Get-Command dotnet -ErrorAction SilentlyContinue)) {
        Write-Error ("dotnet is not on the path, so the settings " +
            "application and the AI compiler cannot be built. Install " +
            "the .NET 10 SDK, or pass -SkipDotnet to publish the game " +
            "on its own.")
    }
}

# --------------------------------------------------------------- the game

Say "the game: $Config, $Arch"
Write-Host "   $msbuildExe"

# The solution rather than the project, because the project refers to
# SDL's own and the solution is what builds that first and puts SDL3.dll
# beside the executable. The solution's platform names are x64 and x86;
# the projects call the second one Win32 and the solution maps it.
& $msbuildExe (Join-Path $root 'irisEng.sln') `
    /nologo `
    /m `
    /v:minimal `
    /t:Build `
    "/p:Configuration=$Config" `
    "/p:Platform=$Arch"
if ($LASTEXITCODE -ne 0) {
    Write-Error "the build failed"
}

# Where the binary went is the build's business, not this script's: the
# default output directory has moved between Visual Studio versions and
# differs between the two platforms. So it is found rather than assumed.
#
# Not by timestamp. A second run with nothing to do relinks nothing, so
# a build that is merely up to date leaves an executable older than the
# run that asked for it -- and MSBuild having reported success is what
# says the one on disk is this configuration's. The timestamp is still
# printed, so an executable older than expected is visible rather than
# silently published.
#
# The configuration and the platform are read as whole path components,
# so Debug does not match a DebugWithASAN folder and x86 matches the
# Win32 the projects call it.
$platformNames = @($Arch)
if ($Arch -eq 'x86') { $platformNames += 'Win32' }

$candidates = @(Get-ChildItem -Path $root -Filter 'irisEng.exe' -Recurse -File `
        -ErrorAction SilentlyContinue |
    Where-Object {
        -not $_.FullName.StartsWith($out, [System.StringComparison]::OrdinalIgnoreCase)
    })

$wanted = @($candidates | Where-Object {
        $parts = $_.FullName.Split([System.IO.Path]::DirectorySeparatorChar)
        ($parts -contains $Config) -and
        ($platformNames | Where-Object { $parts -contains $_ })
    })

if ($wanted.Count -gt 0) {
    $exe = $wanted | Sort-Object LastWriteTime -Descending | Select-Object -First 1
}
elseif ($candidates.Count -gt 0) {
    # A layout this script does not recognise. The newest one, and say so.
    $exe = $candidates | Sort-Object LastWriteTime -Descending | Select-Object -First 1
    Write-Host ("   no irisEng.exe under a $Config\$Arch path, so the " +
        "newest one anywhere is being published") -ForegroundColor Yellow
}
else {
    Write-Error ("the build reported success but there is no " +
        "irisEng.exe anywhere under $root -- nothing was published")
}

$built = $exe.Directory.FullName
Write-Host "   $($exe.FullName)"
Write-Host "   built $($exe.LastWriteTime)"

# ------------------------------------------------------------- the layout

Say "laying out $out"

if (Test-Path $out) { Remove-Item -Recurse -Force $out }
New-Item -ItemType Directory -Force -Path $out | Out-Null
New-Item -ItemType Directory -Force -Path (Join-Path $out 'data\shaders') | Out-Null
New-Item -ItemType Directory -Force -Path (Join-Path $out 'data\fonts') | Out-Null
New-Item -ItemType Directory -Force -Path (Join-Path $out 'tools') | Out-Null

Copy-Item $exe.FullName $out -Force
Copy-Item (Join-Path $root 'engine.ini') $out -Force

# The .pdb beside it, so a minidump sent in by a player can be read.
# Without it a dump opens on addresses and nothing else.
$pdb = [IO.Path]::ChangeExtension($exe.FullName, '.pdb')
if (Test-Path $pdb) {
    Copy-Item $pdb $out -Force
    Write-Host ("   irisEng.pdb:  {0:N1} MB" -f ((Get-Item $pdb).Length / 1MB))
} else {
    Write-Warning 'no irisEng.pdb beside the build, so none was published'
}

# Everything the game loads at run time is beside the executable the
# build just made: SDL3.dll from the referenced project, the ffmpeg DLLs
# the project's own post-build step copies there, and the sanitizer's
# runtime in the ASAN configurations. Taking them from there rather than
# naming them means this does not have to be told when that set changes.
$dlls = @(Get-ChildItem -Path $built -Filter '*.dll' -File -ErrorAction SilentlyContinue)
foreach ($dll in $dlls) {
    Copy-Item $dll.FullName $out -Force
}
Write-Host "   $($dlls.Count) DLL(s) from the build"

if (-not ($dlls | Where-Object { $_.Name -eq 'SDL3.dll' })) {
    Write-Host ("   SDL3.dll was not beside the executable, so the " +
        "game will not start from this folder") -ForegroundColor Yellow
}

# The shaders and the fonts, and nothing that only explains them: the
# READMEs beside them are for whoever is working on the engine. The
# fonts' licence is not an explanation and ships with them.
$shaders = @(Get-ChildItem -Path (Join-Path $root 'data\shaders') -File |
    Where-Object { $_.Extension -eq '.vert' -or $_.Extension -eq '.frag' })
foreach ($f in $shaders) {
    Copy-Item $f.FullName (Join-Path $out 'data\shaders') -Force
}

$fonts = @(Get-ChildItem -Path (Join-Path $root 'data\fonts') -File |
    Where-Object { $_.Extension -eq '.ttf' -or $_.Name -eq 'LICENSE.txt' })
foreach ($f in $fonts) {
    Copy-Item $f.FullName (Join-Path $out 'data\fonts') -Force
}

Write-Host "   data\shaders: $($shaders.Count) file(s)"
Write-Host "   data\fonts:   $($fonts.Count) file(s)"

# The licences. The engine's own goes to the root, where a LICENSE is
# looked for; the vendored libraries' go in licenses\ beside it, one
# file per library and each one verbatim.
#
# libjpeg's terms are the LEGAL ISSUES section of its README and it has
# no separate licence file, so the README ships whole rather than being
# sliced. freetype is the author's choice of two licences, so its own
# LICENSE.TXT explaining the choice travels with both texts it names.
# minilzo is GPL v2 "or (at your option) any later version", which the
# root LICENSE is, so it needs no second copy.
$ownLicence = Join-Path $root 'LICENSE'
if (Test-Path $ownLicence) {
    Copy-Item $ownLicence $out -Force
} else {
    Write-Warning 'LICENSE is not there, so the engine''s own licence is missing'
}

if ($Arch -eq 'x64') {
    $ffLic = 'thirdparty\ffmpeg\x64\LICENSE.txt'
} else {
    $ffLic = 'thirdparty\ffmpeg\x32\LICENSE.txt'
}

$licDir = Join-Path $out 'licenses'
New-Item -ItemType Directory -Force -Path $licDir | Out-Null
$licences = [ordered]@{
    'thirdparty\SDL3\LICENSE.txt'            = 'SDL3.txt'
    'thirdparty\freetype\LICENSE.TXT'        = 'freetype.txt'
    'thirdparty\freetype\docs\FTL.TXT'       = 'freetype-FTL.txt'
    'thirdparty\freetype\docs\GPLv2.TXT'     = 'freetype-GPLv2.txt'
    'thirdparty\libpng\LICENSE'              = 'libpng.txt'
    'thirdparty\zlib\LICENSE'                = 'zlib.txt'
    'thirdparty\jpeg-6b\README'              = 'libjpeg.txt'
    $ffLic                                   = 'ffmpeg.txt'
}
$licCount = 0
foreach ($rel in $licences.Keys) {
    $src = Join-Path $root $rel
    if (Test-Path $src) {
        Copy-Item $src (Join-Path $licDir $licences[$rel]) -Force
        $licCount++
    } else {
        Write-Warning "$rel is not there, so licenses\$($licences[$rel]) is missing"
    }
}
Write-Host "   licenses:     $licCount file(s), and LICENSE beside the game"

# The AI sources, and the two scripts that compile them. The scripts go
# beside the executable because that is where they look for data\ and
# tools\, and the sources travel with them so a published install can
# rebuild a behaviour with nothing else fetched.
$aiRel = 'data\bge_ai_sourcecode_full'
$aiSrc = Join-Path $root $aiRel
if (Test-Path $aiSrc) {
    $aiOut = Join-Path $out $aiRel
    New-Item -ItemType Directory -Force -Path (Join-Path $aiOut 'fct') | Out-Null
    New-Item -ItemType Directory -Force -Path (Join-Path $aiOut 'var') | Out-Null
    $fct = @(Get-ChildItem -Path (Join-Path $aiSrc 'fct') -Filter *.fct -File)
    $var = @(Get-ChildItem -Path (Join-Path $aiSrc 'var') -Filter *.var -File)
    foreach ($f in $fct) { Copy-Item $f.FullName (Join-Path $aiOut 'fct') -Force }
    foreach ($f in $var) { Copy-Item $f.FullName (Join-Path $aiOut 'var') -Force }
    foreach ($n in @('keys.tsv', 'behaviours.txt', 'README.md')) {
        $f = Join-Path $aiSrc $n
        if (Test-Path $f) { Copy-Item $f $aiOut -Force }
    }
    foreach ($n in @('compile_ai_sources.sh', 'compile_ai_sources.bat')) {
        $f = Join-Path $root $n
        if (Test-Path $f) { Copy-Item $f $out -Force }
    }
    Write-Host "   $aiRel`: $($fct.Count) behaviour(s), $($var.Count) variable table(s)"
} else {
    Write-Warning "$aiRel is not there, so no AI sources were copied"
}

# -------------------------------------------------------------- the tools

# One file each rather than an executable and a heap of assemblies.
# Self-contained by default: a player changing their resolution should
# not have to install a runtime first, and it costs about 35MB a
# program. -NoSelfContained is the small build for a machine that
# already has .NET.
function Publish-Tool([string] $project, [string] $name, [string] $dest) {
    Say "${name}: $dotnetConfig, $rid, self-contained $selfContained"

    $projectPath = Join-Path $root $project
    & dotnet publish $projectPath `
        -c $dotnetConfig `
        -r $rid `
        "-p:SelfContained=$selfContained" `
        --nologo
    if ($LASTEXITCODE -ne 0) {
        Write-Error "$name did not build"
    }

    $bin = Join-Path (Split-Path -Parent $projectPath) "bin\$dotnetConfig"
    $file = Get-ChildItem -Path $bin -Filter "$name.exe" -Recurse -File `
        -ErrorAction SilentlyContinue |
        Where-Object { $_.FullName -like '*publish*' } |
        Sort-Object LastWriteTime -Descending |
        Select-Object -First 1
    if (-not $file) {
        Write-Error "$name was built but not found to copy"
    }
    Copy-Item $file.FullName $dest -Force
    Write-Host "   $dest\$name.exe"
}

if (-not $SkipDotnet) {
    Publish-Tool 'tools\SettingsApp\SettingsApp.csproj' 'irisEngSettings' $out
    Publish-Tool 'tools\AiCompiler\BgeAi.Cli\BgeAi.Cli.csproj' `
        'irisEngAiCompiler' (Join-Path $out 'tools')
}
else {
    Say "skipping the .NET programs"
}

# ------------------------------------------------------------- the archive

# The contents at the root of the archive rather than the folder
# itself, so unpacking it over an install replaces the install.
# Compress-Archive is in PowerShell itself, so there is nothing to
# install for this.
if (-not $NoZip) {
    $archive = Join-Path $root ("publish\irisEng-windows-$configLower-$Arch-$version.zip")
    Say "packaging $archive"
    if (Test-Path $archive) { Remove-Item -Force $archive }
    Compress-Archive -Path (Join-Path $out '*') -DestinationPath $archive `
        -CompressionLevel Optimal
    if (-not (Test-Path $archive)) {
        Write-Error "$archive was not written"
    }
    Write-Host "   $((Get-Item $archive).Length) bytes"
}

# --------------------------------------------------------------- the word

Say $out
Write-Host ""
Write-Host "   The game's own data is not here and cannot be: put the big"
Write-Host "   file and the special array named in engine.ini -- by default"
Write-Host "   sally_clean.bf and jade.spe -- beside the executable."
Write-Host ""
Write-Host "   data\ is also the sideload folder, so a compiled .ofc or .ova"
Write-Host "   dropped there is loaded in place of the one in the big file."
Write-Host ""
