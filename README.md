# Peggle Online

Play the **Duel** mode of Peggle Deluxe, Peggle Nights or Peggle Extreme (Steam) with a friend, even on another network.
To connect you only share a **4-digit code**. No router ports to open, no accounts.

> Unofficial fan mod. Not affiliated with or endorsed by PopCap or Electronic Arts.
> It contains **no game files**: you need your own copy of the game on Steam.
> Use at your own risk, and read [Safety](#safety--transparency) below.

## 1. Install (once, both players)

| Game | Windows (download and double-click) | Linux (Steam + Proton, paste in a terminal) |
|---|---|---|
| Peggle Deluxe | [Install-Peggle-Deluxe-Online.cmd](https://github.com/GiacomoCunardi2005/peggle-online/releases/latest/download/Install-Peggle-Deluxe-Online.cmd) | `curl -fsSL https://raw.githubusercontent.com/GiacomoCunardi2005/peggle-online/v4.4/install.sh \| PEGGLE_GAME=deluxe bash` |
| Peggle Nights | [Install-Peggle-Nights-Online.cmd](https://github.com/GiacomoCunardi2005/peggle-online/releases/latest/download/Install-Peggle-Nights-Online.cmd) | `curl -fsSL https://raw.githubusercontent.com/GiacomoCunardi2005/peggle-online/v4.4/install.sh \| PEGGLE_GAME=nights bash` |
| Peggle Extreme | [Install-Peggle-Extreme-Online.cmd](https://github.com/GiacomoCunardi2005/peggle-online/releases/latest/download/Install-Peggle-Extreme-Online.cmd) | `curl -fsSL https://raw.githubusercontent.com/GiacomoCunardi2005/peggle-online/v4.4/install.sh \| PEGGLE_GAME=extreme bash` |

On Windows, if it says "protected your PC", click *More info* → *Run anyway* (each `.cmd` is a 3-line
script that runs [install.ps1](install.ps1) – read it first if you like). On Linux the installer needs
`curl`, `tar`/`xz` and `python3`, already there on SteamOS and common distributions.
Every download shows a progress bar; the whole install takes a couple of minutes, mostly to download
the compiler.

Both players must play the same game (Deluxe with Deluxe, Nights with Nights, Extreme with Extreme).

## 2. Play
1. Start Peggle from Steam as usual: a small **Peggle Online** window opens.
2. The host clicks **Host a game** and tells the friend the code (e.g. `4821`).
3. The friend types the code and clicks **Join**.
4. Both: **Duel → Play a Friend → Play Now**.

Nobody has to be ready at the same moment: the friend can join minutes later, and whoever
joins last gets the other player's game (same level, pegs, characters, scores).
**The host decides the level and characters**: the friend can pick anything (even Random);
as soon as they join, their game is replaced with the host's.
While the opponent shoots you see their aim and their shot live; your cannon is locked.

In the online Duel each player moves only on their own turn; until the friend is connected
neither can shoot. When playing online the game runs in a window so the title bar can show
the status.

**FSR upscaling** (since v4.0; Peggle Nights and Extreme since v4.4): the game opens in a large, resizable window (the biggest 4:3
size that fits your screen, e.g. 1600x1200 on 1440p), upscaled on the GPU with AMD FSR through
[cnc-ddraw](https://github.com/FunkyFr3sh/cnc-ddraw) (MIT), as smooth as the original. It also applies
when playing solo; the game's "3D acceleration" setting is turned off only while it is running.
To disable it: `upscaling=0` in `peggle-online.ini`.

If the connection drops the game **pauses** (even the ball in flight stops) and the title says
*CONNECTION LOST*. When the other player is back, the interrupted shot is replayed from the start
on both PCs and play resumes from the same point. If the shooter closes the game, that shot is
cancelled and the turn restarts. If the host reopens the game, they get the same code back for 3 hours.

To play alone there is the **Play solo** button. In every game the mod opens Duel mode, all levels
and the Challenges from the start, and makes all the characters selectable (Peggle Extreme only has
Bjorn). To use
the original progression locks, set `unlock=0` in the `[online]` section of `peggle-online.ini`
(older versions called it `sblocca`).

**Removing the mod:** Steam → your Peggle game → Properties → Installed Files → *Verify integrity of
game files*, then delete `ddraw.dll` from the game folder.

## How it works
- The host opens a free Cloudflare tunnel (`cloudflared.exe`, started and stopped with the game):
  the connection goes peer-to-peer through Cloudflare, with no server of ours.
- The tunnel address is published on [ntfy.sh](https://ntfy.sh) under the code; the friend's game
  reads it from there. The code lasts ~12 hours and is republished every hour.
- The 4 digits are also used to authenticate, with SPEKE (password-authenticated key exchange,
  2048-bit MODP group): someone who doesn't know the code cannot try combinations offline, every
  attempt is a live connection, and after 20 wrong ones the host stops accepting.
  Only 10,000 codes exist: fine for a game between friends, don't use it for anything else.
- The mod recognises the Steam builds of Peggle Deluxe 1.01 and 1.0.2 and of Peggle Nights and Peggle Extreme by SHA-256.
  Use the original files of the same game edition, including the `properties` folder.
  With an unknown executable the launcher starts the game in solo mode.
- **The mod is compiled on your PC.** There is no prebuilt mod to download: the installer fetches the
  source of the release tag from this repository and compiles it with [Zig](https://ziglang.org)
  (a C/C++ compiler, downloaded from ziglang.org: about 60 MB on Linux, 100 MB on Windows, deleted
  afterwards). Zig, [cnc-ddraw](https://github.com/FunkyFr3sh/cnc-ddraw) and cloudflared come from
  their official releases, pinned and checked against SHA-256 before anything runs.
- The game stays identical on both PCs because on every turn the host sends the complete state
  and every shot is replayed deterministically. Details in [DESIGN.md](DESIGN.md).
- Peggle Nights support: the game addresses come from our own disassembly, cross-checked with the
  reverse-engineering notes of [supermandrew/peggleonline](https://github.com/supermandrew/peggleonline) (MIT),
  a different Nights online mod. Peggle Extreme runs on the Deluxe engine: its addresses were found by
  matching Deluxe 1.01's code.

On Linux, inside Steam, the launcher makes the game use ALSA audio instead of PulseAudio: with
PulseAudio, Proton hung for about a minute at start-up ("not responding"). Sound still goes through PipeWire.

If the code doesn't work, check whether the host's window title says **READY**.
To find the logs on both PCs, open **Steam → your Peggle game → Properties → Installed Files →
Browse**. `peggle-online.log` shows start-up and connection, `cloudflared.log` shows the tunnel.

## Safety & transparency

**What it changes.** The installer backs up the original files, then puts these in your Peggle
folder: `bass.dll` (a proxy that forwards to the original, kept as `bass_orig.dll`, and hooks the
game in memory), `Peggle.exe` / `PeggleNights.exe` / `PeggleExtreme.exe` (the launcher window), `PeggleGame.exe` (the real game,
extracted from your own copy), `cloudflared.exe`, and the cnc-ddraw files (`ddraw.dll`, `Shaders/`). Outside that folder it only sets a few
per-user display/audio values (the game's own Steam registry key; Wine overrides under Proton), and puts the display
ones back when the game exits.

**What goes over the network.**
- `ntfy.sh` receives the 4-digit code, a random host ID and the tunnel hostname. Nothing else.
- Cloudflare carries the game traffic through the tunnel.
- With the tunnel (the default) the host's game accepts connections only from the local
  `cloudflared`, and every connection must pass the code check before anything is processed.
- No telemetry, no accounts, no ads.

**Risks to know about.**
- The code has only 10,000 values: play with people you know and don't reuse the code.
- Both players must run the same mod version; the game refuses to connect otherwise.
- Antivirus software may flag `bass.dll` or the launcher (a DLL proxy with in-memory hooks looks
  like a game cheat to heuristics) or `cloudflared.exe` (a legitimate tunnelling tool).
- Needs Windows 10 or newer (or Linux with Proton): the mod uses the Universal C Runtime.
- It's an unofficial game mod: if you wouldn't run one on a PC, don't install it there.

**Check it yourself.** You don't have to trust the author: what runs is built on your PC from the
code you can read here.
- Read the sources: [`mod.c`](mod.c), [`launcher.c`](launcher.c), [`ntfy.h`](ntfy.h), [`upnp.cpp`](upnp.cpp)
  (about 1,800 lines of C/C++ in total). This repository contains no binaries.
- Read the installers ([`install.sh`](install.sh), [`install.ps1`](install.ps1)): every download is an
  official release (ziglang.org, cnc-ddraw's and Cloudflare's GitHub) checked against a pinned SHA-256,
  and the mod's source comes from the same tag as the installer.

## Files
- `launcher.c` → `PeggleLauncher.exe`, installed as `Peggle.exe` / `PeggleNights.exe` / `PeggleExtreme.exe` (the small window).
- `mod.c`, `game_build.h`, `ntfy.h`, `upnp.cpp`, `bass.def` → `bass.dll`, the mod (forwards everything to the original `bass_orig.dll`).
- `install.sh`, `install.ps1`, `Install-Peggle-Deluxe-Online.cmd` (also as `Install-Peggle-Online.cmd`), `Install-Peggle-Nights-Online.cmd`, `Install-Peggle-Extreme-Online.cmd`: installers.
- `build.sh`: builds both with Zig, the same commands the installers run.

## Diagrams

What starts when you launch Peggle from Steam, and where the data goes:

```mermaid
flowchart LR
    subgraph PCH["Host's PC"]
        LH["Peggle.exe<br/>(small window)"] -->|starts| GH["PeggleGame.exe<br/>+ bass.dll (mod)"]
        GH -->|starts| CH["cloudflared<br/>tunnel"]
    end
    subgraph PCO["Friend's PC"]
        LO["Peggle.exe<br/>(small window)"] -->|starts| GO["PeggleGame.exe<br/>+ bass.dll (mod)"]
        GO -->|starts| CO["cloudflared<br/>access"]
    end
    CH <-->|TLS| CF(("Cloudflare"))
    CO <-->|TLS| CF
    GH -.->|"code → tunnel address"| N[("ntfy.sh")]
    N -.->|"reads the address"| GO
```

One game, step by step:

```mermaid
sequenceDiagram
    participant H as Host (mod)
    participant N as ntfy.sh
    participant O as Friend (mod)
    H->>N: reserves code 4821
    H->>H: opens the Cloudflare tunnel
    H->>N: 4821 → tunnel address
    O->>N: looks up 4821
    N-->>O: tunnel address
    O->>H: connects through Cloudflare
    H->>O: SPEKE: keys derived from the code
    O->>H: proof of knowing the code
    H->>O: proof of knowing it too
    H->>O: full state (level, pegs, characters, scores)
    loop every turn
        Note over H,O: only the player on turn shoots, the other cannon is locked
        H->>O: aim, shot and clicks of the shooter (or vice versa)
        O->>H: confirmation: same result
        H->>O: new full state
    end
    Note over H,O: connection lost → both pause,<br/>when back the interrupted shot restarts from the beginning
```

## License
[MIT](LICENSE) for the code in this repository. [cnc-ddraw](https://github.com/FunkyFr3sh/cnc-ddraw), downloaded by the installer, is MIT as well.
Peggle is a trademark of its owners; no game assets are distributed here.
