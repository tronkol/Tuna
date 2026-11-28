# TUNA

Correttore di intonazione per macOS (AU / VST3 / Standalone), JUCE 8. Stile dei plugin UN PEU / SMOKER (squircle, piatto),
colori ispirati ad Auto-Tune, skin DARK e LIGHT: quella scelta viene ricordata da tutte le nuove istanze
(`~/Library/Application Support/TUNA/TUNA.settings`, insieme alla dimensione della finestra).

## Finestra principale
- **RETUNE** (0–400 ms): quanto velocemente la nota viene portata sul target. 0 = effetto robotico.
- **HUMANIZE**: rallenta il retune solo sulle note tenute; le note brevi restano precise, quelle lunghe respirano.
- **FLEX-TUNE**: 0 = corregge sempre. Salendo, corregge solo le note cantate vicino al target e lascia il resto com'è.
- **NAT VIB**: scala il vibrato del cantante (-100 lo toglie, +100 lo raddoppia).
- **FORMANT**: sposta le formanti (dimensione della gola) senza toccare l'intonazione.
- **AMOUNT**: quanta correzione viene applicata, nel dominio del pitch (non è un dry/wet, quindi niente phasing).
- In alto: tonalità + scala (cromatica, maggiore, minore, minore armonica/melodica, modi, pentatoniche, blues, esatonale).
- **Tastiera**: click = nota on/off, click destro (o alt-click) = BYPASS (quella nota resta com'è). Se la modifichi a mano,
  la scala diventa CUSTOM. La riga arancione indica la nota cantata, il tasto azzurro il target.
- **Grafico**: arancione = pitch rilevato, blu = pitch corretto. Sotto c'è la barra della correzione applicata (±100 cent).
- Barra in basso: **RANGE** (soprano, alto/tenore, basso, strumento, strumento basso), **LATENCY HQ / LOW**, **MIDI**
  (le note suonate sull'ingresso MIDI del plugin sostituiscono la tastiera), ritardo reale in ms.

## ADV
TRANSPOSE ±24 st, DETUNE ±100 cent, TRACKING (tolleranza del rilevatore), OUTPUT, PRESERVE FORMANTS,
vibrato creato (forma SINE/TRI/SAW/SQR, RATE, DEPTH, DELAY, ONSET, VARIATION).

## Motore
- **Rilevamento**: YIN completo (differenza normalizzata cumulativa) calcolato via FFT, interpolazione parabolica per
  avere una precisione sotto il campione, protezione dagli errori di armonica e di ottava (salti verso multipli del periodo,
  continuità con il periodo precedente), mediana su 3, decisione voiced/unvoiced con isteresi e gate relativo al livello.
  In HQ l'analisi è centrata (look-ahead), quindi la correzione parte esattamente all'attacco della nota.
- **Pitch shift**: PSOLA pitch-sincrono. I marker vengono allineati periodo per periodo per somiglianza della forma d'onda,
  i grani sono piazzati a posizioni frazionarie con interpolazione cubica e la somma delle finestre è normalizzata.
  Le formanti restano ferme per costruzione (si spostano solo i periodi, non l'inviluppo); FORMANT e "follow"
  ricampionano i singoli grani. Consonanti e rumore passano senza essere toccati. Lo stereo è coerente: una sola analisi,
  gli stessi grani su L e R.
- Senza correzione, l'uscita in HQ è identica all'ingresso ritardato (null test -146 dB).

## Latenza
- **HQ** (per il mix): look-ahead di circa 4 periodi della nota più grave del RANGE, compensato dalla DAW.
  51 ms con ALTO/TENOR, 74 ms con LOW MALE a 48 kHz.
- **LOW** (per registrare o per il live): latenza dichiarata 1.3 ms. La voce esce con il ritardo minimo fisico di un
  pitch shifter nel tempo, cioè circa 2–3 periodi della nota cantata (5–8 ms per una voce acuta, 10–16 ms per un
  tenore). Il valore reale lo vedi in basso a destra. Il ritardo si riduce solo nei punti non intonati (respiri,
  consonanti), quindi non produce mai salti udibili.
- Scegli il RANGE più alto compatibile con la voce: meno latenza e meno errori d'ottava.

## Test (voce sintetica con formanti, vibrato e note stonate, su questa macchina)
- Rilevamento: errore medio 3.8 cent a 44.1, 48 e 96 kHz, massimo 8 cent su un glissato veloce, 0 errori d'ottava.
- Correzione con retune 0: errore residuo medio 1.6–3 cent in HQ e in LOW.
- Formanti: trasposizione +5 e -7 st con PRESERVE, F1/F2 restano entro ±45 Hz; con PRESERVE spento si spostano di +33%.
- 40 configurazioni (sample rate 44.1–192 kHz, tutti i range e i modi, parametri estremi): nessun NaN, nessun overshoot.
- CPU: meno dell'1% di un core in stereo a 48 kHz.

## Build
Push su GitHub: la Action `Build macOS` produce `TUNA-macOS.zip` (AU + VST3 + app, universal, firmati ad-hoc).
In locale: `cmake -B build -G Xcode && cmake --build build --config Release`. Poi copia `TUNA.component` in
`~/Library/Audio/Plug-Ins/Components` e `TUNA.vst3` in `~/Library/Audio/Plug-Ins/VST3`.
In Logic TUNA compare tra gli effetti MIDI-controlled (Audio Units > TUNA).
