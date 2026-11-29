# TODO: prima prova sulla stampante vera (Arch Linux)

Lista di lavoro per chi prova `3dp` con la stampante collegata a un PC Arch Linux: l'operatore, o
un agente come Codex con l'operatore accanto alla macchina. Si va in ordine: ogni fase presuppone
che la precedente sia passata. Ogni casella spuntata ha accanto il risultato misurato, non
"funziona".

Contesto (al 2026-11-29):

- Il firmware e il servizio locale `3dp` sono verificati su una scheda nuda (Windows, COM3) e sulla
  stampante simulata. Sulla meccanica vera non e' mai stato provato niente.
- Su Linux con una scheda vera non e' mai stato provato niente: seriale a 250000 baud con termios2,
  `install.sh` su Arch, `3dp flash`.
- Il firmware compilato di default e' per la **scheda nuda**: finecorsa disabilitati
  (`src/include/endstop/EndstopConfig.hpp`), termistore spento (`TEMP_MONITORING_ENABLED = false` in
  `src/include/Config.hpp`). Con questo firmware:
  - l'homing non muove nulla, prende la posizione attuale come zero;
  - il riscaldamento viene rifiutato;
  - le misure meccaniche non partono.

## Regole

1. **Mai un movimento o un riscaldamento senza l'operatore davanti alla macchina, con l'arresto a
   portata di mano.** Arresto: `3dp estop`, il pulsante Arresto della pagina, o staccare
   l'alimentazione dei motori. Prima di ogni comando che muove o scalda, dire cosa sta per succedere
   e attendere l'ok.
2. Un guasto non spiegato ferma il lavoro: si capisce la causa prima di andare avanti. Esempi:
   ritrasmissioni, `ERR`, step persi, temperature strane, reset della scheda.
3. Firmware: restare nei limiti di `tools/check_budget.sh`, cioe' flash 26000 byte e variabili
   globali 1250 byte. Non alzare limiti di sicurezza (temperature, corse, velocita') senza una misura
   che lo giustifichi.
4. L'API ascolta solo su 127.0.0.1 e non ha autenticazione: non esporla in rete. Per usarla da un
   altro PC si usa un tunnel SSH (`LINUX.md`).
5. Git: un ramo con lo stesso nome nei due repository (la CI li accoppia); messaggi
   `<tipo>: <messaggio in inglese>`, senza scope, al massimo 70 caratteri, niente corpo; mai
   scavalcare gli hook. Integrazione su `develop` (fast-forward) solo con la CI verde. `master` non
   si tocca.
6. I risultati vanno in `HARDWARE-REPORT.md` nella radice del repo (non in una cartella `docs/`):
   per ogni fase, i comandi, i numeri e i problemi. I bug trovati si correggono con un test che li
   riproduce, quando la stampante simulata o la suite e2e lo permettono.

## Fase 0: preparazione

- [ ] Pacchetti:
      `sudo pacman -S --needed git gcc sqlite python-pyserial arduino-cli prusa-slicer`.
      Se `arduino-cli` manca nei repository: `curl -fsSL https://raw.githubusercontent.com/arduino/arduino-cli/master/install.sh | BINDIR=~/.local/bin sh`.
      Poi `arduino-cli core update-index && arduino-cli core install arduino:avr`.
- [ ] I due repository uno accanto all'altro, ramo `develop`:
      `git clone https://github.com/AEndrix03/3DP-Driver-Core.git` e
      `git clone https://github.com/AEndrix03/3D-Printer-Firmware.git`.
- [ ] Suite senza hardware: `3DP-Driver-Core/tests/integration/run.sh`. Deve finire con
      `0 failures` (circa 650 controlli). Se fallisce su Arch e non nella CI (Ubuntu), e' il primo
      bug da capire.
- [ ] Firmware per la scheda nuda, nei limiti: `cd 3D-Printer-Firmware && tools/check_budget.sh`.
      Annotare flash e globali (riferimento: 25436 e 1232).
- [ ] Servizio con stampante simulata e firmware incluso:
      `cd 3DP-Driver-Core && tools/build_local.sh --sim --firmware ../3D-Printer-Firmware/build/budget/3D-Printer-Firmware.ino.hex`.
- [ ] `build-local/3dp version`: `firmwareIncluded` e `simulator` devono valere `true`.
- [ ] `build-local/3dp serve --sim --speed 4 --open`. Nella pagina:
  - Home: la testina deve muoversi verso il finecorsa durante l'homing, non saltare;
  - una misura `Ripetibilita'` deve arrivare in fondo.

## Fase 1: installazione da pacchetto su Arch

- [ ] Pacchetto locale:
      `tools/package.sh linux-x64 build-local/3dp ../3D-Printer-Firmware/build/budget/3D-Printer-Firmware.ino.hex`.
      Produce `dist/3dp-linux-x64.tar.gz`.
- [ ] Estrarlo in una cartella temporanea e lanciare `./3dp/install.sh`. Verificare:
  - il comando va in `~/.local/bin/3dp`;
  - la domanda sul gruppo deve proporre **`uucp`** (su Arch non c'e' `dialout`);
  - la regola udev `/etc/udev/rules.d/99-3dp.rules` deve avere `GROUP="uucp"`;
  - l'avviso su brltty compare solo se brltty e' installato.
- [ ] Uscire e rientrare nella sessione, poi `id` deve contenere `uucp`.
- [ ] Se `~/.local/bin` non e' nel PATH, l'installazione lo deve dire: verificare il messaggio.
- [ ] Annotare in `HARDWARE-REPORT.md` cosa e' andato storto. Correggere `tools/install.sh` se
      serve (la CI lo prova solo su Ubuntu).

## Fase 2: collegamento seriale su Linux (scheda collegata, motori spenti)

- [ ] `sudo dmesg | tail` all'inserimento: `ch341-uart converter now attached to ttyUSB0`. Se la
      porta compare e sparisce, cercare `brltty` o ModemManager (`LINUX.md`, passo 4).
- [ ] `ls -l /dev/3dp` deve puntare a `ttyUSB*`. `3dp ports`: `chosen` deve valere `/dev/3dp`.
- [ ] **Prova della velocita'** prima del servizio, con la prova pyserial di `LINUX.md` ("Se la
      scheda non risponde"): 250000 baud, 2 bit di stop. Deve arrivare il banner
      `Sistema pronto.`. Questo e' il punto mai provato: se fallisce qui, il problema e' in
      `src/core/serial/LinuxBaud.cpp` (termios2) o nel driver del kernel, non nel resto.
- [ ] Banco del firmware: `python 3D-Printer-Firmware/tools/hw_bench.py /dev/3dp`. Annotare stack
      libero minimo, durata massima dell'ISR degli step, scadenze mancate, errori seriali e segmenti
      al secondo. Riferimento misurato su Windows: ISR circa 60 us, 0 scadenze mancate, 0 errori,
      circa 678 segmenti/s con segmenti da 0,05 mm. Su Linux la latenza del CH340 puo' cambiare il
      throughput: e' un dato da misurare, non un difetto in se'.

## Fase 3: `3dp flash` su una scheda vera

- [ ] Servizio fermo. `3dp flash`, con il firmware della scheda nuda incluso nel programma. Deve
      chiudere con `"ok":true` e `firmware written, verified and running`. Annotare la durata.
- [ ] Ripetere con un file: `3dp flash ../3D-Printer-Firmware/build/budget/3D-Printer-Firmware.ino.hex`.
- [ ] Il file con bootloader va rifiutato senza scrivere nulla:
      `3dp flash ...with_bootloader.hex`.
- [ ] Interrompere un caricamento a meta' (staccare il cavo), poi rifare `3dp flash`: deve
      riuscire (il bootloader non si tocca).
- [ ] Se non sincronizza: la scheda potrebbe avere il vecchio bootloader a 57600 baud (Uno clone
      "old bootloader"). Va gestito in `src/local/Flasher.cpp` con un secondo tentativo a 57600, e
      con un test nel bootloader finto (`tests/integration/firmware_link_test.cpp`,
      "firmware upload").

## Fase 4: firmware per la stampante (decisioni dell'operatore)

Il firmware di default deve restare quello della scheda nuda: la CI e le prove su COM3 lo
presuppongono.

- [ ] Chiedere all'operatore:
  - quali finecorsa sono montati e collegati, e se sono NC o NO. Il firmware li da' per NC:
    `ENDSTOP_INVERTED_* = true`;
  - se c'e' il termistore;
  - quale hotend e riscaldatore sono montati.
- [ ] Aggiungere una variante "stampante" senza cambiare i default, per esempio con un `-D` letto
      da `EndstopConfig.hpp` e `Config.hpp`. Deve:
  - compilarsi con `tools/check_budget.sh` (per esempio `FIRMWARE_VARIANT=printer`) restando nei
    limiti;
  - essere prodotta da `.github/workflows/release.yml` come secondo file
    (`3dp-firmware-uno-printer.hex`) e inclusa nei pacchetti;
  - essere coperta dagli e2e (la scheda simulata ha gia' finecorsa e termistore).
- [ ] Caricarla con `3dp flash <file>`.

## Fase 5: finecorsa e homing (motori alimentati, operatore all'arresto)

- [ ] `3dp endstops`, premendo a mano un interruttore alla volta: deve cambiare quello giusto, e
      solo quello. Se sono invertiti, correggere la configurazione e ricaricare il firmware, non
      andare avanti.
- [ ] Carrello a meta' corsa, `3dp home X`. Deve andare verso il finecorsa, toccarlo, allontanarsi
      di 1,25 mm. Nella pagina la testina si muove durante l'homing (posizioni `HOM X AT` dalla
      scheda). Poi Y. Poi Z, controllando che l'ugello non tocchi il piano.
- [ ] Direzioni: se un asse va dalla parte opposta, e' il verso del motore (cablaggio o
      configurazione dei pin), da correggere prima di tutto il resto.
- [ ] `3dp measure kind=repeat axis=x n=10`, poi Y e Z. Annotare lo scarto in step: e' il limite
      di tutte le altre misure.

## Fase 6: movimenti

- [ ] Jog piccoli dalla pagina (1 mm, poi 10 mm) su ogni asse, verso e distanza giusti. Misurare
      10 mm con il calibro.
- [ ] Step per mm: comandare 100 mm, misurare con il calibro, poi
      `3dp measure kind=steps axis=x commanded=100 measured=<mm>`. Se la correzione supera l'1%,
      aggiornare `STEPS_PER_MM_*` in `src/include/motion/MotionConfig.hpp` (oggi 80, 80, 400) e
      ricaricare il firmware.
- [ ] `3dp measure kind=travel axis=x` (poi Y, Z), confrontando con `TRAVEL_MAX_*` (220, 220, 200).
- [ ] `3dp measure kind=speed axis=x` e `kind=accel axis=x`, poi Y. Annotare il primo gradino con
      step persi e il valore proposto. Applicarlo solo se il risultato e' `ok`.
- [ ] Stress test breve: `3dp measure kind=stress minutes=3`, poi `minutes=10 check=2`. Zero step
      persi. Ascoltare la meccanica: rumori, vibrazioni e cinghie vanno annotati.

## Fase 7: temperatura (operatore presente per tutta la fase)

- [ ] Il sensore deve leggere la temperatura ambiente, plausibile e stabile. Poi
      `3dp measure kind=tnoise`.
- [ ] Prima un riscaldamento basso: `3dp temp 60`, controllando che salga e si fermi. Poi `3dp temp 0`.
- [ ] Prova della protezione: con l'heater acceso, il firmware deve fermarsi con un allarme se
      il sensore viene scollegato. Farla solo se l'operatore e' d'accordo, a temperatura bassa.
- [ ] `3dp measure kind=heat target=200`. Annotare il tempo di salita, la sovraelongazione, la
      tenuta e il PID proposto. Applicarlo con il pulsante, ripetere la misura e confrontare.

## Fase 8: prima stampa

- [ ] `3dp slice` di un cubo da 20 mm (PrusaSlicer di Arch, profilo `config/slicer`), poi
      `3dp check` sul G-code.
- [ ] Prova a secco senza calore: `3dp print cubo.gcode dry=heat`. Poi senza estrusione:
      `dry=motion`.
- [ ] Stampa vera, con l'operatore presente. Annotare la durata reale e quella prevista, le
      ritrasmissioni e gli errori nello storico.
- [ ] Pausa e ripresa a meta' di una seconda stampa: la ripresa deve continuare dal punto giusto.

## Fase 9: durata e avvio automatico

- [ ] Prova di durata, issue #3 (soak test). Ore di movimenti con il banco o con
      `3dp measure kind=stress minutes=...`, controllando a intervalli:
  - in `3dp diag`, errori di checksum, overflow, ACK persi, RAM libera minima, scadenze mancate;
  - motivo dell'ultimo riavvio (`BOOT ...`).

  Se si lascia la macchina da sola: motori si', riscaldatore no.
- [ ] `install.sh --service`: il servizio deve partire al login e ripartire dopo un riavvio del
      PC (`sudo loginctl enable-linger $USER`). Controllare che trovi `/dev/3dp`.

## Fase 10: chiusura

- [ ] Aggiornare la tabella "Cosa e' verificato e cosa no" in `LINUX.md`, e `INSTALL.md` se
      l'installazione su Arch ha richiesto passi diversi.
- [ ] `HARDWARE-REPORT.md` completo. Correzioni su un ramo con lo stesso nome nei due repo, CI
      verde, fast-forward di `develop`.
- [ ] Decisione dell'operatore: pubblicare la prima release. Tag `v0.1.0` uguale nei due repo;
      `release.yml` pubblica pacchetti, script e firmware. Da quel momento funziona
      `curl -fsSL https://github.com/AEndrix03/3DP-Driver-Core/releases/latest/download/install.sh | bash`.
