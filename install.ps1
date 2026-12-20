# Peggle Online - installs the mod on Windows (Steam).
# Usage: double-click Install-Peggle-Deluxe-Online.cmd (Nights / Extreme: Install-Peggle-Nights-Online.cmd / Install-Peggle-Extreme-Online.cmd), or in PowerShell:
#   irm https://raw.githubusercontent.com/GiacomoCunardi2005/peggle-online/v4.5/install.ps1 | iex
# The mod is compiled here from its public source (the files of this tag), with the Zig compiler
# downloaded from ziglang.org. Zig, cnc-ddraw and cloudflared come from their official releases and
# are checked against the SHA-256 below before anything runs; no game file is touched before that.
#
# Same steps as install.sh: find the game -> check it is a known Steam build -> extract the real game
# from Steam's wrapper -> download and verify the compiler -> download this tag's source and compile the
# mod -> download the extras -> only then back up the originals and put the new files in place. Any
# failure before the last step leaves the game folder as it was (work happens in a temporary folder).
# Option: $env:PEGGLE_GAME = deluxe / nights / extreme (set by the .cmd files), $env:PEGGLE_DIR = game folder.
#
# Stop on any error; no built-in progress display (it slows downloads down a lot); TLS 1.2 for HTTPS
# on older PowerShell versions.
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
[Net.ServicePointManager]::SecurityProtocol = [Net.ServicePointManager]::SecurityProtocol -bor [Net.SecurityProtocolType]::Tls12
# Release this installer belongs to: the source compiled is the one of the same tag.
$tag  = 'v4.5'
$src  = "https://raw.githubusercontent.com/GiacomoCunardi2005/peggle-online/$tag"
$zigVer = '0.17.1'
$zigUrl = "https://ziglang.org/download/$zigVer/zig-x86_64-windows-$zigVer.zip"
$SHA_ZIG = 'b03f477a1943673e02aca0f570e8030dffd536ce1f45cbc4d3326ec31159562e'   # zig-x86_64-windows-0.17.1.zip
$cnc  = 'https://github.com/FunkyFr3sh/cnc-ddraw/releases/download/v7.1.0.0/cnc-ddraw.zip'
$SHA_CNC = '0b13ab89a64c9918189b1dadd449ef6ed3cb3b7b19cabd96d8adbd95505bb908'   # cnc-ddraw 7.1.0.0 (FSR upscaling)
$cf   = 'https://github.com/cloudflare/cloudflared/releases/download/2026.12.2/cloudflared-windows-amd64.exe'
# SHA-256 of every file we know or download. The game files identify the supported builds; the
# downloads are pinned so a changed or tampered file is refused before it runs.
$SHA_STEAM    = 'd37a37e305e468dc48fd88eeb4e1056a086881e1be14f66f3590c99a88c44d4c'
$SHA_EXE_102  = '5cb305a61506065978b4befd619662523cb1a934c9bcbcfcf51c7042241122fa'
$SHA_GAME_102 = '020c9c6a64cd3dc3b5106a8cd503100313089dbc77e28022139683c7065d9bc3'
$SHA_BASSORIG = '3627adef7e04dd7aa9b8e116d0afc11dcee40d0e09d573210a4f86bdc81a80b6'
$SHA_GAME     = 'fb5236ffd85fae4c66378d0367d01fed4230b9d4db73d24dff754e9919177a13'
$SHA_CF       = '6957105acaf646bd45a85f651057bde93738a7124dc41d6324f8abfe530a7264'
# The Steam executables are PopCap DRM wrappers with the real game appended at this offset (bytes).
$off = 1855906   # the real game inside Steam's Peggle.exe
$SHA_NIGHTS_EXE  = '98bb17b774eaf6eeb07df5979e1f008846722c73dd31c0a6e2eede6933c38352'   # Steam PeggleNights.exe
$SHA_NIGHTS_GAME = '63831a348ef9f3f0af8637aa9a86fc615ace184002b846e13bce9647b4551e4c'   # game inside it
$OFF_NIGHTS = 1925538
$SHA_EXTREME_EXE  = 'a6983e8fa10dc311455cc1bf6180bd4adce1fa92f72e513acaa14f28f3e89c7f'   # Steam PeggleExtreme.exe
$SHA_EXTREME_GAME = 'd8091f6393652c8c2196b7f72c5c4d2fd56af6b96b6257f152bcd3ac0a9f82b9'   # game inside it
# Which game: folder name in steamapps\common, the executable Steam starts, where its original is kept.
if ($env:PEGGLE_GAME -eq 'nights') { $name = 'Peggle Nights'; $exe = 'PeggleNights.exe'; $backup = 'PeggleNights_steam.exe' }
elseif ($env:PEGGLE_GAME -eq 'extreme') { $name = 'Peggle Extreme'; $exe = 'PeggleExtreme.exe'; $backup = 'PeggleExtreme_steam.exe' }
else { $name = 'Peggle Deluxe'; $exe = 'Peggle.exe'; $backup = 'Peggle_steam.exe' }

# Helpers: stop with a message (nothing was changed yet), and SHA-256 of a file (empty if missing).
function Fail($msg) { Write-Host ""; Write-Host "ERROR: $msg" -ForegroundColor Red; Write-Host "No game file was modified."; throw "installation aborted" }
function Sha($p) { if (Test-Path -LiteralPath $p) { (Get-FileHash -LiteralPath $p -Algorithm SHA256).Hash.ToLower() } else { '' } }

# Find the game: Steam's folder from the registry, then every library listed in libraryfolders.vdf.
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

# IsMod: does this file contain our launcher's marker strings? (= the mod is already installed, and the
# original Steam executable is the backup.) Running the installer again therefore updates cleanly.
function IsMod($p) { (Test-Path -LiteralPath $p) -and ([Text.Encoding]::GetEncoding(28591).GetString([IO.File]::ReadAllBytes((Resolve-Path -LiteralPath $p))) -match 'peggle-online|PeggleOnline') }
if (-not (IsMod $exe)) { $gameExe = $exe }
elseif (Test-Path $backup) { $gameExe = $backup }
else { Fail "Original $exe not found. Verify the game files in Steam and try again." }

# Which build is it? Sets the SHA-256 the extracted game must have, and its offset when it differs.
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
# The original bass.dll must be there (in place or as bass_orig.dll): the mod forwards all sound calls to it.
if ((Sha "bass_orig.dll") -eq $SHA_BASSORIG -or (Sha "bass.dll") -eq $SHA_BASSORIG) { }
elseif ($gameHash -ne $SHA_STEAM -and ((Test-Path "bass_orig.dll") -or ((Test-Path "bass.dll") -and -not (IsMod "bass.dll")))) { }
else { Fail "Original bass.dll not found. Verify the game files in Steam and try again." }

# Temporary work folder inside the game folder (same disk: the final moves are renames); always removed at the end.
$tmp = Join-Path $dir (".peggle-online-" + [guid]::NewGuid().ToString('N').Substring(0, 8))
New-Item -ItemType Directory -Path $tmp | Out-Null
try {
  function Get-File($url, $out) {   # download with a progress bar: [#######-------]  45%  45.1 / 100.3 MB
    $req = [Net.HttpWebRequest]::Create($url); $req.UserAgent = 'peggle-online-installer'
    $resp = $req.GetResponse(); $total = $resp.ContentLength
    $in = $resp.GetResponseStream(); $fs = [IO.File]::Create($out)
    try {
      $buf = New-Object byte[] 262144; $done = 0; $last = [DateTime]::MinValue
      while (($n = $in.Read($buf, 0, $buf.Length)) -gt 0) {
        $fs.Write($buf, 0, $n); $done += $n
        if (([DateTime]::Now - $last).TotalMilliseconds -ge 200) {
          $last = [DateTime]::Now
          if ($total -gt 0) {
            $p = [int](100 * $done / $total); $w = [int](30 * $done / $total)
            Write-Host -NoNewline ("`r  [" + ('#' * $w) + ('-' * (30 - $w)) + "] {0,3}%  {1:N1} / {2:N1} MB" -f $p, ($done / 1MB), ($total / 1MB))
          } else { Write-Host -NoNewline ("`r  {0:N1} MB" -f ($done / 1MB)) }
        }
      }
      if ($total -gt 0) { Write-Host ("`r  [" + ('#' * 30) + "] 100%  {0:N1} / {0:N1} MB" -f ($total / 1MB)) } else { Write-Host "" }
    } finally { $fs.Dispose(); $in.Dispose(); $resp.Dispose() }
  }
  # Download, then refuse the file unless its SHA-256 is the expected one.
  function Get-Checked($url, $name, $sha) {   # $name here is the file name
    Write-Host "Downloading $name..."
    try { Get-File $url (Join-Path $tmp $name) } catch { Fail "download of $name failed (connection?)" }
    if ((Sha (Join-Path $tmp $name)) -ne $sha) { Fail "downloaded $name is not the expected file" }
  }
  # Cut the real game out of Steam's executable and check it is exactly the expected file.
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
  # compiler. In order of preference:
  #   1. a zig.exe of exactly this version already installed (in PATH): nothing to download;
  #   2. the official zip downloaded by an earlier install, kept in %LOCALAPPDATA%\peggle-online and
  #      checked against its SHA-256 again before every use (a changed file is ignored);
  #   3. a fresh download from ziglang.org, then kept in that folder for the next install.
  # Another zig version is not used: the build must be the same for everybody.
  $zig = $null
  $have = Get-Command zig.exe -ErrorAction SilentlyContinue
  if ($have -and ((& $have.Source version 2>$null) -eq $zigVer)) {
    $zig = $have.Source
    Write-Host "Using the Zig $zigVer already installed: $zig"
  } else {
    $zcache = Join-Path $env:LOCALAPPDATA "peggle-online"
    $zcached = Join-Path $zcache "zig-x86_64-windows-$zigVer.zip"
    if ((Sha $zcached) -eq $SHA_ZIG) {
      Write-Host "Using the compiler downloaded earlier ($zcached, SHA-256 checked)"
      $zzip = $zcached
    } else {
      Get-Checked $zigUrl "zig.zip" $SHA_ZIG
      $zzip = Join-Path $tmp "zig.zip"
      try {   # keep it for next time (copied under another name first, so a half-copied file is never used)
        New-Item -ItemType Directory -Force $zcache | Out-Null
        Copy-Item $zzip "$zcached.part" -Force; Move-Item -Force "$zcached.part" $zcached
        Write-Host "  (kept in $zcache for the next install)"
      } catch { }
    }
    # tar.exe (built into Windows 10 and later) unpacks the 100 MB zip much faster than Expand-Archive.
    Write-Host "Unpacking the compiler..."
    & tar.exe -xf $zzip -C $tmp 2>$null
    if ($LASTEXITCODE -ne 0) { Expand-Archive -LiteralPath $zzip -DestinationPath $tmp }
    $zig = Join-Path $tmp "zig-x86_64-windows-$zigVer\zig.exe"
    if (-not (Test-Path $zig)) { Fail "could not unpack the compiler" }
  }
  $env:ZIG_GLOBAL_CACHE_DIR = Join-Path $tmp "zig-cache"; $env:ZIG_LOCAL_CACHE_DIR = $env:ZIG_GLOBAL_CACHE_DIR
  # source of this exact tag, and the build
  $s = Join-Path $tmp "src"; New-Item -ItemType Directory -Path $s | Out-Null
  foreach ($f in 'mod.c', 'ntfy.h', 'game_build.h', 'upnp.cpp', 'bass.def', 'launcher.c') {
    try { Invoke-WebRequest "$src/$f" -OutFile (Join-Path $s $f) -UseBasicParsing } catch { Fail "download of $f failed (connection?)" }
  }
  # Compile for 32-bit Windows (the game is 32-bit). bass.dll = the mod + forwarders to bass_orig.dll
  # (bass.def); PeggleLauncher.exe = the small window, linked as a GUI program (no console window).
  # The hashes are printed so anyone can compare builds.
  Write-Host "Compiling the mod (about a minute)..."
  Push-Location $s
  try {
    & $zig cc -target x86-windows-gnu -O2 -shared -o (Join-Path $tmp "bass.dll") mod.c upnp.cpp bass.def -lws2_32 -lole32 -loleaut32 -luuid -lwinhttp -lbcrypt
    if ($LASTEXITCODE -ne 0) { Fail "compiling the mod failed" }
    & $zig cc -target x86-windows-gnu -O2 "-Wl,--subsystem,windows" -o (Join-Path $tmp "PeggleLauncher.exe") launcher.c -lwinhttp -lbcrypt -lgdi32
    if ($LASTEXITCODE -ne 0) { Fail "compiling the launcher failed" }
  } finally { Pop-Location }
  Write-Host "  bass.dll SHA-256 $(Sha (Join-Path $tmp 'bass.dll'))"
  Write-Host "  launcher SHA-256 $(Sha (Join-Path $tmp 'PeggleLauncher.exe'))"
  if ($env:PEGGLE_UPSCALING -ne '0') {   # FSR upscaling (cnc-ddraw), every game; PEGGLE_UPSCALING=0 skips it
    Get-Checked $cnc "cnc-ddraw.zip" $SHA_CNC
    # take only the three files we need out of cnc-ddraw's release zip
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $z = [IO.Compression.ZipFile]::OpenRead((Join-Path $tmp "cnc-ddraw.zip"))
    try {
      foreach ($n in 'ddraw.dll', 'Shaders/interpolation/fsr.glsl', 'Shaders/interpolation/fsr.glsl.pass1') {
        $e = $z.GetEntry($n); if (-not $e) { Fail "cnc-ddraw.zip has no $n" }
        [IO.Compression.ZipFileExtensions]::ExtractToFile($e, (Join-Path $tmp (Split-Path $n -Leaf)), $true)
      }
    } finally { $z.Dispose() }
  }
  # cloudflared (the tunnel), Cloudflare's own Windows build; kept if the right version is already there.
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
  # Files downloaded from the internet are marked by Windows; unblocking avoids a security prompt at each start.
  Unblock-File "bass.dll", $exe, "PeggleGame.exe", "cloudflared.exe"
  if (Test-Path "ddraw.dll") { Unblock-File "ddraw.dll" }
  if (-not (Test-Path "peggle-online.ini")) {
    $ini = "[online]`r`nunlock=1"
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
