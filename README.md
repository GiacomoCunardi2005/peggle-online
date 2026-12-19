# Peggle Online

Gioca il **Duello** di Peggle Deluxe (Steam) con un amico, anche su un'altra rete.
Per collegarvi vi scambiate solo un **codice di 4 cifre**. Niente porte da aprire sul router, niente account.

## 1. Installa (una volta, tutti e due)

**Windows:** scarica [Installa-Peggle-Online.cmd](https://github.com/GiacomoCunardi2005/peggle-online/releases/latest/download/Installa-Peggle-Online.cmd)
e aprilo con doppio clic. Se Windows dice "PC protetto", clicca *Ulteriori informazioni* → *Esegui comunque*.

**Linux** (Steam + Proton), incolla nel terminale:
```bash
curl -fsSL https://raw.githubusercontent.com/GiacomoCunardi2005/peggle-online/v4.0/install.sh | bash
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
**Upscaling FSR** (da v4.0): il gioco si apre in una finestra grande (la misura 4:3 più grande che sta
sullo schermo, es. 1600x1200 su 1440p) e ridimensionabile, ingrandito sulla scheda video con AMD FSR
tramite [cnc-ddraw](https://github.com/FunkyFr3sh/cnc-ddraw) (MIT), fluido come l'originale. Vale anche
giocando da soli; l'"accelerazione 3D" del gioco viene spenta solo mentre è aperto. Per disattivarlo:
`upscaling=0` in `peggle-online.ini`.

Se la connessione cade la partita va **in pausa** (anche la pallina in volo si ferma) e il titolo
dice *CONNESSIONE PERSA*. Quando l'altro torna, il tiro interrotto viene rigiocato dall'inizio
sui due PC e si riprende dallo stesso punto. Se chi stava tirando chiude il gioco, quel tiro
si annulla e si riparte dall'inizio del turno. Riaprendo il gioco l'host ritrova lo stesso
codice per 3 ore.

Per giocare da soli c'è il pulsante **Gioca da solo**. La mod rende selezionabili i livelli
e i dieci personaggi fin da subito. Per usare i blocchi della progressione originale,
imposta `sblocca=0` nella sezione `[online]` di `peggle-online.ini`.

**Togliere la mod:** Steam → Peggle → Proprietà → File installati → *Verifica integrità dei file*,
poi cancella `ddraw.dll` dalla cartella del gioco.

## Come funziona
- Chi ospita apre un tunnel Cloudflare gratuito (`cloudflared.exe`, avviato e chiuso col gioco):
  la connessione è peer-to-peer attraverso Cloudflare, senza server nostri.
- L'indirizzo del tunnel viene pubblicato su [ntfy.sh](https://ntfy.sh) sotto il codice; il gioco
  dell'amico lo legge da lì. Il codice vale ~12 ore e viene ripubblicato ogni ora.
- Le 4 cifre servono anche ad autenticarsi, con SPEKE (scambio di chiavi autenticato dal
  codice, gruppo MODP 2048 bit): chi non conosce il codice non può provare combinazioni fuori
  linea, ogni tentativo è una connessione e dopo 20 sbagliati l'host smette di accettare.
  Restano 10.000 codici possibili: per una partita tra amici va bene, non usarlo per altro.
- Il codice riconosce le build di Peggle Deluxe 1.01 e 1.0.2 di Steam tramite SHA-256.
  Usa i file originali della stessa edizione del gioco, inclusa la cartella `properties`.
  Con un eseguibile sconosciuto il launcher avvia il gioco in solitaria.
- Gli installer scaricano versioni fisse e controllano lo SHA-256 dei file scaricati prima di
  toccare il gioco.
- La partita resta identica perché a ogni turno l'host manda lo stato completo e ogni tiro
  viene rigiocato in modo deterministico. Dettagli in [PIANO.md](PIANO.md).

Su Linux, dentro Steam, la finestrella fa usare al gioco l'audio ALSA invece di PulseAudio: con PulseAudio
Proton restava bloccato circa un minuto all'avvio ("non risponde"). Il suono passa comunque da PipeWire.

Se il codice non funziona, controlla se il titolo della finestra di chi ospita dice **PRONTO**.
Per trovare i log su entrambi i PC, apri **Steam → Peggle Deluxe → Proprietà → File
installati → Sfoglia**. `peggle-online.log` mostra l'avvio e la connessione, mentre
`cloudflared.log` mostra lo stato del tunnel.

## File
- `launcher.c` → `PeggleLauncher.exe`, installato come `Peggle.exe` (la finestrella).
- `mod.c`, `game_build.h`, `ntfy.h`, `upnp.cpp`, `bass.spec` → `bass.dll`, la mod (inoltra tutto alla `bass_orig.dll` originale).
- `install.sh`, `install.ps1`, `Installa-Peggle-Online.cmd`: installer.
- `build.sh`: compila tutto con `winegcc` (Wine ≥ 9).

## Schema

Cosa parte quando avvii Peggle da Steam, e da dove passano i dati:

```mermaid
flowchart LR
    subgraph PCH["PC di chi ospita"]
        LH["Peggle.exe<br/>(finestrella)"] -->|avvia| GH["PeggleGame.exe<br/>+ bass.dll (mod)"]
        GH -->|avvia| CH["cloudflared<br/>tunnel"]
    end
    subgraph PCO["PC dell'amico"]
        LO["Peggle.exe<br/>(finestrella)"] -->|avvia| GO["PeggleGame.exe<br/>+ bass.dll (mod)"]
        GO -->|avvia| CO["cloudflared<br/>access"]
    end
    CH <-->|TLS| CF(("Cloudflare"))
    CO <-->|TLS| CF
    GH -.->|"codice → indirizzo tunnel"| N[("ntfy.sh")]
    N -.->|"legge l'indirizzo"| GO
```

Una partita, passo per passo:

```mermaid
sequenceDiagram
    participant H as Host (mod)
    participant N as ntfy.sh
    participant O as Amico (mod)
    H->>N: prenota il codice 4821
    H->>H: apre il tunnel Cloudflare
    H->>N: 4821 → indirizzo del tunnel
    O->>N: cerca 4821
    N-->>O: indirizzo del tunnel
    O->>H: si collega attraverso Cloudflare
    H->>O: SPEKE: chiavi dal codice
    O->>H: prova di conoscere il codice
    H->>O: prova di conoscerlo anche lui
    H->>O: stato completo (livello, pioli, personaggi, punti)
    loop ogni turno
        Note over H,O: tira solo chi ha il turno, l'altro ha il cannone bloccato
        H->>O: mira, tiro e click di chi tira (o viceversa)
        O->>H: conferma: stesso risultato
        H->>O: nuovo stato completo
    end
    Note over H,O: connessione persa → pausa su entrambi,<br/>al ritorno il tiro interrotto riparte dall'inizio
```
