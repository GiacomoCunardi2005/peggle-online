# Peggle Online - installa la mod su Windows (Steam).
# Uso: doppio clic su Installa-Peggle-Online.cmd, oppure in PowerShell:
#   irm https://raw.githubusercontent.com/GiacomoCunardi2005/peggle-online/main/install.ps1 | iex
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
$raw = 'https://raw.githubusercontent.com/GiacomoCunardi2005/peggle-online/main'
$cf  = 'https://github.com/cloudflare/cloudflared/releases/latest/download/cloudflared-windows-amd64.exe'
$off = 1855906   # il gioco vero dentro il Peggle.exe di Steam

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
if (-not $dir -or -not (Test-Path "$dir\Peggle.exe")) { throw "Peggle Deluxe (Steam) non trovato." }
Write-Host "Cartella del gioco: $dir"
Set-Location $dir

function Test-SteamExe($p) {
  if (-not (Test-Path $p)) { return $false }
  $b = [IO.File]::ReadAllBytes($p)
  return ($b.Length -gt $off + 2 -and $b[$off] -eq 0x4D -and $b[$off + 1] -eq 0x5A)
}
# Peggle.exe di Steam (launcher DRM) -> Peggle_steam.exe; il gioco vero -> PeggleGame.exe
if (Test-SteamExe "$dir\Peggle.exe") { Move-Item -Force Peggle.exe Peggle_steam.exe }
if (-not (Test-SteamExe "$dir\Peggle_steam.exe")) { throw "Peggle.exe originale non riconosciuto: serve Peggle Deluxe 1.01 di Steam." }
$b = [IO.File]::ReadAllBytes("$dir\Peggle_steam.exe")
$g = New-Object byte[] ($b.Length - $off); [Array]::Copy($b, $off, $g, 0, $g.Length)
[IO.File]::WriteAllBytes("$dir\PeggleGame.exe", $g)

if (-not (Test-Path bass_orig.dll)) { Rename-Item bass.dll bass_orig.dll }
Invoke-WebRequest "$raw/bass.dll" -OutFile bass.dll.new -UseBasicParsing
Move-Item -Force bass.dll.new bass.dll
# Steam avvia Peggle.exe: ora e' la finestrella Ospita / Unisciti / Gioca da solo
Invoke-WebRequest "$raw/PeggleLauncher.exe" -OutFile Peggle.exe.new -UseBasicParsing
Move-Item -Force Peggle.exe.new Peggle.exe
if (-not (Test-Path cloudflared.exe)) {
  Write-Host "Scarico cloudflared (tunnel Cloudflare, ~55 MB)..."
  Invoke-WebRequest $cf -OutFile cloudflared.exe.new -UseBasicParsing
  Move-Item -Force cloudflared.exe.new cloudflared.exe
}
Unblock-File bass.dll, Peggle.exe, PeggleGame.exe, cloudflared.exe
if (-not (Test-Path peggle-online.ini)) { "[online]`r`nsblocca=1" | Set-Content -Encoding ASCII peggle-online.ini }

Write-Host ""
Write-Host "Fatto! Avvia Peggle da Steam: si apre una finestrella."
Write-Host "  Chi ospita clicca 'Ospita' e da' il codice di 4 cifre all'amico."
Write-Host "  L'amico scrive il codice e clicca 'Unisciti'."
Write-Host "Poi entrambi: Duello -> Play a Friend -> Play Now."
