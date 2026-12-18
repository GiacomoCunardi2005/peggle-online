# Peggle Online

Gioca il **Duello** di Peggle Deluxe (Steam) con un amico, anche su un'altra rete.
Per collegarvi vi scambiate solo un **codice di 4 cifre**. Niente porte da aprire sul router, niente account.

## 1. Installa (una volta, tutti e due)

**Windows:** scarica [Installa-Peggle-Online.cmd](https://github.com/GiacomoCunardi2005/peggle-online/releases/latest/download/Installa-Peggle-Online.cmd)
e aprilo con doppio clic. Se Windows dice "PC protetto", clicca *Ulteriori informazioni* → *Esegui comunque*.

**Linux** (Steam + Proton), incolla nel terminale:
```bash
curl -fsSL https://raw.githubusercontent.com/GiacomoCunardi2005/peggle-online/v3.2/install.sh | bash
```

## 2. Gioca
1. Avvia Peggle da Steam come sempre: si apre una finestrella **Peggle Online**.
2. Chi ospita clicca **Ospita una partita** e legge il codice (es. `4821`) all'amico.
3. L'amico scrive il codice e clicca **Unisciti**.
4. Tutti e due: **Duello → Play a Friend → Play Now**.

Non serve fare le cose nello stesso momento: l'amico può entrare anche minuti dopo, e chi
entra per ultimo si ritrova la partita dell'altro (stesso livello, pioli, personaggi, punteggi).
**Livello e personaggi li decide chi ospita**: l'amico può scegliere quello che vuole (anche
Random), appena entra il suo gioco viene sostituito con quello dell'host.
Mentre tira l'avversario vedi la sua mira e il suo tiro in diretta; il tuo cannone è bloccato.

Nel Duello online ognuno muove solo nel proprio turno; finché l'amico non è collegato nessuno
dei due può tirare. Giocando online il gioco parte in finestra, così il titolo mostra lo stato.

Se la connessione cade la partita va **in pausa** (anche la pallina in volo si ferma) e il titolo
dice *CONNESSIONE PERSA*. Quando l'altro torna, il tiro interrotto viene rigiocato dall'inizio
sui due PC e si riprende dallo stesso punto. Se chi stava tirando chiude il gioco, quel tiro
si annulla e si riparte dall'inizio del turno. Riaprendo il gioco l'host ritrova lo stesso
codice per 3 ore.

Per giocare da soli c'è il pulsante **Gioca da solo**. Il Duello è già sbloccato anche senza
aver finito lo Stage 1.

**Togliere la mod:** Steam → Peggle → Proprietà → File installati → *Verifica integrità dei file*.

## Come funziona
- Chi ospita apre un tunnel Cloudflare gratuito (`cloudflared.exe`, avviato e chiuso col gioco):
  la connessione è peer-to-peer attraverso Cloudflare, senza server nostri.
- L'indirizzo del tunnel viene pubblicato su [ntfy.sh](https://ntfy.sh) sotto il codice; il gioco
  dell'amico lo legge da lì. Il codice vale ~12 ore e viene ripubblicato ogni ora.
- Le 4 cifre servono anche ad autenticarsi, con SPEKE (scambio di chiavi autenticato dal
  codice, gruppo MODP 2048 bit): chi non conosce il codice non può provare combinazioni fuori
  linea, ogni tentativo è una connessione e dopo 20 sbagliati l'host smette di accettare.
  Restano 10.000 codici possibili: per una partita tra amici va bene, non usarlo per altro.
- Gli installer scaricano versioni fisse e controllano lo SHA-256 di ogni file prima di
  toccare il gioco; la mod si attiva solo sull'eseguibile esatto di Peggle Deluxe 1.01.
- La partita resta identica perché a ogni turno l'host manda lo stato completo e ogni tiro
  viene rigiocato in modo deterministico. Dettagli in [PIANO.md](PIANO.md).

Problemi? Guarda `peggle-online.log` e `cloudflared.log` nella cartella del gioco.

## File
- `launcher.c` → `PeggleLauncher.exe`, installato come `Peggle.exe` (la finestrella).
- `mod.c`, `ntfy.h`, `upnp.cpp`, `bass.spec` → `bass.dll`, la mod (inoltra tutto alla `bass_orig.dll` originale).
- `install.sh`, `install.ps1`, `Installa-Peggle-Online.cmd`: installer.
- `build.sh`: compila tutto con `winegcc` (Wine ≥ 9). Solo Peggle Deluxe 1.01 di Steam.
