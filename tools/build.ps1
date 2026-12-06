# Configures and builds the Free-Volt game executable (Release) and copies
# freevolt.exe, freevolt.pdb and SDL3.dll to the repository root.
param([ValidateSet('Win32','x64')][string]$Architecture='Win32')
$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$env:MSBUILDDISABLENODEREUSE='1'

# Some hosts supply both Path and PATH; MSBuild rejects that environment.
$searchPath=[Environment]::GetEnvironmentVariable('Path','Process')
for($i=0;$i -lt 8 -and $null -ne [Environment]::GetEnvironmentVariable('Path','Process');$i++){
  [Environment]::SetEnvironmentVariable('Path',$null,'Process')
}
[Environment]::SetEnvironmentVariable('Path',$searchPath,'Process')

# Prefer the official CMake install: MSYS-style cmake.exe builds on PATH lack the Visual Studio generators.
$cmake='C:/Program Files/CMake/bin/cmake.exe'
if(!(Test-Path -LiteralPath $cmake)){$cmake=(Get-Command cmake.exe -ErrorAction SilentlyContinue).Source}
if(!$cmake -or !(Test-Path -LiteralPath $cmake)){throw 'CMake not found. Install CMake 3.20+ or add it to PATH.'}

$prefix=if($Architecture -eq 'x64'){'build/network-deps-x64'}else{'build/network-deps'}
$buildDirectory=if($Architecture -eq 'x64'){'build/cmake-x64'}else{'build/cmake-win32'}

# Network dependencies (GameNetworkingSockets + protobuf) are fetched at pinned revisions on first build.
if(!(Test-Path "$root/third_party/GameNetworkingSockets/CMakeLists.txt") -or !(Test-Path "$root/third_party/protobuf/CMakeLists.txt")){
  & powershell -NoProfile -ExecutionPolicy Bypass -File "$PSScriptRoot/fetch-network-deps.ps1"
  if($LASTEXITCODE -ne 0){throw 'Network dependencies could not be fetched'}
}
if(!(Test-Path "$root/$prefix/cmake/protobuf-config.cmake")){
  & powershell -NoProfile -ExecutionPolicy Bypass -File "$PSScriptRoot/build-network-deps.ps1" -Architecture $Architecture
  if($LASTEXITCODE -ne 0){throw 'Network dependency build failed'}
}

Push-Location $root
try{
  & $cmake -S . -B $buildDirectory -G 'Visual Studio 17 2022' -A $Architecture
  if($LASTEXITCODE -ne 0){throw 'CMake configuration failed'}
  & $cmake --build $buildDirectory --config Release --parallel 4 --target freevolt
  if($LASTEXITCODE -ne 0){throw 'CMake build failed'}
}finally{Pop-Location}

$output="$root/$buildDirectory/Release"
$destination=if($Architecture -eq 'x64'){"$root/x64"}else{$root}
New-Item -ItemType Directory -Force -Path $destination | Out-Null
foreach($name in 'freevolt.exe','freevolt.pdb','SDL3.dll'){
  Copy-Item -LiteralPath "$output/$name" -Destination $destination -Force
}
Write-Host "Free-Volt built: $destination\freevolt.exe"
