# 3DP-Driver-Core

Core driver engine for modular 3D printing systems.

## Features
- Modular architecture (Driver Core, Comm Interface, App)
- Future-proof (WebSocket, MQTT, gRPC communication ready)
- CMake powered
- MIT Licensed

## Build
```bash
mkdir build && cd build
cmake ..
make
```

## Test end-to-end con il firmware (senza hardware)

```bash
tests/integration/run.sh [percorso del repo 3D-Printer-Firmware]
ONLY="travel limits" tests/integration/run.sh   # solo gli scenari il cui nome contiene il testo
```

Compila il firmware reale su PC (scheda simulata: seriale, pin, timer degli step, finecorsa,
termistore) insieme al core del driver e li fa lavorare insieme. Serve solo `g++` (C++17): niente
Boost, Kafka o vcpkg. Di default il repo del firmware viene cercato in `../3D-Printer-Firmware`.
Gli stessi test girano in CI a ogni push su entrambi i repository (`.github/workflows/e2e.yml`).

Cosa verificano:

- **Protocollo**: risposte perse, comandi corrotti o persi, righe spurie, risposte stantie,
  timeout (mai trattati come successo), riavvio del firmware, risincronizzazione, numeri comando
  oltre i 16 bit.
- **Movimento**: rette esatte passo per passo, corse lunghe, estrusione senza deriva, lookahead
  (segmenti collineari fusi, velocita' negli spigoli in base all'angolo), accelerazione mai oltre
  il limite, arresto controllato con posizione esatta.
- **Homing e finecorsa**: zero sui finecorsa, homing per asse, finecorsa urtato in stampa,
  finecorsa che non scatta.
- **Termica**: regolazione, sensore assente o scollegato, mancato riscaldamento, estrusione a
  freddo, host sparito con heater acceso.
- **Lunga durata**: 19 ore di inattivita', rollover di `millis()` e `micros()`, watchdog mai lasciato
  senza reset.
- **G-code**: rette, archi, spline G5, assoluto/relativo, G92, commenti.
- **Job completi** (da file, attraverso `PrintJobManager`): stampa intera, pausa con parcheggio e
  ripresa identica a una stampa mai interrotta, annullamento, ripresa dopo un guasto di
  comunicazione (anche a driver riavviato) e dopo un riavvio del firmware.

Cosa NON possono verificare (resta alla prova sulla macchina): tempi reali dell'ATmega328P
(vedi `S11`/`PRF` nel protocollo), porta seriale reale (`RealSerialPort`), Kafka, elettronica,
termistore e meccanica.

## Ripresa di una stampa interrotta

Durante un job il driver salva in `checkpoints/<jobId>.ckpt` la prima riga di G-code non ancora
eseguita fisicamente (segue il campo `D` del firmware, non l'ultimo comando inviato) e lo stato
della macchina all'inizio di quella riga: posizione, E, velocita', modalita', temperatura, ventola.

- **Pausa** (`PrintJobManager::pauseJob`): la coda si ferma, il firmware completa i pochi segmenti
  gia' accodati, il filamento viene ritratto e l'ugello sollevato di 5 mm. `resumeJob` torna
  esattamente al punto di pausa.
- **Guasto** (timeout, riavvio del firmware, macchina in errore): la coda viene svuotata e il job
  passa a FAILED, ma il checkpoint resta. `recoverJob()` (o `resumeJob()`) ripristina lo stato,
  torna al punto di interruzione e prosegue; funziona anche dopo un riavvio del driver.
- Se il firmware si e' riavviato ha perso la posizione: X e Y vengono riazzerati sui finecorsa
  (che devono essere abilitati), Z viene assunto fermo dove era. Senza finecorsa la ripresa viene
  rifiutata.
- Viene ristampata al massimo la riga interrotta.

## Versione locale: `3dp`

Un solo programma al posto di backend, frontend e Kafka, per usare la stampante dal computer
a cui e' collegata. Il resto dell'infrastruttura resta disponibile: questa e' un'alternativa.

**Installazione con una riga, Windows o Linux, senza compilare: [INSTALL.md](INSTALL.md).** I
pacchetti contengono anche il firmware (`3dp flash`) e la stampante simulata.

Dai sorgenti:

```
tools/build_local.sh                       # servono solo g++ e SQLite (libsqlite3-dev / sqlite)
build-local/3dp serve                      # trova la scheda da solo; oppure --port COM3 / /dev/ttyUSB0
```

Su Linux, dai pacchetti del sistema all'avvio automatico: [LINUX.md](LINUX.md).
Un indirizzo con `#tests`, `#config` o `#history` apre direttamente quella scheda.

- **Servizio**: tiene la porta seriale, esegue le stampe, salva lo storico in `history.sqlite`
  e i G-code in `gcode/` nella cartella dei dati: quella dell'utente (`%LOCALAPPDATA%\3dp\data`,
  `~/.local/share/3dp/data`), oppure `3dp-data` se esiste dove si lancia `3dp`, oppure `--data`.
- **Pagina di gestione**: `http://127.0.0.1:7333`, quattro schede.
  - *Controllo*: la stampante in 3D con hotend e ugello, il percorso e la durata prevista; sotto,
    i valori letti dalla macchina (posizione eseguita, velocita', coda del firmware, movimenti al
    secondo, ritrasmissioni) e la traccia della seriale. A lato: lavoro in corso, file, ugello,
    movimento manuale.
  - *Test*: misure automatiche, stress test e prove di movimento (vedi "Misure automatiche e
    stress test" e "Test").
  - *Configurazione*: i valori scelti dall'operatore, salvati in `config.ini` nella cartella dei dati.
  - *Storico*: i lavori fatti, con gli errori e gli avvisi capitati durante ciascuno.
- **Modalita'**, indicata in alto: *Simulazione* (stampante simulata), *Pronta* (macchina vera
  ferma: comandi liberi e test), *In stampa* (macchina vera al lavoro: si osserva; restano
  pausa, ripresa, annulla, arresto e le regolazioni di velocita'; movimenti manuali e test sono
  spenti, e il servizio li rifiuta comunque).
- **Riga di comando**: lo stesso eseguibile e' il client delle stesse API, e risponde in JSON.
  E' il modo in cui uno script o un agente pilota la stampante.

| Comando | Effetto |
|---------|---------|
| `3dp serve [--port COM3] [--open]` | il servizio; senza `--port` trova la scheda, `--open` apre la pagina |
| `3dp flash [file.hex]` | carica e verifica il firmware (quello incluso nei pacchetti, se non si passa un file), vedi [INSTALL.md](INSTALL.md) |
| `3dp ports` / `version` | porte seriali e quale verrebbe scelta; versioni di driver e firmware incluso |
| `3dp status` / `history` / `diag` | stato, storico, diagnostica del firmware (`S11`) |
| `3dp home [XYZ]` | homing |
| `3dp jog x=10 y=-5 z=1 e=2 f=3000` | movimento relativo in mm |
| `3dp temp 200` / `3dp fan 50` | ugello (gradi), ventola (percento) |
| `3dp gcode "G1 X10 F3000"` | una riga di G-code; durante una stampa passa davanti al job |
| `3dp upload file.gcode` / `3dp print file.gcode` | salva nello spazio del servizio / avvia la stampa |
| `3dp check file.gcode` | cosa farebbe il driver con il file, senza stampante: comandi saltati o incompatibili, ingombro, strati, filamento, durata prevista (`estimatedSeconds`) |
| `3dp slice modello.stl [layer=0.2 infill=20 temp=205 perimeters=2 speed=45 supports=0 brim=0]` | affetta il modello con PrusaSlicer e controlla il risultato, senza stampante |
| `3dp config [chiave=valore ...]` | mostra o cambia la configurazione |
| `3dp test kind=shuttle axis=x distance=50 feed=3000 repeats=5` | prova di movimento (vedi "Test") |
| `3dp measure kind=speed axis=x` | misura automatica o stress test (vedi "Misure automatiche e stress test") |
| `3dp endstops` | stato dei finecorsa |
| `3dp pause` / `resume` / `cancel` / `clear` | controllo della stampa, azzeramento errore |
| `3dp estop` | arresto di emergenza: ferma i motori e spegne l'heater |

### Anteprima e durata prevista

Scelto un file, la pagina ne disegna il percorso (trascinare per ruotare, rotella per lo zoom,
Maiusc o tasto destro per spostare, doppio clic per reinquadrare; cursore a destra per fermarsi
a uno strato) e indica quanto durera' la stampa. Il tasto di riproduzione fa scorrere la stampa
a velocita' accelerata.

- La durata non e' una stima a velocita' costante: `GET /api/preview?file=...` fa passare il
  file per lo stesso pianificatore usato in stampa (`src/translator/GCodePreview.cpp`), con i
  limiti letti dal firmware e le regolazioni in uso, e somma la durata di ogni blocco.
- Verifica: lo scenario e2e "preview and time estimate" esegue lo stesso file sul firmware
  simulato e richiede che la stima stia entro il 5% del tempo impiegato dal generatore di step.
  Un pezzo vero (3DBenchy, 94.000 comandi) e' stato stampato per intero sulla macchina simulata.
- Restano fuori riscaldamento e homing, che non dipendono dal percorso: la pagina lo segnala.
- Il disegno della macchina (ponte mobile, hotend) e' una rappresentazione generica: non
  descrive la meccanica reale.

### Cosa viene dalla macchina e cosa no

Durante un lavoro la testina disegnata e la parte colorata del percorso seguono la **posizione
eseguita**, non le righe lette dal file. Viene dalle conferme del firmware: ogni risposta dice
fino a quale comando e' arrivata l'esecuzione, quindi posizione eseguita = posizione dell'ultimo
movimento inviato meno i movimenti inviati e non ancora completati (`src/local/WirePort.cpp`,
`GET /api/live`). La precisione e' di un movimento: dentro un movimento la pagina interpola.
Velocita' = quella nominale del movimento in esecuzione, non una misura.

Durante l'homing i movimenti li decide il firmware, che ogni 250 ms riporta la posizione dell'asse
(`HOM X AT <step>`): la pagina mostra il carrello che si muove, con la posizione letta dalla scheda.

La stessa "spia" sulla seriale tiene la traccia degli ultimi scambi: per ogni frame binario i
byte e la traduzione (`MOVE #12 X160 Y-8 E5 V60 A1000 S..J..`), per ogni risposta il testo o
`ACK #12, 3 da completare`.

### Prova a secco

Per provare meccanica e motori con un pezzo vero, prima che ci sia un hotend o senza consumare
filamento: nella scheda Controllo si sceglie "A secco" prima di avviare, oppure
`3dp print file.gcode dry=motion`. Il servizio stampa una copia del file (`*.secco.gcode`, accanto
all'originale nello spazio dei dati):

- `dry=motion`: tolti riscaldamento ed estrusione, si muovono solo X, Y e Z;
- `dry=heat`: tolto solo il riscaldamento, l'estrusore gira (da non usare con filamento caricato
  e ugello freddo; se il termistore e' attivo il firmware rifiuta comunque l'estrusione a freddo).

Percorso, velocita' e accelerazioni sono quelli della stampa vera. Senza termistore una stampa
normale si ferma subito (`NO_SENSOR`): e' la prova a secco quella da usare.

### Regolare la velocita'

Due leve, nella scheda Controllo e in Configurazione, modificabili anche a lavoro in corso:

- **Velocita' del lavoro (%)**: moltiplica le velocita' chieste dal G-code (non le ritrazioni).
  E' quella da usare se la meccanica non regge.
- **Movimenti al secondo**: tetto ai blocchi inviati alla scheda; il massimo, 678, e' quello
  misurato sul collegamento. Il pianificatore ne tiene conto (un segmento non viene percorso in
  meno del tempo che serve a inviarlo), quindi con un tetto basso i tratti corti rallentano in
  modo regolare invece di svuotare la coda del firmware.

### Configurazione

`config.ini` nella cartella dei dati, righe `chiave=valore`; si modifica dalla pagina o con
`3dp config chiave=valore ...` (`3dp config` da solo la mostra). Il driver la legge all'avvio e a
ogni modifica. Contiene le scelte dell'operatore: velocita', accelerazioni richieste, linear
advance, tetti piu' bassi di quelli del firmware per velocita'/accelerazione/giunzione, volume
usato nei controlli, guadagni PID da inviare alla scheda, slicer.

I valori che proteggono la macchina (step/mm, velocita' e accelerazioni massime, corsa, coda)
restano nel firmware: il driver li legge con `M115`, la pagina li mostra in sola lettura, e i
tetti della configurazione possono solo abbassarli. Le voci che cambiano i limiti si possono
modificare solo a macchina ferma.

### Test

Scheda Test, o `3dp test kind=... [axis= distance= feed= feed2= repeats= segment=]`. Ogni test
genera un piccolo G-code di movimenti relativi alla posizione attuale e lo esegue come un lavoro:
si vede nel visualizzatore, si puo' mettere in pausa o annullare, resta nello storico con i suoi
errori. Prima di partire il servizio controlla che ci sia corsa sufficiente.

| `kind` | Cosa fa |
|--------|---------|
| `shuttle` | un asse avanti e indietro |
| `ladder` | la stessa corsa a velocita' crescenti, da `feed` a `feed2` |
| `square`, `circle` | quadrato e cerchio (arco `G2`) su X e Y |
| `stream` | migliaia di segmenti corti: mette sotto sforzo collegamento e coda |
| `extrude` | spinge una lunghezza nota di filamento |

`3dp endstops` legge i finecorsa, `3dp diag` la diagnostica del firmware. Questi test muovono e
basta: dicono cosa ha fatto il collegamento (movimenti, ritrasmissioni, errori), non se la
meccanica ha perso passi. Per quello ci sono le misure automatiche.

### Misure automatiche e stress test

Scheda Test, o `3dp measure kind=...`. La macchina ha due sensori, i finecorsa e il termistore, e
le misure usano solo quelli: nessun valore e' stimato.

**Come si misura la posizione.** Dopo ogni prova si rifa' l'homing e il firmware riporta dove
credeva di essere quando il finecorsa e' scattato (`HOM X OK <step>`, vedi `PROTOCOL.md`). Su una
macchina che non ha perso step e' zero; altrimenti e' il numero di step persi dall'homing
precedente. La risoluzione e' di uno step (12,5 micron con 80 step/mm); la precisione vera e'
quella dell'interruttore, che si misura con `repeat` e va guardata per prima: uno scarto entro
quella dispersione non e' una perdita di step. La tolleranza predefinita e' 2 step (`tol=`).

| `kind` | Cosa misura | Parametri (predefiniti) |
|--------|-------------|-------------------------|
| `repeat` | ripetibilita' del finecorsa: media, deviazione standard, minimo-massimo su piu' contatti | `axis=x n=10` |
| `speed` | velocita' massima: va e vieni a velocita' crescenti, homing di controllo dopo ogni gradino, si ferma al primo che perde step | `axis=x distance=100 from= to= levels=6 repeats=3` |
| `accel` | accelerazione massima: tratti corti con molte inversioni, ad accelerazioni crescenti | `axis=x distance=20 from= to= levels=6 repeats=10` |
| `travel` | corsa dell'asse: va piano fino al fondo dichiarato e torna | `axis=x speed=20` |
| `tnoise` | rumore del termistore a riposo | `seconds=20` |
| `heat` | riscaldamento: tempo per arrivare, superamento, errore e oscillazione a regime, proposta di PID | `target=<preriscaldamento> hold=60 timeout=600` |
| `stress` | stress test della meccanica, con verifiche periodiche | `minutes=10 check=2 z=0 seed=1` |
| `pack` | piu' misure di fila: `name=mechanics` (finecorsa, velocita', accelerazione di X e Y, 3 minuti di stress), `thermal` (sensore, riscaldamento), `all` | |
| `steps` | step per millimetro corretti, dal valore misurato con un calibro | `axis=x commanded=100 measured=99.2` |

`3dp measure` senza parametri da' lo stato o l'ultimo risultato; `3dp cancel` ferma la misura al
movimento successivo, `3dp estop` subito. Ogni misura finisce nello storico con le sue righe. In
fondo a ogni resoconto c'e' cio' che scheda e collegamento hanno fatto nel frattempo: scadenze
degli step mancate, errori di ricezione, ritrasmissioni.

Quando una misura trova un limite propone un valore (80% dell'ultimo gradino pulito, la corsa
reale meno un millimetro, i tre guadagni del PID) e la pagina offre di scriverlo nella
configurazione. Va poi ripetuta: il valore proposto e' un punto di partenza, non una garanzia.

**Limiti, detti chiaramente.**

- Servono i finecorsa abilitati nel firmware (`EndstopConfig.hpp`). Senza, le misure meccaniche si
  rifiutano di partire; lo stress test puo' girare con `force=1`, ma solo come esercizio: non
  verifica nulla e prende la posizione attuale come origine.
- `speed` e `accel` non possono superare i massimi del firmware: trovano se i valori in uso
  reggono, e quale valore piu' basso regge se non reggono. Un "nessuno step perso fino a 83 mm/s"
  dice che il limite attuale e' confermato, non che sia il massimo della meccanica.
- `speed` riporta la velocita' davvero raggiunta: su un tratto corto non si arriva a quella
  chiesta, e la riga lo dice.
- `travel` misura la corsa solo se quella dichiarata e' piu' lunga di quella vera: il carrello
  arriva a battuta, il motore salta e dagli step persi si ricava la lunghezza reale, con circa un
  millimetro di incertezza. Se la corsa dichiarata e' piu' corta dice solo "almeno". Va fatta
  piano: e' un urto voluto.
- Gli step per millimetro non si possono misurare senza uno strumento: `steps` fa solo il conto.
  Sono costanti del firmware (`MotionConfig.hpp`, `ExtruderConfig.hpp`): cambiarle richiede di
  ricaricare la scheda.
- Il PID proposto viene dalla salita a piena potenza (ritardo e pendenza massima, regola della
  curva di reazione con guadagno e integrale ridotti). Serve partire almeno 30 gradi sotto la
  zona di regolazione. Sul modello termico del simulatore i guadagni proposti arrivano a 200
  gradi senza superamento e tengono entro mezzo grado; su un hotend vero vanno verificati
  ripetendo `heat`.
- Niente di tutto questo e' stato provato su una meccanica vera.

**Stress test.** Alterna quattro esercizi alle velocita' e accelerazioni della configurazione, su
tutto il volume di lavoro: corse lunghe (velocita' di punta), inversioni fitte a passi da 0,5 a
20 mm (la frequenza delle scosse cambia: e' li' che escono le risonanze), cerchi a corde da mezzo
millimetro (migliaia di movimenti corti di fila), scatti corti in direzioni a caso (lavora solo
l'accelerazione). La sequenza e' casuale ma ripetibile (`seed=`). Ogni `check` minuti rifa'
l'homing: se un asse ha perso step si ferma e dice dopo quali esercizi. Con `z=1` aggiunge
spostamenti di Z entro i primi 20 mm.

**Provarle senza macchina.** Con `3dp serve --sim` le misure girano sul firmware simulato, che
non perde step: tutto risulta zero. `3dp simfault axis=x steps=9` sposta il finecorsa simulato di
9 step, e la misura in corso li trova come persi: serve a vedere com'e' fatto un resoconto
fallito.

### Stampante simulata

```
tools/build_local.sh --sim                 # compila anche il firmware per il PC (serve il suo repo accanto)
build-local/3dp serve --sim --speed 12     # nessuna scheda: http://127.0.0.1:7333
```

Al posto della scheda c'e' il firmware vero, compilato per il PC con la scheda finta dei test
(`test/native` nel repo del firmware): stesso protocollo, stesso generatore di step, finecorsa
e ugello come modelli. Serve a provare pagina, file e tempi senza hardware. `--speed` e' quante
volte piu' in fretta del reale scorre il tempo della macchina (si cambia anche dalla pagina).
I dati vanno in `sim/` accanto a quelli della macchina vera (`3dp-data-sim/` lanciando dal
repository), separati. Non dice nulla su
meccanica, motori e termica reali.

### Slicer

Lo slicing usa **PrusaSlicer** da riga di comando con il profilo della macchina,
`config/slicer/3dp-prusaslicer.ini` (ugello 0,4 mm, filamento 1,75 mm, volume 220 x 220 x 200,
nessun piano riscaldato, archi veri `G2`/`G3`, G-code di avvio con homing e linea di spurgo).

- Installazione: `sudo apt install prusa-slicer` (Ubuntu) oppure `sudo pacman -S prusa-slicer`
  (Arch). Se l'eseguibile non e' nel PATH: variabile `THREEDP_SLICER`. Profilo diverso:
  `THREEDP_SLICER_PROFILE`.
- Dalla pagina basta scegliere un `.stl`: viene affettato, controllato e mostrato in anteprima;
  la stampa parte con "Avvia stampa".
  Nello storico restano il modello di partenza e i parametri usati.
- Una stampa non parte se il file non supera il controllo (esce dal volume, usa un secondo
  estrusore, pollici, ...); `force=1` per insistere.
- Cosa fa il driver con ogni comando G-code e' in `src/translator/GCodeSupport.cpp`: un solo
  elenco, usato sia dall'esecuzione sia dal controllo. Lo scenario e2e "sliced file from
  PrusaSlicer" stampa in simulazione un file prodotto davvero con questo profilo
  (`tests/fixtures/prusaslicer_ring.gcode`).
- I valori del profilo segnati "VERIFICARE" (ritrazione, velocita') dipendono dalla meccanica.

Le API (`GET /api/status`, `/api/live`, `/api/history`, `/api/preview`, `/api/config`, `POST /api/<comando>?chiave=valore`) ascoltano
solo su `127.0.0.1` e non hanno autenticazione: muovono una macchina, non vanno esposte in rete.
La porta seriale e' in `src/local/NativeSerialPort.cpp` (Win32 e termios, nessuna libreria).

### Pianificazione dei movimenti e linear advance

Il piano di velocita' si calcola qui, non sul firmware (`core::planning::MotionPlanner`,
`include/core/motion/MotionPlanner.hpp`). La divisione dei compiti e' descritta in
`PROTOCOL.md` del firmware ("Chi pianifica cosa"); in breve:

- Per ogni segmento: velocita' nominale e accelerazione entro i limiti di ogni asse, velocita'
  alle giunzioni, passate avanti e indietro. I limiti della macchina non sono copiati qui: si
  leggono dal firmware con `M115` insieme alla posizione.
- Un movimento di una stampa (`pipelined`) entra nel piano ed esce quando sono noti abbastanza
  movimenti successivi; quelli ancora in attesa partono al primo comando non di movimento, a
  fine job e quando la coda dei comandi resta vuota. Un movimento singolo (jog) e' pianificato
  da solo, da fermo a fermo, e parte subito.
- Il firmware resta l'ultima parola sulla sicurezza: si ferma comunque entro i blocchi che ha
  in coda, parte sempre da fermo, rifiuta i movimenti fuori volume. Lo scenario e2e "stop within
  queued moves" lo verifica con un host che dichiara velocita' impossibili e poi tace.
- **Linear advance** (`M900 K<secondi>`, spento di default): l'estrusore viene tenuto "avanti"
  di K volte la sua velocita', quindi spinge di piu' mentre si accelera e di meno mentre si
  frena. Un segmento estruso lungo diventa tre blocchi (accelerazione, velocita' costante,
  frenata), ognuno con il suo rapporto tra estrusore e percorso; il filamento totale non
  cambia. Con K alto l'accelerazione dei tratti estrusi viene ridotta perche' il salto di
  velocita' dell'estrusore resti entro 5 mm/s. **K va tarato sulla macchina** (tipicamente
  0,03-0,1 con estrusore diretto, 0,3-0,8 con bowden): senza hotend non e' stato possibile.
- Dalla versione locale K si imposta anche con `3dp advance <K>` o dalla pagina, e vale dai
  movimenti successivi.
- `M204 P<stampa> T<spostamento>` (o `S` per entrambe) limita l'accelerazione, mai oltre quella
  massima del firmware.

### Porta seriale

250000 baud, 8 bit, 2 bit di stop: e' l'unica velocita' alta che il quarzo della scheda genera
esatta, e il secondo bit di stop da' margine all'adattatore USB (misure in `PROTOCOL.md` del
firmware, "Velocita' della linea"). Su Linux 250000 si imposta con `termios2`
(`src/core/serial/LinuxBaud.cpp`); questa parte e' compilata dalla CI ma non e' stata provata
su una scheda collegata a Linux. Permessi, regola udev e come isolare un problema di velocita':
[LINUX.md](LINUX.md).

Su Windows, con le schede clone che montano un CH340 non originale: il driver WCH 3.8/3.9
rifiuta la configurazione della porta (`cannot configure COMx (error 31)`); funziona il
3.5.2019.1. Windows Update tende a rimettere quello nuovo: `pnputil /enum-drivers` mostra quale
pacchetto `ch341ser.inf` e' installato, `pnputil /delete-driver oemNN.inf /uninstall /force`
(da amministratore) toglie quello sbagliato.

### Movimenti binari

- I movimenti partono in formato binario, in step e gia' pianificati: la conversione da
  millimetri (con il resto frazionario dell'estrusore) avviene qui. Formato in
  `include/core/MoveFrame.hpp` e in `PROTOCOL.md` del firmware.
- Fino a 8 movimenti restano in volo senza attendere la risposta, mai piu' byte di quanti ne
  tiene il buffer di ricezione del firmware (letto con `M115`). Un movimento accettato viene
  confermato con 5 byte invece di una riga di testo
  (`CommandExecutor::submitMove`). Un comando di testo attende sempre che siano stati tutti
  confermati.
- Dopo un frame corrotto, perso o una risposta persa, i movimenti vengono rispediti dal primo
  che il firmware non ha accettato.
- `MotionCommands` tiene una copia della posizione del firmware in step, riletta con `M115`
  ogni volta che `DriverInterface::positionEpoch()` cambia. Un movimento fuori dal volume di
  lavoro viene rifiutato gia' qui, intero, prima di essere spezzato in blocchi.
- Con `DRIVER_SERIAL_TRACE=1` i frame compaiono decodificati nella traccia
  (`MOVE #12 X16 Y-4 E1 S80.000 J12.500`).

### Coda dei comandi e log

- Un job viene letto dal file G-code **riga per riga mentre viene eseguito**: in memoria c'e' solo la
  riga corrente, qualunque sia la dimensione del file, e l'ordine di esecuzione e' quello del file.
- La richiesta di avanzamento non interroga il firmware: usa la posizione tenuta dal traduttore.
- Le righe inviate e ricevute sulla seriale non vengono scritte nel log (in stampa sono centinaia al
  secondo). Per vederle: variabile d'ambiente `DRIVER_SERIAL_TRACE=1`.

### Comandi dal backend (Kafka)

| Topic | Effetto |
|-------|---------|
| `printer-start-request` | avvia il job; `jobId` (id del job sul backend) diventa l'id del job anche sul driver, `endGCode` viene eseguito dopo l'ultima riga |
| `printer-pause-request` | pausa con parcheggio |
| `printer-resume-request` | riprende il job in pausa oppure, se interrotto, lo fa ripartire dal checkpoint di `jobId` |
| `printer-stop-request` | annulla il job (arresto controllato, heater spento, checkpoint eliminato) |

Il protocollo seriale e' documentato in `PROTOCOL.md` nel repo del firmware.
