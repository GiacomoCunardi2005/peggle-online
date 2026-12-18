# Peggle Online - installa la mod su Windows (Steam).
# Uso: doppio clic su Installa-Peggle-Online.cmd, oppure in PowerShell:
#   irm https://raw.githubusercontent.com/GiacomoCunardi2005/peggle-online/v3.5/install.ps1 | iex
# Tutto viene scaricato e verificato (SHA-256) prima di toccare i file del gioco.
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
$tag  = 'v3.5'
$base = "https://github.com/GiacomoCunardi2005/peggle-online/releases/download/$tag"
$cf   = 'https://github.com/cloudflare/cloudflared/releases/download/2026.12.2/cloudflared-windows-amd64.exe'
$SHA_STEAM    = 'd37a37e305e468dc48fd88eeb4e1056a086881e1be14f66f3590c99a88c44d4c'
$SHA_BASSORIG = '3627adef7e04dd7aa9b8e116d0afc11dcee40d0e09d573210a4f86bdc81a80b6'
$SHA_GAME     = 'fb5236ffd85fae4c66378d0367d01fed4230b9d4db73d24dff754e9919177a13'
$SHA_BASS     = '3ad94894e0bde7cf814bbc5574c923997309d700521aac3548f34559f6e053e3'
$SHA_LAUNCHER = '67c822eacff6e681435411183ad330ab726d8e6412d11a9041c54b568631c405'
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
$known = $true
if ((Sha "Peggle_steam.exe") -eq $SHA_STEAM) { $steamExe = "Peggle_steam.exe" }
elseif ((Sha "Peggle.exe") -eq $SHA_STEAM) { $steamExe = "Peggle.exe" }
else {
  # versione diversa dalla 1.01 (es. 1.0.2): si installa lo stesso, la mod resta spenta finche' non e' supportata
  $known = $false
  if (Test-Path "Peggle_steam.exe") { $steamExe = "Peggle_steam.exe" }
  elseif (-not (IsMod "Peggle.exe")) { $steamExe = "Peggle.exe" }
  else { Fail "Peggle.exe originale non trovato. Verifica i file del gioco su Steam e riprova." }
  Write-Host "ATTENZIONE: versione di Peggle non riconosciuta (SHA-256 $(Sha $steamExe))." -ForegroundColor Yellow
  Write-Host "  Installo lo stesso; la modalita' online resta spenta finche' questa versione non e' supportata."
}
if ((Sha "bass_orig.dll") -eq $SHA_BASSORIG -or (Sha "bass.dll") -eq $SHA_BASSORIG) { }
elseif (-not $known -and ((Test-Path "bass_orig.dll") -or ((Test-Path "bass.dll") -and -not (IsMod "bass.dll")))) { }
else { Fail "bass.dll originale non trovata. Verifica i file del gioco su Steam e riprova." }

$tmp = Join-Path $dir (".peggle-online-" + [guid]::NewGuid().ToString('N').Substring(0, 8))
New-Item -ItemType Directory -Path $tmp | Out-Null
try {
  function Get-Checked($url, $name, $sha) {
    Write-Host "Scarico $name..."
    try { Invoke-WebRequest $url -OutFile (Join-Path $tmp $name) -UseBasicParsing } catch { Fail "download di $name non riuscito (connessione?)" }
    if ((Sha (Join-Path $tmp $name)) -ne $sha) { Fail "$name scaricato non e' quello atteso" }
  }
  $b = [IO.File]::ReadAllBytes((Join-Path $dir $steamExe))
  if (-not $known) {   # il gioco vero e' il secondo eseguibile dentro quello di Steam (o il file intero, senza DRM)
    $txt = [Text.Encoding]::GetEncoding(28591).GetString($b)
    $off = $txt.IndexOf("MZ" + [char]0x90 + [char]0 + [char]3 + [char]0 + [char]0 + [char]0, 1, [StringComparison]::Ordinal)
    if ($off -lt 0) { $off = 0 }
  }
  $g = New-Object byte[] ($b.Length - $off); [Array]::Copy($b, $off, $g, 0, $g.Length)
  [IO.File]::WriteAllBytes((Join-Path $tmp "PeggleGame.exe"), $g)
  if ($known) { if ((Sha (Join-Path $tmp "PeggleGame.exe")) -ne $SHA_GAME) { Fail "estrazione del gioco non riuscita" } }
  elseif ($g[0] -ne 0x4D -or $g[1] -ne 0x5A) { Fail "estrazione del gioco non riuscita" }
  else { Write-Host "  Gioco estratto: SHA-256 $(Sha (Join-Path $tmp 'PeggleGame.exe'))" }
  Get-Checked "$base/bass.dll" "bass.dll" $SHA_BASS
  Get-Checked "$base/PeggleLauncher.exe" "PeggleLauncher.exe" $SHA_LAUNCHER
  if ((Sha "cloudflared.exe") -ne $SHA_CF) { Get-Checked $cf "cloudflared.exe" $SHA_CF }

  # applica: prima copia gli originali, poi sostituisci
  if (-not (Test-Path "Peggle_steam.exe")) { Copy-Item "Peggle.exe" "Peggle_steam.exe" }
  if (-not (Test-Path "bass_orig.dll")) { Copy-Item "bass.dll" "bass_orig.dll" }
  Move-Item -Force (Join-Path $tmp "PeggleGame.exe") "PeggleGame.exe"
  Move-Item -Force (Join-Path $tmp "bass.dll") "bass.dll"
  if (Test-Path (Join-Path $tmp "cloudflared.exe")) { Move-Item -Force (Join-Path $tmp "cloudflared.exe") "cloudflared.exe" }
  Move-Item -Force (Join-Path $tmp "PeggleLauncher.exe") "Peggle.exe"   # per ultimo
  Unblock-File "bass.dll", "Peggle.exe", "PeggleGame.exe", "cloudflared.exe"
  if (-not (Test-Path "peggle-online.ini")) { "[online]`r`nsblocca=1" | Set-Content -Encoding ASCII "peggle-online.ini" }
} finally {
  Remove-Item -Recurse -Force -LiteralPath $tmp -ErrorAction SilentlyContinue
}

Write-Host ""
Write-Host "Fatto! Avvia Peggle da Steam: si apre una finestrella."
Write-Host "  Chi ospita clicca 'Ospita' e da' il codice di 4 cifre all'amico."
Write-Host "  L'amico scrive il codice e clicca 'Unisciti'."
Write-Host "Poi entrambi: Duello -> Play a Friend -> Play Now."
