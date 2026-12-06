# Compile and run the host side checks on the Windows development host.
#
# Two gates, neither needs the iOS SDK or Theos:
#   1. tests/host_headers.c   every public header compiles standalone
#   2. tests/host_path_test.c pure path logic, 41 assertions
#
# The Darwin syscall layer (fs.c / net.c / sysinfo.c) cannot be built here;
# that is what the Ubuntu VM is for.

$ErrorActionPreference = 'Stop'

$root = Split-Path -Parent $PSScriptRoot
$include = Join-Path $root 'include'

$gcc = 'C:\msys64\ucrt64\bin\gcc.exe'
if (-not (Test-Path $gcc)) {
    $cmd = Get-Command gcc -ErrorAction SilentlyContinue
    if (-not $cmd) {
        throw 'no gcc found; install MSYS2, or run these tests inside the Ubuntu VM'
    }
    $gcc = $cmd.Source
}

# Some toolchains on PATH ship older copies of the MSYS2 runtime DLLs and gcc
# then dies with STATUS_ENTRYPOINT_NOT_FOUND. Give gcc its own bin directory
# first so the right DLLs win.
$env:PATH = (Split-Path -Parent $gcc) + ';' + $env:PATH

$common = @('-std=c99', '-Wall', '-Wextra', '-Wpedantic', '-I', $include)

Write-Host '== [1/2] public headers =='
& $gcc @common -fsyntax-only (Join-Path $root 'tests\host_headers.c')
if ($LASTEXITCODE -ne 0) { throw 'header syntax check failed' }
Write-Host 'ok'

Write-Host '== [2/2] path layer unit tests =='
$out = Join-Path $env:TEMP 'echodrive_host_path_test.exe'
& $gcc @common -o $out (Join-Path $root 'daemon\path.c') (Join-Path $root 'tests\host_path_test.c')
if ($LASTEXITCODE -ne 0) { throw 'path layer compile failed' }

& $out
exit $LASTEXITCODE
