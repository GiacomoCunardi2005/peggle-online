# Peggle Deluxe – Duello online (piano)

## Come funziona oggi (studiato sul binario Steam + decompilazione Thunderball + Haggle)

- `Peggle.exe` è un wrapper DRM PopCap: il gioco vero è un secondo EXE incollato in coda
  (offset 0x1C51A2), che il wrapper estrae ed esegue. Base 0x400000, nessun ASLR,
  quindi gli indirizzi di Thunderball/Haggle valgono anche a runtime.
- Il gioco carica `.\bass.dll` con `LoadLibrary` dalla cartella del gioco: una
  **bass.dll proxy** (inoltra tutto alla vera, rinominata `bass_orig.dll`) è il punto di
  aggancio più semplice. Non serve un loader esterno.
- Il duello è a turni sullo stesso PC ("hotseat"): `LogicMgr` tiene
  - `+0x004` stato (1 PreShot, 2 Shot, 3 PostShot, …)
  - `+0x008` contatore di tick (100 Hz, logica a passo fisso)
  - `+0x124` è_duello, `+0x128` giocatore di turno (0/1)
  - `+0x244[2]` "giocatore controllato dal computer" (duello contro la CPU)
  - `+0xc4` lista dei click durante il tiro con il loro tick (serve al replay)
- **Il replay del gioco è deterministico**: `Board::GetSyncPoint()` serializza tutto lo
  stato della partita in memoria, poi il gioco lo ripristina con `SetSyncPoint()` e
  riesegue il tiro usando solo angolo + tempi dei click. Quindi un tiro si ricrea
  identico sapendo: stato iniziale + angolo + click con tick.
- L'unico RNG è il Mersenne Twister globale (0x686840), inizializzato con
  `GetTickCount()` all'avvio: diverso su due PC, quindi va sincronizzato.

## Decisione: peer-to-peer (host/ospite), niente server dedicato

| | P2P host/ospite | Server dedicato |
|---|---|---|
| Traffico | pochi byte a tiro (gioco a turni) | uguale |
| Latenza | irrilevante (si aspetta il tiro) | irrilevante |
| Costi/manutenzione | zero | serve un server sempre acceso |
| Problema | NAT: l'host deve essere raggiungibile | nessuno |

A turni e con 2 giocatori un server non aggiunge niente tranne il NAT traversal.
Quindi: **P2P TCP, l'host è autoritativo sullo stato**. Per il NAT:
1. UPnP automatico sul router dell'host (API Windows `NATUPnP`, già nel sistema);
2. se il router non lo consente: port forwarding manuale della porta, oppure una
   rete virtuale (Tailscale / ZeroTier) che fa sembrare i due PC sulla stessa LAN.
Un piccolo relay si aggiunge solo se 1 e 2 non bastano a nessuno.

## Protocollo (host autoritativo, "snapshot + tiro")

1. Connessione: l'host ascolta, l'ospite si connette. Handshake con la versione della mod.
2. Inizio partita: l'host avvia il duello; quando il primo turno parte invia lo
   snapshot (`GetSyncPoint`); l'ospite lo applica (`SetSyncPoint`): stesso livello,
   stessi pioli arancioni, stessi personaggi.
3. Turno: chi è di turno gioca normalmente; sull'altro PC l'input locale è bloccato.
   Quando parte il tiro si invia `{tick, angolo}`, durante il volo i click (flipper,
   bomba, ecc.) con il loro tick. Il PC che guarda resta indietro di qualche tick e
   non supera mai l'ultimo tick confermato, così il tiro si vede dal vivo.
4. Fine tiro: l'host invia di nuovo lo snapshot; se l'ospite diverge si riallinea
   (auto-correzione, niente partite "rotte" per un desync).

## Fasi
1. Proxy `bass.dll` + hook + log su file.
2. Rete: host/join, UPnP, messaggi a lunghezza fissa su TCP.
3. Sync snapshot all'inizio del turno, blocco input dell'avversario.
4. Tiro dal vivo (angolo + click con tick), correzione a fine tiro.
5. UI minima: host/join, testo a schermo con lo stato.

## Test
Il gioco gira con Proton (prefisso di Steam). Per i test locali: due istanze sulla
stessa macchina collegate a 127.0.0.1, poi una prova vera tra due reti.
