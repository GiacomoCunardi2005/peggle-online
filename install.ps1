# Peggle Online - installa la mod su Windows (Steam).
# Uso: doppio clic su Installa-Peggle-Online.cmd, oppure in PowerShell:
#   irm https://raw.githubusercontent.com/GiacomoCunardi2005/peggle-online/v4.0/install.ps1 | iex
# Tutto viene scaricato e verificato (SHA-256) prima di toccare i file del gioco.
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
$tag  = 'v4.0'
$base = "https://github.com/GiacomoCunardi2005/peggle-online/releases/download/$tag"
$cf   = 'https://github.com/cloudflare/cloudflared/releases/download/2026.12.2/cloudflared-windows-amd64.exe'
$SHA_STEAM    = 'd37a37e305e468dc48fd88eeb4e1056a086881e1be14f66f3590c99a88c44d4c'
$SHA_EXE_102  = '5cb305a61506065978b4befd619662523cb1a934c9bcbcfcf51c7042241122fa'
$SHA_GAME_102 = '020c9c6a64cd3dc3b5106a8cd503100313089dbc77e28022139683c7065d9bc3'
$SHA_BASSORIG = '3627adef7e04dd7aa9b8e116d0afc11dcee40d0e09d573210a4f86bdc81a80b6'
$SHA_GAME     = 'fb5236ffd85fae4c66378d0367d01fed4230b9d4db73d24dff754e9919177a13'
$SHA_BASS     = '0a12ba7261d1884d5ea92651d17e67fb4c41a3c97efce0909719c2cafb9f2c36'
$SHA_LAUNCHER = '36d7789b31e4cbc3aba0bc69a0a965b0f5d21d31a92f85745ccc351d548c5b73'
$SHA_DDRAW    = '85e0f7d530dfda134793a57cb3e76b0287dcc96892ee57162dd68f47283b03a9'   # cnc-ddraw 7.1.0.0 (upscaling FSR)
$SHA_FSR      = '5e4f814de1f7cb5b1ddae857e325fcfcc1868798a03ea782cf06106503ef2c7e'
$SHA_FSR1     = '714aefb863d42e21d876dde55b8c2c6748773426ffe6393e36a25b6d6c6e0de8'
$SHA_CF       = '6957105acaf646bd45a85f651057bde93738a7124dc41d6324f8abfe530a7264'
$off = 1855906   # il gioco vero dentro il Peggle.exe di Steam

function Fail($msg) { Write-Host ""; Write-Host "ERRORE: $msg" -ForegroundColor Red; Write-Host "Nessun file del gioco e' stato modificato."; throw "installazione interrotta" }
function Sha($p) { if (Test-Path -LiteralPath $p) { (Get-FileHash -LiteralPath $p -Algorithm SHA256).Hash.ToLower() } else { '' } }

$dir = $env:PEGGLE_DIR
if (-not $dir) {
  $steam = (Get-ItemProperty 'HKCU:\Software\Valve\Steam' -ErrorAction SilentlyContinue).SteamPath
  if ($steam) {
    $libs = @($steam) + (Select-String -Path "$steam\steamapps\libraryfolders.vdf" -Pattern '"path"\s+"([^"]+)"' |
      ForEach-Object { $_.Matches[0].Groups[1].Value -replace '\\\\', '\' })
    foreach ($l in $libs) {
      $d = Join-Path $l 'steamapps\common\Peggle Deluxe'
      if (Test-Path "$d\Peggle.exe") { $dir = $d; break }
    }
  }
}
if (-not $dir -or -not (Test-Path "$dir\Peggle.exe")) { Fail "Peggle Deluxe (Steam) non trovato." }
Write-Host "Cartella del gioco: $dir"
Set-Location -LiteralPath $dir

function IsMod($p) { (Test-Path -LiteralPath $p) -and ([Text.Encoding]::GetEncoding(28591).GetString([IO.File]::ReadAllBytes((Resolve-Path -LiteralPath $p))) -match 'peggle-online|PeggleOnline') }
if (-not (IsMod "Peggle.exe")) { $gameExe = "Peggle.exe" }
elseif (Test-Path "Peggle_steam.exe") { $gameExe = "Peggle_steam.exe" }
else { Fail "Peggle.exe originale non trovato. Verifica i file del gioco su Steam e riprova." }

$gameHash = Sha $gameExe
$expectedGame = ''
switch ($gameHash) {
  $SHA_STEAM { $expectedGame = $SHA_GAME }
  $SHA_EXE_102 { $expectedGame = $SHA_GAME_102 }
  $SHA_GAME_102 { $expectedGame = $SHA_GAME_102; $off = 0 }
  default {
    Write-Host "ATTENZIONE: versione di Peggle non riconosciuta (SHA-256 $gameHash)." -ForegroundColor Yellow
    Write-Host "  Installo lo stesso; la modalita' online resta spenta."
  }
}
if ((Sha "bass_orig.dll") -eq $SHA_BASSORIG -or (Sha "bass.dll") -eq $SHA_BASSORIG) { }
elseif ($gameHash -ne $SHA_STEAM -and ((Test-Path "bass_orig.dll") -or ((Test-Path "bass.dll") -and -not (IsMod "bass.dll")))) { }
else { Fail "bass.dll originale non trovata. Verifica i file del gioco su Steam e riprova." }

$tmp = Join-Path $dir (".peggle-online-" + [guid]::NewGuid().ToString('N').Substring(0, 8))
New-Item -ItemType Directory -Path $tmp | Out-Null
try {
  function Get-Checked($url, $name, $sha) {
    Write-Host "Scarico $name..."
    try { Invoke-WebRequest $url -OutFile (Join-Path $tmp $name) -UseBasicParsing } catch { Fail "download di $name non riuscito (connessione?)" }
    if ((Sha (Join-Path $tmp $name)) -ne $sha) { Fail "$name scaricato non e' quello atteso" }
  }
  $b = [IO.File]::ReadAllBytes((Join-Path $dir $gameExe))
  if (-not $expectedGame) {   # il gioco vero e' il secondo eseguibile dentro quello di Steam (o il file intero, senza DRM)
    $txt = [Text.Encoding]::GetEncoding(28591).GetString($b)
    $off = $txt.IndexOf("MZ" + [char]0x90 + [char]0 + [char]3 + [char]0 + [char]0 + [char]0, 1, [StringComparison]::Ordinal)
    if ($off -lt 0) { $off = 0 }
  }
  $g = New-Object byte[] ($b.Length - $off); [Array]::Copy($b, $off, $g, 0, $g.Length)
  [IO.File]::WriteAllBytes((Join-Path $tmp "PeggleGame.exe"), $g)
  if ($expectedGame) { if ((Sha (Join-Path $tmp "PeggleGame.exe")) -ne $expectedGame) { Fail "estrazione del gioco non riuscita" } }
  elseif ($g[0] -ne 0x4D -or $g[1] -ne 0x5A) { Fail "estrazione del gioco non riuscita" }
  else { Write-Host "  Gioco estratto: SHA-256 $(Sha (Join-Path $tmp 'PeggleGame.exe'))" }
  Get-Checked "$base/bass.dll" "bass.dll" $SHA_BASS
  Get-Checked "$base/PeggleLauncher.exe" "PeggleLauncher.exe" $SHA_LAUNCHER
  Get-Checked "$base/ddraw.dll" "ddraw.dll" $SHA_DDRAW
  Get-Checked "$base/fsr.glsl" "fsr.glsl" $SHA_FSR
  Get-Checked "$base/fsr.glsl.pass1" "fsr.glsl.pass1" $SHA_FSR1
  if ((Sha "cloudflared.exe") -ne $SHA_CF) { Get-Checked $cf "cloudflared.exe" $SHA_CF }

  # applica: prima copia gli originali, poi sostituisci
  if ($gameExe -eq "Peggle.exe" -and (Sha "Peggle_steam.exe") -ne $gameHash) {
    Copy-Item "Peggle.exe" (Join-Path $tmp "Peggle_steam.exe")
    Move-Item -Force (Join-Path $tmp "Peggle_steam.exe") "Peggle_steam.exe"
  }
  if (-not (Test-Path "bass_orig.dll")) { Copy-Item "bass.dll" "bass_orig.dll" }
  Move-Item -Force (Join-Path $tmp "PeggleGame.exe") "PeggleGame.exe"
  Move-Item -Force (Join-Path $tmp "bass.dll") "bass.dll"
  Move-Item -Force (Join-Path $tmp "ddraw.dll") "ddraw.dll"
  New-Item -ItemType Directory -Force "Shaders\interpolation" | Out-Null
  Move-Item -Force (Join-Path $tmp "fsr.glsl") "Shaders\interpolation\fsr.glsl"
  Move-Item -Force (Join-Path $tmp "fsr.glsl.pass1") "Shaders\interpolation\fsr.glsl.pass1"
  if (Test-Path (Join-Path $tmp "cloudflared.exe")) { Move-Item -Force (Join-Path $tmp "cloudflared.exe") "cloudflared.exe" }
  Move-Item -Force (Join-Path $tmp "PeggleLauncher.exe") "Peggle.exe"   # per ultimo
  Unblock-File "bass.dll", "ddraw.dll", "Peggle.exe", "PeggleGame.exe", "cloudflared.exe"
  if (-not (Test-Path "peggle-online.ini")) { "[online]`r`nsblocca=1" | Set-Content -Encoding ASCII "peggle-online.ini" }
} finally {
  Remove-Item -Recurse -Force -LiteralPath $tmp -ErrorAction SilentlyContinue
}

Write-Host ""
Write-Host "Fatto! Avvia Peggle da Steam: si apre una finestrella."
Write-Host "  Chi ospita clicca 'Ospita' e da' il codice di 4 cifre all'amico."
Write-Host "  L'amico scrive il codice e clicca 'Unisciti'."
Write-Host "Poi entrambi: Duello -> Play a Friend -> Play Now."
