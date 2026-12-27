param([string]$Work, [string]$Sdk, [int]$Jobs = 8, [switch]$ConfigureOnly, [switch]$Fresh)
$ErrorActionPreference = 'Stop'
if (!$Work) { $Work = (Resolve-Path "$PSScriptRoot/../../../../..").Path }
if (!$Sdk) { $Sdk = (Resolve-Path "$Work/../rgds-sdk").Path }
$env:RGDS_SDK = $Sdk
$env:RGDS_DEPS = "$Work/deps"
$env:PATH = "$Sdk/tools/bin;$env:PATH"
$cmake = "$Sdk/tools/cmake/data/bin/cmake.exe"
$bin = "$Work/build"
$dest = "$Work/stage/openpal4"
$extra = @(if ($Fresh) { "--fresh" })
& $cmake @extra -G Ninja -S "$PSScriptRoot/.." -B $bin --toolchain "$PSScriptRoot/linux.cmake" -DPAL4_RGDS=ON -DPAL4_RGDS_POINTER_REPLAY=OFF -DPAL4_R36S=ON -DBUILD_TESTING=OFF -DHAVE_LIBATOMIC=OFF -DCMAKE_BUILD_TYPE=Release
if ($LASTEXITCODE) { throw 'Configuration failed' }
if ($ConfigureOnly) {return}
& $cmake --build $bin --target pal4-linux-vulkan -j $Jobs
if ($LASTEXITCODE) { throw 'Build failed' }
New-Item -ItemType Directory -Force "$dest/config/alsa" | Out-Null
& "$Sdk/ziglang/zig.exe" objcopy --strip-all "$bin/vulkan/pal4-linux-vulkan" "$dest/pal4-linux-vulkan"
if ($LASTEXITCODE) {throw 'ELF strip failed'}
foreach ($shader in 'atomic_basic.vert','atomic_basic.frag','combat_oldtv.frag','scene_invert.frag','scene_blur.frag') {
    Copy-Item "$bin/vulkan/$shader.spv" $dest
}
Copy-Item "$PSScriptRoot/../../../../LICENSE","$PSScriptRoot/../../../../docs/THIRD_PARTY_NOTICES.md" $dest
Copy-Item "$PSScriptRoot/README.md" "$dest/README.md"
Copy-Item "$PSScriptRoot/asoundrc" "$dest/config/alsa"
[IO.File]::WriteAllText("$Work/stage/OpenPAL4.sh", [IO.File]::ReadAllText("$PSScriptRoot/OpenPAL4.sh").Replace("`r",""), [Text.UTF8Encoding]::new($false))
Copy-Item "$bin/_deps/pal4_rgds_mixer-src/LICENSE.txt" "$dest/SDL_mixer-LICENSE.txt"
Copy-Item "$bin/_deps/pal4_rgds_mixer-src/src/codecs/minimp3/LICENSE" "$dest/minimp3-LICENSE.txt"
Get-FileHash "$dest/pal4-linux-vulkan"
