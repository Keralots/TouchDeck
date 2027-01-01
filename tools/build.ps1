# Builds one board with the toolchain it needs and keeps the result.
#
#   powershell -File tools\build.ps1 jc3248w535
#   powershell -File tools\build.ps1 viewe_s31_43 -t upload --upload-port COM14
#
# Envs of platformio-s31.ini need Arduino 4: PlatformIO Core 6.2 and a core dir of
# their own, the two platforms break each other's packages in a shared one.
# The next build may wipe .pio\build, so the image is copied to .pio\out\<env>\.
param(
  [Parameter(Mandatory = $true)][string]$Env_,
  [Parameter(ValueFromRemainingArguments = $true)][string[]]$Rest
)
$repo = Split-Path -Parent $PSScriptRoot
$has = { param($ini) Select-String -Path (Join-Path $repo $ini) -SimpleMatch "[env:$Env_]" -Quiet }
if (& $has 'platformio-s31.ini') {
  $pio = "$HOME\.platformio-core4-venv\Scripts\pio.exe"
  $core = "$HOME\.platformio-core4"
  $ini = 'platformio-s31.ini'
  $build = '.pio\s31\build'
} elseif (& $has 'platformio.ini') {
  $pio = "$HOME\.platformio\penv\Scripts\pio.exe"
  $core = "$HOME\.platformio-pioarduino"
  $ini = 'platformio.ini'
  $build = '.pio\build'
} else {
  Write-Host "No env $Env_"
  exit 1
}
if (-not (Test-Path $pio)) {
  Write-Host "Missing: $pio"
  exit 1
}
$env:PLATFORMIO_CORE_DIR = $core
Remove-Item Env:MSYSTEM -ErrorAction SilentlyContinue  # the installer refuses Git Bash

Push-Location $repo
try {
  & $pio run -c $ini -e $Env_ @Rest
  $code = $LASTEXITCODE
  $out = ".pio\out\$Env_"
  Remove-Item $out -Recurse -Force -ErrorAction SilentlyContinue  # never an older image after a failed build
  if ($code -eq 0 -and (Test-Path "$build\$Env_\firmware.bin")) {
    New-Item -ItemType Directory -Force $out | Out-Null
    Copy-Item "$build\$Env_\firmware*.bin", "$build\$Env_\firmware.elf" $out
    Write-Host "Kept: $out"
  }
  exit $code
} finally {
  Pop-Location
}
