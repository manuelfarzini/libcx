# Base — questioni da rivedere

## Allocator e ricostruzione dei container

- **Allocator senza `Free`.** Verificare insieme `array`, `map`, `soa` e le slice allocate.
  Oggi `cx_delete` propaga `ModeNotImplemented`; il reset dell'arena resta esplicito.
  `_map_free` tollera la modalità assente durante il rebuild, la SOA verifica `Free` o `FreeAll`
  prima della copia separata e il fallback di `_mem_resize_bytes` richiede `Free`. Decidere se
  uniformare i percorsi interni e cosa consentire senza `QueryFeatures`. Verificare anche shrink
  a zero, rollback e cleanup quando il rilascio fallisce. Non perdere blocchi né nascondere errori
  reali di `Free`.
- **Resize esclusivamente in-place.** Se il resize sposta il blocco, l'allocator copia il prefisso
  e la SOA deve poi rilocare le colonne. Valutare una modalità opzionale che distingua impossibilità
  di crescere sul posto e fallimento reale, lasciando intatto il blocco originale. Adottarla solo
  se conviene a più utenti dell'API e gli allocator possono dichiararla tramite `QueryFeatures`.
- **Strategia e occupazione.** Confrontare resize e copia diretta per heap, tipi sovra-allineati,
  ultima allocazione e allocazione intermedia in arena, variando il rapporto `len/cap`. Valutare
  la copia dei soli elementi vivi quando l'operazione sovrascrive tutti gli altri slot. Preservare
  l'intera vecchia capacità dove osservabile tramite `resize_non_zeroed`.
- **Shrink su arena.** La ricostruzione può aumentare la memoria occupata fino al reset. Confrontare
  la compattazione con rollback del vecchio `MultiArray` con l'allocazione separata di Odin. Serve
  il ripristino anche se cambiano gli offset in entrambe le direzioni o cresce l'extent.

## Layout e trasferimenti SOA

- **Padding selettivo.** Misurare i parametri 4096/128 su cache con geometrie differenti, incluse
  x86-64 e ARM64. Confrontare AoS, SOA compatta e SOA con padding a parità di kernel, aliasing e
  capacità, con controlli non patologici. Valutare eventuali cambiamenti di layout anche come ABI.
- **Costo del layout.** Verificare se conviene ricavare gli offset precedenti dai puntatori anziché
  ripetere il calcolo ad ogni crescita. Mantenere un solo criterio per l'extent del sized free,
  senza aggiungere metadati persistenti.
- **Trasposizioni SIMD.** Confrontare con `bench_soa` i kernel 8×8 AVX2, 4×4 e 2×2 per campi da 4 e
  8 byte di Odin. Su Apple Silicon rivalutare il percorso 4×4 per interleaving `f32` a 6 e 8 canali
  al cambiare di Clang. Specializzare altre configurazioni solo con vantaggi ripetibili su buffer
  reali, verificando disallineamenti, code e pagine di guardia in entrambe le direzioni.
- **Lifetime e aliasing.** Controllare l'assembly di `_storage_as`, copie di aggregati e kernel
  multicolonna con le nuove versioni di Clang. Valutare primitive esplicite di avvio del lifetime
  quando disponibili. Propagare `cx_restrict` solo per intervalli disgiunti da contratto: uno zip
  può ripetere una colonna in lettura.
- **Viste miste.** Per append e inserimento da zip parzialmente interni o permutati, valutare
  l'identificazione della provenienza per colonna. Estendere il contratto solo se si preservano
  i dati anche durante lo shift senza penalizzare il caso comune di sottovista coerente.

## Reflection

- **`tuple` e type information.** Quando Clang supporterà la reflection C++26, confrontare
  generazione dei membri e metadati con le specializzazioni fino a 32 campi. Verificare tempi di
  compilazione, layout piatto, structured binding e array nativi. Valutare il riuso per traits,
  enum, hashing strutturale, formatting e serializzazione.
- **SOA da struct.** Valutare la generazione delle colonne di `Particle` e il controllo dello split
  dei campi aggregati come in Odin. Risolvere prima l'ambiguità con `soa<Particle>`, che oggi indica
  una sola colonna; mantenere disponibile la scelta esplicita della granularità.
