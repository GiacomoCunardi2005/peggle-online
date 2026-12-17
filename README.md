# Peggle Online

Gioca il **Duello** di Peggle Deluxe (Steam) con un amico su un'altra rete.
Non serve aprire porte sul router: la mod apre da sola un tunnel Cloudflare all'avvio del gioco.

## Installazione: un comando

Chi **ospita** la partita (host):

**Windows** (PowerShell):
```powershell
& ([scriptblock]::Create((irm https://raw.githubusercontent.com/GiacomoCunardi2005/peggle-online/main/install.ps1))) host
```
**Linux** (Steam + Proton):
```bash
curl -fsSL https://raw.githubusercontent.com/GiacomoCunardi2005/peggle-online/main/install.sh | bash -s -- host
```

Chi **si collega** (ospite): stesso comando con `join` al posto di `host`.

Per tornare al gioco normale: stesso comando con `off`.

## Come si gioca
1. L'host avvia Peggle da Steam. Il titolo della finestra mostra un indirizzo
   `qualcosa.trycloudflare.com`, già copiato negli appunti: mandalo all'amico (chat, WhatsApp…).
2. L'ospite **copia** quell'indirizzo e avvia Peggle: il gioco lo legge dagli appunti e si collega.
   Il titolo della finestra dice "connesso all'host".
3. Entrambi: **Duello → Play a Friend → Play Now**. L'ospite si sincronizza da solo con la
   partita dell'host (livello, pioli, personaggi).
4. Mentre gioca l'avversario vedi la sua mira e il suo tiro in diretta; il tuo cannone è bloccato.

L'indirizzo cambia ogni volta che l'host riavvia il gioco.

## Cosa fa l'installer
Nella cartella del gioco:
- rinomina `bass.dll` in `bass_orig.dll` e mette la `bass.dll` della mod, che inoltra tutto all'originale;
- scarica `cloudflared.exe` dalle release ufficiali di Cloudflare;
- sostituisce `Peggle.exe` con il gioco contenuto al suo interno, senza il launcher DRM che su Proton
  resta su schermo nero (l'originale resta in `Peggle_steam.exe`);
- scrive `peggle-online.ini` con `sblocca=1`, che sblocca il Duello senza finire lo Stage 1.

Se l'installer non trova il gioco: aggiungi `-PeggleDir "C:\percorso\Peggle Deluxe"` (Windows) oppure
esegui `PEGGLE_DIR="/percorso/Peggle Deluxe"` prima di `bash` (Linux).

## peggle-online.ini
```ini
[online]
; host, join oppure off
mode=host
; join: indirizzo dell'host (vuoto = dagli appunti; anche un IP, se avete una VPN o una porta aperta)
address=
port=27615
sblocca=1
; 0 = niente Cloudflare: l'host usa UPnP o una porta TCP aperta a mano
tunnel=1
```
Problemi? Guarda `peggle-online.log` e `cloudflared.log` nella cartella del gioco.

## Compilare
`build.sh` (serve `winegcc` di Wine). Codice: `mod.c` (sincronizzazione, hook, tunnel), `upnp.cpp`,
`bass.spec` (inoltro delle funzioni BASS). Solo Peggle Deluxe 1.01 di Steam.
