# Usage: make_lib_fix.ps1 <path to lib/esp32s3/libmultinet.a of ESP-SR 1.9.2>
param([Parameter(Mandatory)][string]$Library)
$bin = "$env:USERPROFILE\.platformio\packages\toolchain-xtensa-esp32s3\bin\xtensa-esp32s3-elf"
$lib = (Resolve-Path $Library).Path
Push-Location $PSScriptRoot
& "$bin-ar.exe" x $lib ctc_decoder.c.obj rnnt_decoder.c.obj
& "$bin-objcopy.exe" --redefine-sym malloc=mnpool_ctc_malloc --redefine-sym calloc=mnpool_ctc_calloc --redefine-sym free=mnpool_free ctc_decoder.c.obj ctc_decoder_fixed.o
& "$bin-objcopy.exe" --redefine-sym heap_caps_malloc=mnpool_rnnt_malloc --redefine-sym heap_caps_calloc=mnpool_rnnt_calloc --redefine-sym free=mnpool_free rnnt_decoder.c.obj rnnt_decoder_fixed.o
Remove-Item ctc_decoder.c.obj, rnnt_decoder.c.obj
Pop-Location