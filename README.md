# Zeta1

App per Mac di MBStudio91 che legge il controller Traktor Kontrol Z1 (prima serie, USB 17CC:1210) e lo presenta a tutti i programmi come porta MIDI **MBStudio91 Z1**. Intel e Apple Silicon, da macOS 10.15.

## Uso

1. Collega lo Z1 e apri Zeta1: la prima luce diventa verde.
2. In djay, Ableton Live o altro scegli il dispositivo MIDI "MBStudio91 Z1" e assegna i comandi. Per assegnarne uno senza toccare gli altri puoi muoverlo anche con il mouse nella finestra di Zeta1.
3. Il pulsante rosso riduce la finestra e la porta resta attiva. Per uscire: Cmd+Q.

La scheda audio dello Z1 funziona da sola, senza Zeta1: uscite 1-2 master, 3-4 cuffie. MAIN e CUE VOL agiscono sulla scheda audio e non mandano MIDI.

## Con djay Pro

1. Apri Zeta1 e premi **INSTALLA IN DJAY PRO**. Il file va in `Musica/djay/MIDI Mappings`.
2. Chiudi e riapri djay. Per le mappature MIDI serve l'abbonamento PRO.
3. In djay scegli lo Z1 come uscita audio: master 1-2, preascolto 3-4.

| Z1 | djay |
|---|---|
| GAIN, HI, MID, LOW, FILTER, VOLUME, CROSSFADER | gli stessi comandi, canale A = deck 1, B = deck 2 |
| CUE | preascolto in cuffia |
| FX | effetto 1 acceso o spento |
| MODE + CUE | punto CUE del deck |
| MODE + FX | play e pausa, con la luce rossa |
| Meter | livello del deck |
| CUE MIX | da assegnare in djay: apri la configurazione MIDI e gira la manopola |

djay segue subito la posizione vera dei comandi. Prima di iniziare premi INVIA POSIZIONI, a musica ferma, per allineare tutto.

## Messaggi

| Comando | A | B |
|---|---|---|
| GAIN, HI, MID, LOW, FILTER | CC 14-18 | CC 19-23 |
| CUE MIX | CC 24 | |
| VOLUME | CC 25 | CC 26 |
| CROSSFADER | CC 27 | |
| MODE | nota 36 | |
| CUE (con MODE) | nota 37 (41) | nota 38 (42) |
| FX (con MODE) | nota 39 (43) | nota 40 (44) |

A 14 bit il byte basso è sul CC + 32. Verso lo Z1: le note 36-40 accendono i tasti, 43 e 44 la luce rossa sotto FX, i CC 60 e 61 i due meter.

## Se non va

- **Z1 collegato ma non arriva niente**: può essere in modalità MIDI. Tieni MODE e premi i due CUE, oppure stacca e riattacca il cavo.
- **Modello diverso**: lo Z1 MK2 usa un altro protocollo e qui non è gestito.
- **Mostra registro** apre `~/Library/Logs/MBStudio91/Zeta1.log`, con i controller visti e i primi dati ricevuti.

## Crediti

Comandi di djay dalla documentazione non ufficiale t0mekk/djay-pro-midi-documentation, come in MBStudio91 Consolle. Posizioni dei dati USB dalla documentazione della mappatura Mixxx per lo Z1 (djantti e altri); il codice è nuovo. JUCE 9 (AGPLv3), hidapi (licenza BSD), Bebas Neue e Antonio (SIL OFL 1.1, testi in `MBStudioUI/fonts`). Codice di Zeta1: AGPLv3.
Traktor e Kontrol sono marchi di Native Instruments, che non ha legami con questo progetto.
