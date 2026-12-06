param([switch]$ConfigureOnly,[ValidateSet('Win32','x64')][string]$Architecture='Win32')
$ErrorActionPreference='Stop'
$env:MSBUILDDISABLENODEREUSE='1'
$root=Split-Path $PSScriptRoot -Parent
$cmake='C:/Program Files/CMake/bin/cmake.exe'
$build="$root/build/network-protobuf"
$prefix="$root/build/network-deps"
if($Architecture -eq 'x64'){$build+='-x64';$prefix+='-x64'}
& $cmake -S "$root/third_party/protobuf" -B $build -G 'Visual Studio 17 2022' -A $Architecture -Dprotobuf_BUILD_TESTS=OFF -Dprotobuf_WITH_ZLIB=OFF -Dprotobuf_MSVC_STATIC_RUNTIME=ON "-DCMAKE_INSTALL_PREFIX=$prefix"
if($LASTEXITCODE){throw 'Protobuf configuration failed'}
if(!$ConfigureOnly){
  & $cmake --build $build --config Release --parallel 4
  if($LASTEXITCODE){throw 'Protobuf build failed'}
  & $cmake --install $build --config Release
  if($LASTEXITCODE){throw 'Protobuf install failed'}
}
