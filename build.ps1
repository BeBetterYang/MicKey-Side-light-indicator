param([string]$Zig = "zig")
$ErrorActionPreference = "Stop"
$compiler=(Get-Command $Zig -CommandType Application).Source
Push-Location $PSScriptRoot
try {
    & $compiler rc /fo app.res app.rc
    if ($LASTEXITCODE -ne 0) {throw "Resource compilation failed"}
    & $compiler cc -target x86_64-windows-gnu -O2 -fno-exceptions -fno-rtti -std=c++17 -municode '-Wl,--subsystem,windows' -Wall -s main.cpp app.res -luser32 -lgdi32 -lshell32 -lole32 -luuid -ladvapi32 -lwinmm -lhid -lsetupapi -lcomctl32 -o MicScrollLockLed.exe
    if ($LASTEXITCODE -ne 0) {throw "Build failed"}
    $result=Start-Process -FilePath "$PSScriptRoot\MicScrollLockLed.exe" -ArgumentList "--self-test" -WindowStyle Hidden -Wait -PassThru
    if ($result.ExitCode -ne 0) {throw "Self-test error $($result.ExitCode)"}
    Get-FileHash -LiteralPath "$PSScriptRoot\MicScrollLockLed.exe"
} finally {
    Pop-Location
}
