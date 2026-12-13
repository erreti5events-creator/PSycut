# PsyCut — breakbeat cutter / stutter in stile LiveCut (VST3 + AU per Mac)

Effetto sincronizzato al tempo di Cubase. Registra l'audio in ingresso e, a blocchi,
lo sostituisce con ripetizioni (stutter) di fette di audio appena passato, a volte
invertite o prese da più indietro (shuffle). A fine frase può aggiungere un fill con
stutter che accelera. **Tutto è deterministico**: stesso Seed + stessa posizione nel
progetto = stesso risultato, anche dopo il bounce (LiveCut invece cambiava a ogni riavvio).

## Uso in Cubase
Inseriscilo come **insert** sulla traccia (o sul gruppo) e premi play. A trasporto fermo lascia passare l'audio.

| Parametro | Cosa fa |
|---|---|
| Phrase | Lunghezza della frase (1/2/4/8 battute): il pattern si rigenera a ogni frase |
| Block Min/Max | Dimensione dei blocchi, in sedicesimi |
| Cut Amount | Probabilità che un blocco venga tagliato (0 = tutto pulito) |
| Max Repeats | Numero massimo di ripetizioni dentro un blocco |
| Shuffle / Reach | Probabilità che la fetta venga presa da prima, e quanto indietro (in sedicesimi) |
| Reverse | Probabilità di fetta invertita |
| Fill Probability / Fill Length | Stutter che accelera alla fine della frase (lunghezza 1/8, 1/4, 1/2, 1 battuta) |
| Seed | Cambia numero finché non trovi un pattern che ti piace: resta fisso |
| Hold + Hold Rate | Stutter manuale finché è attivo, a 1/4…1/64. Automabile; per il live mappalo su un pad con MIDI Remote / Quick Controls di Cubase |
| Mix | Dry/wet |
| Declick | Durata del crossfade anti-click |

## Come ottenere il plugin per Mac (senza installare nulla)
1. Crea un account gratuito su github.com e un nuovo repository (privato va bene).
2. Carica tutto il contenuto di questa cartella (compresa la cartella nascosta `.github`) nel repository.
3. Vai su **Actions → Build PsyCut (macOS) → Run workflow**. Dopo qualche minuto trovi
   in fondo alla pagina dell'esecuzione l'artefatto **PsyCut-macOS** con `PsyCut-VST3.zip` e `PsyCut-AU.zip`.
4. Scompatta e copia `PsyCut.vst3` in `/Library/Audio/Plug-Ins/VST3/`.
5. Il plugin non è notarizzato, quindi macOS lo bloccherà. Nel Terminale:
   `sudo xattr -dr com.apple.quarantine /Library/Audio/Plug-Ins/VST3/PsyCut.vst3`
6. In Cubase: Studio → Plug-in Manager → Aggiorna (o Reset blocklist). Lo trovi tra gli effetti, produttore "Erreti".

La build è universale (Apple Silicon + Intel, macOS 11+).

## Build locale (alternativa)
Servono Xcode e CMake: `cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" && cmake --build build -j8`

## Stato e limiti (onestà)
- Il motore DSP è stato testato con una suite automatica (causalità, assenza di click, risultati identici con buffer diversi, tempi dispari). Il wrapper JUCE supera il controllo di sintassi contro JUCE 8.0.6, ma **non ho potuto compilarlo né provarlo in Cubase su Mac**: se la build o il caricamento danno errori, mandami il log e correggo.
- Interfaccia grafica: quella generica di JUCE (sliders), funzionale ma spartana.
- Hold: la fetta ripetuta resta valida per circa 30 secondi di hold continuo.
- Non è LiveCut: non usa il codice originale, ma lo stesso principio (tagli di breakbeat a frasi). Il carattere dei pattern sarà simile, non identico.
