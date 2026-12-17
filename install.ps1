# Peggle Online - installa la mod su Windows (Steam).
# Uso (PowerShell): & ([scriptblock]::Create((irm https://raw.githubusercontent.com/GiacomoCunardi2005/peggle-online/main/install.ps1))) host
#   oppure ... join [indirizzo.trycloudflare.com]   (senza indirizzo: lo legge dagli appunti)   oppure ... off
param([ValidateSet('host','join','off')][string]$Mode = 'host', [string]$Address = '', [string]$PeggleDir = '')
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
$raw = 'https://raw.githubusercontent.com/GiacomoCunardi2005/peggle-online/main'
$cf  = 'https://github.com/cloudflare/cloudflared/releases/latest/download/cloudflared-windows-amd64.exe'

if (-not $PeggleDir) {
  $steam = (Get-ItemProperty 'HKCU:\Software\Valve\Steam' -ErrorAction SilentlyContinue).SteamPath
  if ($steam) {
    $libs = @($steam) + (Select-String -Path "$steam\steamapps\libraryfolders.vdf" -Pattern '"path"\s+"([^"]+)"' |
      ForEach-Object { $_.Matches[0].Groups[1].Value -replace '\\\\', '\' })
    foreach ($l in $libs) {
      $d = Join-Path $l 'steamapps\common\Peggle Deluxe'
      if (Test-Path "$d\Peggle.exe") { $PeggleDir = $d; break }
    }
  }
}
if (-not $PeggleDir -or -not (Test-Path "$PeggleDir\Peggle.exe")) {
  throw "Peggle Deluxe non trovato. Rilancia aggiungendo: -PeggleDir 'C:\percorso\Peggle Deluxe'"
}
Write-Host "Cartella del gioco: $PeggleDir"
Set-Location $PeggleDir

# Peggle.exe di Steam e' un launcher che contiene il gioco vero: lo usiamo direttamente.
$off = 1855906
if (-not (Test-Path Peggle_steam.exe)) {
  $b = [IO.File]::ReadAllBytes("$PeggleDir\Peggle.exe")
  if ($b.Length -gt $off + 2 -and $b[$off] -eq 0x4D -and $b[$off + 1] -eq 0x5A) {
    Rename-Item Peggle.exe Peggle_steam.exe
    [IO.File]::WriteAllBytes("$PeggleDir\Peggle.exe", $b[$off..($b.Length - 1)])
    Write-Host "Peggle.exe sostituito dal gioco senza launcher (originale in Peggle_steam.exe)"
  }
}

if (-not (Test-Path bass_orig.dll)) { Rename-Item bass.dll bass_orig.dll }
Invoke-WebRequest "$raw/bass.dll" -OutFile bass.dll.new -UseBasicParsing
Move-Item -Force bass.dll.new bass.dll
if (-not (Test-Path cloudflared.exe)) {
  Write-Host "Scarico cloudflared (tunnel Cloudflare, ~55 MB)..."
  Invoke-WebRequest $cf -OutFile cloudflared.exe.new -UseBasicParsing
  Move-Item -Force cloudflared.exe.new cloudflared.exe
}
Unblock-File bass.dll, cloudflared.exe

@"
[online]
; off = gioco normale, host = ospiti tu, join = ti colleghi a un amico
mode=$Mode
; join: indirizzo ...trycloudflare.com dell'amico (vuoto = lo prende dagli appunti)
address=$Address
port=27615
; 1 = Duello e livelli sbloccati senza finire lo Stage 1
sblocca=1
"@ | Set-Content -Encoding ASCII peggle-online.ini

Write-Host ""
Write-Host "Fatto (modalita: $Mode). Avvia Peggle da Steam."
if ($Mode -eq 'host') { Write-Host "Il titolo della finestra mostra l'indirizzo da mandare all'amico (e' gia' negli appunti)." }
if ($Mode -eq 'join' -and -not $Address) { Write-Host "Copia l'indirizzo ...trycloudflare.com che ti manda l'amico: il gioco lo legge dagli appunti." }
Write-Host "Poi entrambi: Duello -> Play a Friend -> Play Now."
