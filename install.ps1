# Peggle Online - installs the mod on Windows (Steam).
# Usage: double-click Install-Peggle-Deluxe-Online.cmd (Nights / Extreme: Install-Peggle-Nights-Online.cmd / Install-Peggle-Extreme-Online.cmd), or in PowerShell:
#   irm https://raw.githubusercontent.com/GiacomoCunardi2005/peggle-online/v4.1/install.ps1 | iex
# Everything is downloaded and verified (SHA-256) before any game file is touched.
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
$tag  = 'v4.1'
$base = "https://github.com/GiacomoCunardi2005/peggle-online/releases/download/$tag"
$cf   = 'https://github.com/cloudflare/cloudflared/releases/download/2026.12.2/cloudflared-windows-amd64.exe'
$SHA_STEAM    = 'd37a37e305e468dc48fd88eeb4e1056a086881e1be14f66f3590c99a88c44d4c'
$SHA_EXE_102  = '5cb305a61506065978b4befd619662523cb1a934c9bcbcfcf51c7042241122fa'
$SHA_GAME_102 = '020c9c6a64cd3dc3b5106a8cd503100313089dbc77e28022139683c7065d9bc3'
$SHA_BASSORIG = '3627adef7e04dd7aa9b8e116d0afc11dcee40d0e09d573210a4f86bdc81a80b6'
$SHA_GAME     = 'fb5236ffd85fae4c66378d0367d01fed4230b9d4db73d24dff754e9919177a13'
$SHA_BASS     = '8e38e5050fa53562700086ef3f8cfc929ca85a3946c16cab2d70d67cb64d2a4f'
$SHA_LAUNCHER = '275be730ef603fc6f6c3614c0013aaaec797eeb6e54434f86fd7659eb462d00a'
$SHA_DDRAW    = '85e0f7d530dfda134793a57cb3e76b0287dcc96892ee57162dd68f47283b03a9'   # cnc-ddraw 7.1.0.0 (upscaling FSR)
$SHA_FSR      = '5e4f814de1f7cb5b1ddae857e325fcfcc1868798a03ea782cf06106503ef2c7e'
$SHA_FSR1     = '714aefb863d42e21d876dde55b8c2c6748773426ffe6393e36a25b6d6c6e0de8'
$SHA_CF       = '6957105acaf646bd45a85f651057bde93738a7124dc41d6324f8abfe530a7264'
$off = 1855906   # the real game inside Steam's Peggle.exe
$SHA_NIGHTS_EXE  = '98bb17b774eaf6eeb07df5979e1f008846722c73dd31c0a6e2eede6933c38352'   # Steam PeggleNights.exe
$SHA_NIGHTS_GAME = '63831a348ef9f3f0af8637aa9a86fc615ace184002b846e13bce9647b4551e4c'   # game inside it
$OFF_NIGHTS = 1925538
$SHA_EXTREME_EXE  = 'a6983e8fa10dc311455cc1bf6180bd4adce1fa92f72e513acaa14f28f3e89c7f'   # Steam PeggleExtreme.exe
$SHA_EXTREME_GAME = 'd8091f6393652c8c2196b7f72c5c4d2fd56af6b96b6257f152bcd3ac0a9f82b9'   # game inside it
if ($env:PEGGLE_GAME -eq 'nights') { $name = 'Peggle Nights'; $exe = 'PeggleNights.exe'; $backup = 'PeggleNights_steam.exe' }
elseif ($env:PEGGLE_GAME -eq 'extreme') { $name = 'Peggle Extreme'; $exe = 'PeggleExtreme.exe'; $backup = 'PeggleExtreme_steam.exe' }
else { $name = 'Peggle Deluxe'; $exe = 'Peggle.exe'; $backup = 'Peggle_steam.exe' }

function Fail($msg) { Write-Host ""; Write-Host "ERROR: $msg" -ForegroundColor Red; Write-Host "No game file was modified."; throw "installation aborted" }
function Sha($p) { if (Test-Path -LiteralPath $p) { (Get-FileHash -LiteralPath $p -Algorithm SHA256).Hash.ToLower() } else { '' } }

$dir = $env:PEGGLE_DIR
if (-not $dir) {
  $steam = (Get-ItemProperty 'HKCU:\Software\Valve\Steam' -ErrorAction SilentlyContinue).SteamPath
  if ($steam) {
    $libs = @($steam) + (Select-String -Path "$steam\steamapps\libraryfolders.vdf" -Pattern '"path"\s+"([^"]+)"' |
      ForEach-Object { $_.Matches[0].Groups[1].Value -replace '\\\\', '\' })
    foreach ($l in $libs) {
      $d = Join-Path $l "steamapps\common\$name"
      if (Test-Path "$d\$exe") { $dir = $d; break }
    }
  }
}
if (-not $dir -or -not (Test-Path "$dir\$exe")) { Fail "$name (Steam) not found." }
Write-Host "Game folder: $dir"
Set-Location -LiteralPath $dir

function IsMod($p) { (Test-Path -LiteralPath $p) -and ([Text.Encoding]::GetEncoding(28591).GetString([IO.File]::ReadAllBytes((Resolve-Path -LiteralPath $p))) -match 'peggle-online|PeggleOnline') }
if (-not (IsMod $exe)) { $gameExe = $exe }
elseif (Test-Path $backup) { $gameExe = $backup }
else { Fail "Original $exe not found. Verify the game files in Steam and try again." }

$gameHash = Sha $gameExe
$expectedGame = ''
switch ($gameHash) {
  $SHA_STEAM { $expectedGame = $SHA_GAME }
  $SHA_EXE_102 { $expectedGame = $SHA_GAME_102 }
  $SHA_GAME_102 { $expectedGame = $SHA_GAME_102; $off = 0 }
  $SHA_NIGHTS_EXE { $expectedGame = $SHA_NIGHTS_GAME; $off = $OFF_NIGHTS }
  $SHA_EXTREME_EXE { $expectedGame = $SHA_EXTREME_GAME }
  default {
    Write-Host "WARNING: unrecognised Peggle version (SHA-256 $gameHash)." -ForegroundColor Yellow
    Write-Host "  Installing anyway; online mode stays off."
  }
}
if ((Sha "bass_orig.dll") -eq $SHA_BASSORIG -or (Sha "bass.dll") -eq $SHA_BASSORIG) { }
elseif ($gameHash -ne $SHA_STEAM -and ((Test-Path "bass_orig.dll") -or ((Test-Path "bass.dll") -and -not (IsMod "bass.dll")))) { }
else { Fail "Original bass.dll not found. Verify the game files in Steam and try again." }

$tmp = Join-Path $dir (".peggle-online-" + [guid]::NewGuid().ToString('N').Substring(0, 8))
New-Item -ItemType Directory -Path $tmp | Out-Null
try {
  function Get-Checked($url, $name, $sha) {   # $name here is the file name
    Write-Host "Downloading $name..."
    try { Invoke-WebRequest $url -OutFile (Join-Path $tmp $name) -UseBasicParsing } catch { Fail "download of $name failed (connection?)" }
    if ((Sha (Join-Path $tmp $name)) -ne $sha) { Fail "downloaded $name is not the expected file" }
  }
  $b = [IO.File]::ReadAllBytes((Join-Path $dir $gameExe))
  if (-not $expectedGame) {   # the real game is the second executable inside Steam's (or the whole file, without DRM)
    $txt = [Text.Encoding]::GetEncoding(28591).GetString($b)
    $off = $txt.IndexOf("MZ" + [char]0x90 + [char]0 + [char]3 + [char]0 + [char]0 + [char]0, 1, [StringComparison]::Ordinal)
    if ($off -lt 0) { $off = 0 }
  }
  $g = New-Object byte[] ($b.Length - $off); [Array]::Copy($b, $off, $g, 0, $g.Length)
  [IO.File]::WriteAllBytes((Join-Path $tmp "PeggleGame.exe"), $g)
  if ($expectedGame) { if ((Sha (Join-Path $tmp "PeggleGame.exe")) -ne $expectedGame) { Fail "game extraction failed" } }
  elseif ($g[0] -ne 0x4D -or $g[1] -ne 0x5A) { Fail "game extraction failed" }
  else { Write-Host "  Extracted game: SHA-256 $(Sha (Join-Path $tmp 'PeggleGame.exe'))" }
  Get-Checked "$base/bass.dll" "bass.dll" $SHA_BASS
  Get-Checked "$base/PeggleLauncher.exe" "PeggleLauncher.exe" $SHA_LAUNCHER
  if ($exe -eq 'Peggle.exe') {   # FSR upscaling (cnc-ddraw): only tested with Peggle Deluxe so far
    Get-Checked "$base/ddraw.dll" "ddraw.dll" $SHA_DDRAW
    Get-Checked "$base/fsr.glsl" "fsr.glsl" $SHA_FSR
    Get-Checked "$base/fsr.glsl.pass1" "fsr.glsl.pass1" $SHA_FSR1
  }
  if ((Sha "cloudflared.exe") -ne $SHA_CF) { Get-Checked $cf "cloudflared.exe" $SHA_CF }

  # apply: first copy the originals, then replace
  if ($gameExe -eq $exe -and (Sha $backup) -ne $gameHash) {
    Copy-Item $exe (Join-Path $tmp $backup)
    Move-Item -Force (Join-Path $tmp $backup) $backup
  }
  if (-not (Test-Path "bass_orig.dll")) { Copy-Item "bass.dll" "bass_orig.dll" }
  Move-Item -Force (Join-Path $tmp "PeggleGame.exe") "PeggleGame.exe"
  Move-Item -Force (Join-Path $tmp "bass.dll") "bass.dll"
  if (Test-Path (Join-Path $tmp "ddraw.dll")) {
    Move-Item -Force (Join-Path $tmp "ddraw.dll") "ddraw.dll"
    New-Item -ItemType Directory -Force "Shaders\interpolation" | Out-Null
    Move-Item -Force (Join-Path $tmp "fsr.glsl") "Shaders\interpolation\fsr.glsl"
    Move-Item -Force (Join-Path $tmp "fsr.glsl.pass1") "Shaders\interpolation\fsr.glsl.pass1"
  }
  if (Test-Path (Join-Path $tmp "cloudflared.exe")) { Move-Item -Force (Join-Path $tmp "cloudflared.exe") "cloudflared.exe" }
  Move-Item -Force (Join-Path $tmp "PeggleLauncher.exe") $exe   # last
  Unblock-File "bass.dll", $exe, "PeggleGame.exe", "cloudflared.exe"
  if (Test-Path "ddraw.dll") { Unblock-File "ddraw.dll" }
  if (-not (Test-Path "peggle-online.ini")) {
    $ini = if ($exe -eq 'Peggle.exe') { "[online]`r`nunlock=1" } else { "[online]`r`nunlock=1`r`nresizable_window=0" }
    $ini | Set-Content -Encoding ASCII "peggle-online.ini"
  }
} finally {
  Remove-Item -Recurse -Force -LiteralPath $tmp -ErrorAction SilentlyContinue
}

Write-Host ""
Write-Host "Done! Start $name from Steam: a small window opens."
Write-Host "  The host clicks 'Host' and gives the 4-digit code to their friend."
Write-Host "  The friend types the code and clicks 'Join'."
Write-Host "Then both of you: Duel -> Play a Friend -> Play Now."
