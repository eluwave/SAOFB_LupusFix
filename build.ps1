[CmdletBinding()]
param(
    [Parameter(Mandatory)] [string] $Ue4ssSource,
    [Parameter(Mandatory)] [string] $Ue4ssDll,
    [string] $ImGuiSource,
    [string] $FmtSource,
    [string] $TextEditSource,
    [string] $ZydisSource, [string] $MinHookSource
)

$ErrorActionPreference = 'Stop'
$source = (Resolve-Path -LiteralPath $Ue4ssSource).Path
$loader = (Resolve-Path -LiteralPath $Ue4ssDll).Path

$revision = & git.exe -C $source rev-parse --short=8 HEAD
if ($LASTEXITCODE -ne 0 -or $revision -ne '17e30d5c' -or
    -not (Test-Path -LiteralPath (Join-Path $source 'deps/first/Unreal/include/Unreal/UObject.hpp'))) {
    throw 'Use UE4SS source at 17e30d5c with its Unreal submodule initialized.'
}

$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
$visualStudio = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $visualStudio) { throw 'Visual Studio with the MSVC x64 tools is required.' }
$env:Path = "$(Split-Path -Parent $vswhere);$env:Path"
$vcvars = Join-Path $visualStudio 'VC/Auxiliary/Build/vcvars64.bat'
$environment = & cmd.exe /d /c "call `"$vcvars`" >nul && set"
if ($LASTEXITCODE -ne 0) { throw 'Could not initialize the MSVC x64 tools.' }
foreach ($line in $environment) {
    if ($line -match '^([^=]+)=(.*)$') {
        [Environment]::SetEnvironmentVariable($Matches[1], $Matches[2], 'Process')
    }
}

$build = Join-Path $PSScriptRoot 'build'
$dist = Join-Path $PSScriptRoot 'dist'
$package = Join-Path $dist 'LupusFix'
$dlls = Join-Path $package 'dlls'
New-Item -ItemType Directory -Force $build, $dlls | Out-Null

$exports = & dumpbin.exe /nologo /exports $loader
if ($LASTEXITCODE -ne 0) { throw 'Could not read UE4SS DLL exports.' }
$symbols = foreach ($line in $exports) {
    if ($line -match '^\s+\d+\s+[\da-fA-F]+\s+[\da-fA-F]+\s+(\?\S+)') { $Matches[1] }
}
if (-not ($symbols -like '??0CppUserModBase@*') -or -not ($symbols -like '?Realloc@FMemory@*')) {
    throw 'Use the matching UE4SS Shipping x64 DLL.'
}
$definition = Join-Path $build 'UE4SS.def'
$importLibrary = Join-Path $build 'UE4SS.lib'
@('LIBRARY UE4SS.dll', 'EXPORTS') + $symbols | Set-Content -LiteralPath $definition -Encoding Ascii
& lib.exe /nologo /machine:x64 "/def:$definition" "/out:$importLibrary"
if ($LASTEXITCODE -ne 0) { throw 'Could not build the UE4SS import library.' }

function Resolve-Dependency($Path, $Name, $Repository, $Tag, $Header) {
    if ($Path) {
        $checkout = (Resolve-Path -LiteralPath $Path).Path
    } else {
        $checkout = Join-Path $build $Name
        if (-not (Test-Path -LiteralPath $checkout)) {
            & git.exe -c advice.detachedHead=false clone --quiet --depth 1 --branch $Tag $Repository $checkout | Out-Host
            if ($LASTEXITCODE -ne 0) { throw "Could not obtain $Name." }
        }
    }
    if (-not (Test-Path -LiteralPath (Join-Path $checkout $Header))) { throw "$Name does not contain $Header." }
    return $checkout
}

$imgui = Resolve-Dependency $ImGuiSource imgui 'https://github.com/ocornut/imgui.git' 'v1.92.1' 'imgui.h'
$textEdit = Resolve-Dependency $TextEditSource textedit 'https://github.com/UE4SS-RE/ImGuiColorTextEdit.git' 'v1.2.0' 'TextEditor.h'
$fmt = Resolve-Dependency $FmtSource fmt 'https://github.com/fmtlib/fmt.git' '11.2.0' 'include/fmt/format.h'
$zydis = Resolve-Dependency $ZydisSource zydis 'https://github.com/zyantific/zydis.git' 'v4.1.1' 'include/Zydis/Zydis.h'
$zycore = Join-Path $zydis 'dependencies/zycore'
if (-not (Test-Path -LiteralPath (Join-Path $zycore 'include/Zycore/Types.h'))) {
    & git.exe -C $zydis submodule update --init --depth 1 dependencies/zycore
    if ($LASTEXITCODE -ne 0) { throw 'Could not obtain the Zydis Zycore headers.' }
}
$includes = @((Join-Path $source 'UE4SS/include'), $imgui, $textEdit, (Join-Path $fmt 'include'),
    (Join-Path $zydis 'include'), (Join-Path $zycore 'include'))
$includes += 'include/Unreal', 'include/Unreal/Core', 'generated_include' |
    ForEach-Object { Join-Path $source "deps/first/Unreal/$_" }
$includes += Get-ChildItem -LiteralPath (Join-Path $source 'deps/first') -Directory |
    ForEach-Object { Join-Path $_.FullName 'include' } | Where-Object { Test-Path -LiteralPath $_ }
$opts = @('/nologo', '/MD', '/EHsc', '/std:c++latest', '/O2', '/utf-8', '/DUNICODE', '/D_UNICODE',
    '/DUE_BUILD_SHIPPING=1', '/DPLATFORM_WINDOWS', '/DPLATFORM_MICROSOFT', '/DOVERRIDE_PLATFORM_HEADER_NAME=Windows',
    '/DUBT_COMPILED_PLATFORM=Win64', '/DFMT_HEADER_ONLY')
$opts += $includes | ForEach-Object { "/I$_" }


$mh = Resolve-Dependency $MinHookSource minhook 'https://github.com/TsudaKageyu/minhook.git' 'v1.3.4' 'include/MinHook.h'
$opts += "/I$mh/include"
Push-Location -LiteralPath $build
try {


    & cl.exe /nologo /MD /O2 /c "$mh/src/buffer.c" "$mh/src/hook.c" "$mh/src/trampoline.c" "$mh/src/hde/hde64.c"
    if ($LASTEXITCODE) {throw 'MinHook compilation failed'}
    $objects = @('buffer.obj','hook.obj','trampoline.obj','hde64.obj')
    & cl.exe @opts /DTEST ..\main.cpp @objects /Fe:checks.exe
    if ($LASTEXITCODE) {throw 'Test compilation failed'}
    $game=Join-Path (Split-Path (Split-Path $loader)) 'SAOFB-Win64-Shipping.exe'
    if(Test-Path -LiteralPath $game){ & .\checks.exe $game } else { & .\checks.exe }
    if ($LASTEXITCODE) {throw 'Tests failed'}
    & cl.exe @opts /LD ..\main.cpp @objects "/Fe:$dlls/main.dll" /link /IMPLIB:main.lib $importLibrary
    if ($LASTEXITCODE) {throw 'Compilation failed'}
    New-Item -ItemType File -Force -Path (Join-Path $package 'enabled.txt') | Out-Null
    Copy-Item "$mh/LICENSE.txt" "$package/MinHook-LICENSE.txt"
    Copy-Item ../README.md, ../BUILD.md $package
    Compress-Archive -Path $package -DestinationPath "$dist/LupusFix.zip" -Force
} finally {Pop-Location}
