# Mengunduh header dan library tautan NVIDIA DLSS SDK dari repositori resmi, untuk membangun library native.
# Dengan menjalankannya, Anda menyetujui lisensi NVIDIA: https://github.com/NVIDIA/DLSS/blob/v310.9.16/LICENSE.txt
param([string]$Destination = (Join-Path $PSScriptRoot '../third_party/dlss'))
$ErrorActionPreference = 'Stop'
$tag = 'v310.9.16'

if (Test-Path (Join-Path $Destination 'include/nvsdk_ngx_vk.h')) {
    Write-Host "DLSS SDK sudah ada di $Destination"
    exit 0
}
git -c advice.detachedHead=false clone --quiet --depth 1 --branch $tag --filter=blob:none --sparse https://github.com/NVIDIA/DLSS.git $Destination
if ($LASTEXITCODE -ne 0) { throw 'git clone gagal' }
git -C $Destination sparse-checkout set include lib/Windows_x86_64/x64
if ($LASTEXITCODE -ne 0) { throw 'git sparse-checkout gagal' }
Write-Host "DLSS SDK $tag siap di $Destination"
