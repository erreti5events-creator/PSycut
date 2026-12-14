# PsyCut v0.2 — breakbeat cutter / stutter (VST3 + AU per Mac)

Effetto sincronizzato al tempo di Cubase: registra l'audio in ingresso e, a blocchi, lo sostituisce con
ripetizioni (stutter) di fette di audio appena passato, a volte invertite o prese da più indietro (shuffle).
Tutto è **deterministico**: stesso Seed + stessa posizione nel progetto = stesso risultato (anche nel bounce).
Inserisci il plugin come **insert** e premi play. A trasporto fermo l'audio passa pulito.

## Pagina CUT
| Parametro | Cosa fa |
|---|---|
| Phrase | Lunghezza della frase (1/2/4/8 battute): il pattern si rigenera a ogni frase |
| Random Algorithm | **Uniform** (casuale puro), **Groove** (taglia di più sui controtempi, blocchi musicali 2/3/4/6/8), **Euclidean** (i tagli cadono sugli onset di un ritmo euclideo, con Hits e Rotate), **Escalate** (tagli consecutivi = ripetizioni sempre più fitte), **Mirror** (la seconda metà della frase ripete la prima) |
| Source | **Random** = solo algoritmo; **Steps** = solo step sequencer; **Steps + Random** = lo sequencer ha la priorità, dove lo step è "off" suona il random |
| Seed | Cambia numero finché il pattern ti piace: resta fisso |
| Block Min/Max | Dimensione dei blocchi in sedicesimi |
| Cut Amount | Probabilità che un blocco venga tagliato |
| Max Repeats | Ripetizioni massime in un blocco |
| Shuffle / Reach | Probabilità che la fetta venga da prima, e quanto indietro |
| Reverse | Probabilità di fetta invertita |
| Fill Prob / Fill Length | Stutter che accelera a fine frase |
| Hold + Hold Rate | Stutter manuale finché è attivo (1/4 … 1/64). Automabile / mappabile su un pad con MIDI Remote |
| Mix / Declick | Dry-wet e crossfade anti-click |

## Pagina MODULATION (4 LFO)
Ogni LFO ha: **Target** (Cut Amount, Shuffle, Reverse, Max Repeats, Block Size, Fill Prob, Mix, Reach),
**Shape** (Sine, Triangle, Saw Up/Down, Square, Sample & Hold, Smooth Random, Drift), **Sync** con **Rate**
(da 8 battute a 1/32, con terzine) oppure frequenza libera in Hz, **Phase** e **Depth** (bipolare, ±100%).
Più LFO sullo stesso target si sommano. L'anteprima mostra la forma d'onda e il punto attuale mentre suona.
Le forme random (S&H, Smooth, Drift) dipendono dal Seed: sono ripetibili.

## Pagina STEP SEQUENCER
Fino a 32 step, dimensione 1/32, 1/16, 1/8 o 1/4. Il pattern riparte a ogni inizio frase.
Per ogni step:
- **Type**: click per passare tra *CUT* (taglio), *DRY* (audio pulito forzato, blocca anche il random) e *off*
- **Repeats** (1–16): quante volte si ripete la fetta dentro lo step
- **Back** (0–16): di quanti sedicesimi indietro si prende l'audio
- **Reverse**: fetta al contrario
- **Prob** (0–100%): probabilità che lo step scatti (deterministica col Seed)
- **Level** (0–100%): quanto "wet" ha lo step

Trascina sulle barre per disegnare i valori (Shift = valori fini, tasto destro = reset). Pulsanti: RANDOMIZE,
CLEAR, DEFAULT, e < > per ruotare il pattern. Il riquadro bianco mostra lo step in riproduzione.
Il pattern viene salvato nel progetto Cubase.

## Come aggiornare su GitHub (repository già configurato)
Nel repository: **Add file → Upload files** e trascina i 6 file della cartella `PsyCut-v0.2-da-caricare`
(sovrascrivono quelli con lo stesso nome). Commit: la build parte da sola. Poi scarica l'artefatto,
sostituisci `PsyCut.vst3` in `/Library/Audio/Plug-Ins/VST3/` e ripeti il comando `xattr`.
Chiudi Cubase prima di sostituire il file e fai un nuovo scan dei plugin.

## Stato (onestà)
Testato qui: motore DSP (suite automatica: causalità, assenza di click, risultati identici con buffer diversi,
algoritmi, LFO, sequencer con ritardi esatti), plugin completo con audio, salvataggio/caricamento dello stato
e rendering dell'interfaccia in un ambiente Linux senza schermo. **Non provato in Cubase su Mac**: segnalami
qualsiasi comportamento strano.
