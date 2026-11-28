# Installare `3dp`

`3dp` e' il servizio locale della stampante: un solo programma, con la pagina di gestione, la riga
di comando, lo storico e il caricamento del firmware. Non servono Kafka, backend, database o
Arduino IDE. Il pacchetto contiene anche il firmware per la scheda e una stampante simulata per
provare tutto senza hardware.

| Sistema | Pacchetto |
|---|---|
| Windows 10/11, 64 bit | `3dp-windows-x64.zip` |
| Linux x86_64 (Ubuntu 22.04+, Debian 12+, Mint 21+) | `3dp-linux-x64.tar.gz` |
| Linux ARM 64 bit (Raspberry Pi 4/5 con Raspberry Pi OS 64 bit, bookworm) | `3dp-linux-arm64.tar.gz` |
| Altro (Raspberry Pi OS 32 bit, distribuzioni piu' vecchie) | dai sorgenti: [LINUX.md](LINUX.md) |

I pacchetti sono nelle [release](https://github.com/AEndrix03/3DP-Driver-Core/releases).

## Windows

In PowerShell (non serve aprirla come amministratore):

```powershell
irm https://github.com/AEndrix03/3DP-Driver-Core/releases/latest/download/install.ps1 | iex
```

Oppure scaricare `3dp-windows-x64.zip`, estrarlo e lanciare `install.ps1` dalla cartella estratta
(tasto destro, "Esegui con PowerShell").

L'installazione fa queste cose:

- copia il programma in `%LOCALAPPDATA%\Programs\3dp`;
- aggiunge il comando `3dp` ai terminali nuovi;
- crea nel menu Start le voci *3DP*, *3DP - stampante simulata* e *3DP - carica il firmware*;
- controlla il driver della scheda (vedi sotto).

Opzioni (con l'installazione da Internet, si passano cosi':
`& ([scriptblock]::Create((irm <indirizzo di install.ps1>))) -Startup`):

| Opzione | Effetto |
|---|---|
| `-Startup` | il servizio parte all'accesso a Windows, in una finestra ridotta a icona |
| `-Flash` | alla fine carica il firmware sulla scheda collegata |
| `-Version v0.1.0` | una release precisa invece dell'ultima |
| `-Uninstall` | toglie programma, voci del menu e PATH; i dati restano |

**Driver della scheda.** Le schede clone con il chip CH340 non funzionano con il driver WCH 3.8 o
3.9: l'errore e' `cannot configure COM3 (error 31)`. Funziona il 3.5.2019.1. Se l'installazione
avvisa del driver sbagliato, da un PowerShell **amministratore**:

```powershell
pnputil /enum-drivers | Select-String -Context 1,4 ch341ser   # trova il pacchetto: oemNN.inf
pnputil /delete-driver oemNN.inf /uninstall /force           # NN dal comando sopra
```

Poi si installa il 3.5.2019.1 di WCH. Windows Update tende a rimettere quello nuovo: se torna
l'errore, si ripete.

## Linux

```bash
curl -fsSL https://github.com/AEndrix03/3DP-Driver-Core/releases/latest/download/install.sh | bash
```

Oppure scaricare il `.tar.gz`, estrarlo e lanciare `./3dp/install.sh`.

L'installazione fa queste cose:

- copia il programma in `~/.local/lib/3dp` e crea il comando `~/.local/bin/3dp`;
- poi chiede, prima di usare `sudo`:
  - di dare all'utente l'accesso alle porte seriali (gruppo `dialout`, `uucp` su Arch). Dopo bisogna
    uscire e rientrare nella sessione;
  - di creare `/dev/3dp`, un nome fisso per la scheda, e tenere ModemManager lontano dalla porta;
- avvisa se c'e' `brltty`, che su Ubuntu si prende le schede CH340.

Opzioni (con `curl ... | bash -s -- <opzioni>`):

| Opzione | Effetto |
|---|---|
| `--service` | avvio automatico con systemd (servizio dell'utente); `sudo loginctl enable-linger $USER` lo fa partire anche senza login |
| `--flash` | alla fine carica il firmware sulla scheda collegata |
| `--yes` | risponde si' alle domande |
| `--version v0.1.0` | una release precisa |
| `--prefix <cartella>` | altrove invece di `~/.local` |

## Primo avvio

1. **Senza scheda**: `3dp serve --sim --open` (o *3DP - stampante simulata* nel menu Start). Si
   apre la pagina con una stampante simulata: il firmware vero, compilato per il PC.
2. **Firmware sulla scheda**, una volta e a ogni aggiornamento: collegare la scheda e lanciare
   `3dp flash`.
3. **Stampante**: `3dp serve --open` (o *3DP* nel menu Start, o doppio clic su `3dp.exe`). La
   pagina e' su http://127.0.0.1:7333.

La porta della scheda si trova da sola:

1. `/dev/3dp` se esiste;
2. altrimenti l'unico adattatore da Arduino collegato (CH340, Arduino, FTDI, CP210x);
3. altrimenti l'unica porta USB.

`3dp ports` mostra le porte e quale verrebbe scelta. Con piu' schede collegate si sceglie con
`--port COM5` o `--port /dev/ttyUSB1`.

## Firmware: `3dp flash`

Carica sulla scheda il firmware incluso nel programma, quello che va con questa versione del
driver. Non servono avrdude o Arduino IDE.

- Prima si ferma il servizio: tiene occupata la porta e `3dp flash` lo dice.
- Parla con il bootloader della scheda (Optiboot, quello delle Uno). Controlla che il chip sia un
  ATmega328P, scrive pagina per pagina e **rilegge tutto** per confrontarlo. Alla fine attende che
  il firmware nuovo si avvii.
- Il bootloader non viene toccato, quindi un caricamento interrotto (cavo staccato, errore) si
  ripete e basta.
- `3dp flash file.hex` carica un altro file, per esempio uno compilato con arduino-cli. Il file con
  bootloader incluso (`*.with_bootloader.hex`) viene rifiutato.

Se il servizio parte e dice che il firmware non risponde o e' vecchio, la cura e' `3dp flash`.

## Dove stanno le cose

| | Windows | Linux |
|---|---|---|
| Programma | `%LOCALAPPDATA%\Programs\3dp` | `~/.local/lib/3dp` |
| Dati della stampante vera: storico, G-code, `config.ini`, log, ripresa delle stampe | `%LOCALAPPDATA%\3dp\data` | `~/.local/share/3dp/data` |
| Dati della stampante simulata | `%LOCALAPPDATA%\3dp\sim` | `~/.local/share/3dp/sim` |

`--data <cartella>` usa un'altra cartella. Se nella cartella da cui si lancia `3dp` c'e' una
`3dp-data`, si usa quella, come prima dell'installazione: chi lavora dal repository non perde lo
storico.

Il profilo di PrusaSlicer e' nel pacchetto (`config/slicer`). PrusaSlicer va installato a parte, se
si vogliono affettare i modelli dalla pagina: viene cercato nel PATH e nelle cartelle di
installazione standard; altrimenti si indica nella configurazione.

## Aggiornare e disinstallare

- **Aggiornare**: si rilancia l'installazione, che sostituisce il programma e lascia i dati. Su
  Windows il servizio va chiuso prima. Su Linux, se gira con systemd, viene fermato e riavviato. Poi
  `3dp flash`, se la release cambia il firmware.
- **Disinstallare**:
  - Windows: `install.ps1 -Uninstall`.
  - Linux: `rm -rf ~/.local/lib/3dp ~/.local/bin/3dp`; se presenti, anche
    `~/.config/systemd/user/3dp.service` e `/etc/udev/rules.d/99-3dp.rules`.
  - In entrambi i casi i dati restano dove indicato sopra.

## Problemi

| Messaggio | Causa e rimedio |
|---|---|
| `no serial port found` | scheda non vista: cavo solo di alimentazione, driver CH340 mancante (Windows), `brltty` (Linux) |
| `no Arduino board found, choose with --port` | ci sono porte, ma nessuna sembra una scheda Arduino: `3dp ports`, poi `--port` |
| `cannot configure COM3 (error 31)` | driver WCH 3.8/3.9 sui cloni CH340: vedi "Driver della scheda" |
| `the port is in use by another program` | un altro `3dp`, Arduino IDE o un monitor seriale ha la porta |
| `Permission denied` (Linux) | utente non ancora nel gruppo `dialout`: uscire e rientrare |
| `the firmware did not answer` | scheda nuova o con un altro programma: `3dp flash` |
| `the board probably runs an older firmware` | `3dp flash` |
| `the bootloader did not answer` (flash) | non e' una Uno con Optiboot, oppure la porta e' sbagliata o occupata |
| `the program does not start on this system` (Linux) | glibc piu' vecchia della 2.35: compilare dai sorgenti, [LINUX.md](LINUX.md) |

## Dai sorgenti

Servono `g++` (C++17) e SQLite. Su Windows, MSYS2 MinGW64:
`pacman -S mingw-w64-x86_64-gcc mingw-w64-x86_64-sqlite3`. Su Linux, `libsqlite3-dev`.

```bash
tools/build_local.sh                                  # build-local/3dp
tools/build_local.sh --sim                            # con la stampante simulata (repo del firmware accanto)
tools/build_local.sh --sim --firmware firmware.hex    # anche con il firmware da caricare con 3dp flash
```

I pacchetti delle release li fa la CI (`.github/workflows/release.yml`):

- a ogni push su `develop` o su un ramo `feat/**` li produce come artifact;
- a ogni tag `v*` li pubblica in una release, con gli script di installazione accanto.

Prima di pubblicarli, la CI prova `install.sh` e `install.ps1` su macchine pulite.
