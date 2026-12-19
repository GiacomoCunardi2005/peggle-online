# Peggle Deluxe – online Duel (design notes)

These are the original design notes. The current transport is a Cloudflare tunnel plus
ntfy.sh for the code (see README); the game-side reasoning below still holds.

## How the game works (studied on the Steam binary + the Thunderball / Haggle decompilations)

- `Peggle.exe` is a PopCap DRM wrapper: the real game is a second EXE appended at the end
  (offset 0x1C51A2), which the wrapper extracts and runs. Base 0x400000, no ASLR, so the
  Thunderball/Haggle addresses are also valid at runtime.
- The game loads `.\bass.dll` with `LoadLibrary` from its own folder: a **proxy bass.dll**
  (forwarding everything to the real one, renamed `bass_orig.dll`) is the simplest hook
  point. No external loader needed.
- The Duel is turn-based on one PC ("hotseat"). `LogicMgr` holds
  - `+0x004` state (1 PreShot, 2 Shot, 3 PostShot, ...)
  - `+0x008` tick counter (100 Hz, fixed-step logic)
  - `+0x124` is_duel, `+0x128` player to move (0/1)
  - `+0x244[2]` "player controlled by the computer" (Duel against the CPU)
  - `+0xc4` list of clicks during the shot with their tick (used by the replay)
- **The game's replay is deterministic**: `Board::GetSyncPoint()` serialises the whole
  game state in memory, then the game restores it with `SetSyncPoint()` and re-runs the
  shot from only the angle + click times. So a shot is reproduced exactly given:
  initial state + angle + clicks with ticks.
- The only RNG is the global Mersenne Twister (0x686840), seeded with `GetTickCount()` at
  start-up: different on two PCs, so it has to be synchronised.

## Decision: peer-to-peer (host/guest), no dedicated server

| | P2P host/guest | Dedicated server |
|---|---|---|
| Traffic | a few bytes per shot (turn-based) | same |
| Latency | irrelevant (you wait for the shot) | same |
| Cost/maintenance | none | an always-on server |
| Problem | NAT: the host must be reachable | none |

Turn-based with 2 players, a server adds nothing except NAT traversal. So: **P2P TCP, the
host is authoritative over the state**. For NAT the original plan was UPnP (`NATUPnP`),
manual port forwarding, or a virtual network (Tailscale / ZeroTier); the shipped version
uses a free Cloudflare quick tunnel instead.

## Protocol (authoritative host, "snapshot + shot")

1. Connection: the host listens, the guest connects. Handshake with the mod version.
2. Start of game: the host starts the duel; when the first turn begins it sends the
   snapshot (`GetSyncPoint`); the guest applies it (`SetSyncPoint`): same level, same
   orange pegs, same characters.
3. Turn: whoever has the turn plays normally; on the other PC local input is blocked.
   When the shot starts `{tick, angle}` is sent, and during flight the clicks (flippers,
   bomb, ...) with their tick. The watching PC stays a few ticks behind and never passes
   the last confirmed tick, so the shot is seen live.
4. End of shot: the host sends the snapshot again; if the guest diverges it resyncs
   (self-correcting, no games "broken" by a desync).

## Testing
The game runs under Proton (Steam prefix). Local tests: two instances on the same machine
connected over 127.0.0.1, then a real test between two networks.
