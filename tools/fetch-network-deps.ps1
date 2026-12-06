# Fetches the pinned network dependency sources into third_party/ (build-no-tests.cmd builds them).
$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$dependencies=@(
  @{Name='GameNetworkingSockets';Url='https://github.com/ValveSoftware/GameNetworkingSockets.git';Revision='d534c19aa760df3fb75fd20db13ba1932b8a5463'},
  @{Name='protobuf';Url='https://github.com/protocolbuffers/protobuf.git';Revision='f0dc78d7e6e331b8c6bb2d5283e06aa26883ca7c'}
)
foreach($dependency in $dependencies){
  $destination=Join-Path "$root/third_party" $dependency.Name
  if(!(Test-Path -LiteralPath $destination)){
    & git init $destination
    & git -C $destination remote add origin $dependency.Url
    & git -C $destination fetch --depth 1 origin $dependency.Revision
    if($LASTEXITCODE){throw "Cannot fetch $($dependency.Name)"}
    & git -C $destination checkout --detach FETCH_HEAD
    if($LASTEXITCODE){throw "Cannot check out $($dependency.Name)"}
  }
  $actual=(& git -C $destination rev-parse HEAD).Trim()
  if($actual -ne $dependency.Revision){throw "Unexpected $($dependency.Name) revision; expected $($dependency.Revision), found $actual"}
}
