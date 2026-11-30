param(
    [Parameter(Mandatory)][string]$OutputDir,
    [Parameter(Mandatory)][string]$BuildDir
)

$ErrorActionPreference = 'Stop'
$app = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$destination = [IO.Path]::GetFullPath($OutputDir)
$build = [IO.Path]::GetFullPath($BuildDir)
if (Test-Path -LiteralPath $build) {
    throw "Choose a new build directory: $build"
}
foreach ($file in 'local.conf', 'keys/dryspool-signing.pem', 'vendor/st25rx00/CMakeLists.txt') {
    if (-not (Test-Path -LiteralPath (Join-Path $app $file))) {
        throw "Missing firmware/$file. See the firmware setup guide."
    }
}
$v = Get-Content -Raw (Join-Path $app VERSION) | ConvertFrom-StringData
$version = "$($v.VERSION_MAJOR).$($v.VERSION_MINOR).$($v.PATCHLEVEL)"
if ($v.EXTRAVERSION) { $version += "-$($v.EXTRAVERSION)" }
$version += "+$($v.VERSION_TWEAK)"
$release = Join-Path $destination $version
if (Test-Path -LiteralPath $release) { throw "Release directory already exists: $release" }

Push-Location $app
try {
    $zephyr = & west list zephyr -f '{abspath}'
    if ($LASTEXITCODE -ne 0) { throw 'Run in an nRF Connect SDK v3.4.0 environment.' }
    $env:ZEPHYR_BASE = "$zephyr".Trim()
    & west build --sysbuild -b nrf7002dk/nrf5340/cpuapp/ns -d $build $app -- `
        '-DDRYSPOOL_TRANSPORT=mqtt' '-DEXTRA_CONF_FILE=local.conf;config/nfc.conf;config/nfc-scale.conf' `
        '-DEXTRA_DTC_OVERLAY_FILE=config/nfc.overlay'
    if ($LASTEXITCODE -ne 0) { throw 'Firmware build failed.' }
    $zephyrOutput = Join-Path $build 'firmware/zephyr'
    $config = Get-Content (Join-Path $zephyrOutput '.config')
    foreach ($line in @("CONFIG_MCUBOOT_IMGTOOL_SIGN_VERSION=`"$version`"",
                        "CONFIG_MEMFAULT_NCS_FW_VERSION=`"$version`"",
                        'CONFIG_DRYSPOOL_MQTT_PUSH=y', 'CONFIG_DRYSPOOL_NFC_WEIGHT_TRIGGER=y',
                        'CONFIG_SAMPLE_MEMFAULT_FOTA=y')) {
        if ($config -cnotcontains $line) { throw "Unexpected release configuration: expected $line" }
    }
    if (-not ($config -cmatch '^CONFIG_MEMFAULT_NCS_PROJECT_KEY="[^"]+"$')) {
        throw 'Memfault project key is missing. Check firmware/local.conf.'
    }
    & (Join-Path $PSScriptRoot 'verify_release.ps1') -BuildDir $build
    New-Item -ItemType Directory -Force -Path $destination | Out-Null
    New-Item -ItemType Directory -Path $release | Out-Null
    $files = 'zephyr.signed.bin', 'zephyr.elf'
    try {
        foreach ($file in $files) {
            [IO.File]::Copy((Join-Path $zephyrOutput $file), (Join-Path $release $file))
        }
    } catch {
        foreach ($file in $files) { [IO.File]::Delete((Join-Path $release $file)) }
        [IO.Directory]::Delete($release)
        throw
    }
    Write-Host "Verified release $version saved to $release"
} finally {
    Pop-Location
}
