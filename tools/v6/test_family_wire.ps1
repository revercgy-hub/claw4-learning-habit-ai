# Windows host-only regression. Uses a built Next.js checkout and throwaway data.
param(
    [Parameter(Mandatory)][string]$Accelerator,
    [Parameter(Mandatory)][string]$Python,
    [Parameter(Mandatory)][string]$Zig
)
$ErrorActionPreference = 'Stop'
$acceleratorRoot = (Resolve-Path $Accelerator).Path
$py = (Resolve-Path $Python).Path
$compiler = (Resolve-Path $Zig).Path
if (!(Test-Path "$acceleratorRoot/.next/BUILD_ID")) { throw 'Build the accelerator checkout first' }
$work = Join-Path ([IO.Path]::GetTempPath()) ("claw4-family-" + [guid]::NewGuid())
New-Item -ItemType Directory -Path $work | Out-Null
$exe = Join-Path $work 'accelerator_tests.exe'
$oldRepo = $env:CLAW4_TEST_ACCELERATOR_REPO
$oldProbe = $env:CLAW4_TEST_ACCELERATOR_EXE
Push-Location "$PSScriptRoot/../.."
try {
    $sources = (Get-ChildItem firmware/main/accelerator/*.cpp).FullName
    & $compiler c++ -std=c++17 -Ifirmware/main -Ifirmware/tests @sources firmware/tests/unit/accelerator/accelerator_tests.cpp -o $exe
    if ($LASTEXITCODE) { throw 'C++ build failed' }
    & $exe
    if ($LASTEXITCODE) { throw 'Accelerator unit tests failed' }
    $env:CLAW4_TEST_ACCELERATOR_REPO = $acceleratorRoot
    $env:CLAW4_TEST_ACCELERATOR_EXE = $exe
    & $py -m pytest -q backend/tests
    if ($LASTEXITCODE) { throw 'Backend or device wire tests failed' }
} finally {
    Pop-Location
    $env:CLAW4_TEST_ACCELERATOR_REPO = $oldRepo
    $env:CLAW4_TEST_ACCELERATOR_EXE = $oldProbe
    foreach ($file in @($exe, (Join-Path $work 'accelerator_tests.pdb'))) {
        if (Test-Path -LiteralPath $file) { Remove-Item -LiteralPath $file }
    }
    if (!(Get-ChildItem -Force -LiteralPath $work)) { Remove-Item -LiteralPath $work }
}
