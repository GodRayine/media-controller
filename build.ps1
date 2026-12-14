param([ValidateSet("A","B","C","D")] [string]$Variant="D", [switch]$Probe, [switch]$Fixture, [switch]$Integration)
$ErrorActionPreference="Stop"
Push-Location $PSScriptRoot
try {
    foreach ($dir in '.build','output') {
        New-Item -ItemType Directory -Force $dir | Out-Null
    }
    $zig = ".build/compiler/ziglang/zig.exe"
    if (!(Test-Path $zig)) {
        python -m pip install --no-deps --disable-pip-version-check --target .build/compiler ziglang==0.14.1
        if ($LASTEXITCODE) {throw 'Compiler setup failed'}
    }
    $stage = 'ABCD'.IndexOf($Variant)
    $name = if ($Probe -or $stage -lt 3) {".build/probe-$Variant"} else {"output/MediaPanel-2026.4.11.16"}
    $flags = @('-target','x86_64-windows-gnu','-std=c++17','-Os','-nostdlib','-fno-exceptions','-fno-rtti','-Wall','-Wextra','-Werror',
        '-isystem','.build/compiler/ziglang/lib/libc/include/any-windows-any','-Wl,--entry,start','-Wl,--subsystem,windows',
        '-lkernel32','-luser32','-lshell32','-lgdi32','-s',"-DSTAGE=$stage")
    if ($Probe) {$flags += '-DPROBE'}
    if ($Fixture) {
        if ($stage -lt 2) {throw 'Fixture requires panel'}
        $flags += @('-DFIXTURE','-DPROBE','-Wno-unused-function')
        $name='.build/fixture'
    }
    if ($Integration) {
        if ($Fixture -or $stage -lt 2) {throw 'Invalid integration build'}
        $flags += @('-DINTEGRATION','-DPROBE')
        $name='.build/integration'
    }
    if ($stage -ge 3) {$flags += @('-lole32','-lshcore','-ladvapi32')}
    if ($stage -ge 1) {$flags += @('-lapi-ms-win-core-winrt-l1-1-0','-lapi-ms-win-core-winrt-string-l1-1-0')}
    if (!(Test-Path 'src/panel.ico')) { & ./tools/icon.ps1 }
    & $zig rc /fo .build/panel.res src/panel.rc
    if ($LASTEXITCODE) {throw 'Resource compilation failed'}
    & $zig cc src/main.cpp .build/panel.res @flags -o "$name.exe"
    if ($LASTEXITCODE) {throw 'Compilation failed'}
    Get-Item "$name.exe" | Select-Object Name,Length
} finally {Pop-Location}
