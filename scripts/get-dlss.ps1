# Mengunduh nvngx_dlss.dll resmi ke folder instance Minecraft.
#   powershell -ExecutionPolicy Bypass -File scripts\get-dlss.ps1 -Instance "C:\...\Instances\Nama Instance"
# Tambahkan -Development untuk versi pengembang (ada overlay diagnosis dan watermark).
# Dengan menjalankannya, Anda menyetujui lisensi NVIDIA: https://github.com/NVIDIA/DLSS/blob/v310.9.16/LICENSE.txt
param(
    [Parameter(Mandatory = $true)][string]$Instance,
    [switch]$Development
)
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'

if (-not (Test-Path (Join-Path $Instance 'mods'))) { throw "$Instance bukan folder instance (tidak ada folder mods di dalamnya)" }
$variant = if ($Development) { 'dev' } else { 'rel' }
$folder = Join-Path $Instance 'raybridge'
$target = Join-Path $folder 'nvngx_dlss.dll'
$temp = "$target.unduhan"
New-Item -ItemType Directory -Force $folder | Out-Null
Invoke-WebRequest -UseBasicParsing -OutFile $temp `
    "https://raw.githubusercontent.com/NVIDIA/DLSS/v310.9.16/lib/Windows_x86_64/$variant/nvngx_dlss.dll"

# DLSS menolak DLL yang tanda tangannya tidak sah, jadi diperiksa dulu sebelum dipasang.
$signature = Get-AuthenticodeSignature $temp
if ($signature.Status -ne 'Valid' -or $signature.SignerCertificate.Subject -notmatch 'NVIDIA') {
    Remove-Item $temp
    throw "Tanda tangan digital DLL tidak sah: $($signature.Status)"
}
Move-Item -Force $temp $target
Write-Host "nvngx_dlss.dll ($variant) terpasang di $folder"
