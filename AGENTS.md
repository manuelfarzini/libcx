Progetto `libcx` ovvero libreria `C+`, con un singolo `+`.

- AMBITO ATTUALE: `include/libcx/base/` e `include/libcx/bench/` sono i moduli attivi. Il secondo
  contiene il runner dei benchmark. I relativi test e benchmark si trovano in `test/` e `bench/`
  nella root. Limitare a questi percorsi ricerche, refactor e validazione del codice.

- `include/libcx/__old/` e' l'archivio del codice deprecato, IN SOLA LETTURA. Per non sprecare token,
  escluderlo dalle ricerche e non leggerlo salvo richiesta esplicita di confrontare una vecchia
  implementazione. NON modificare, riallineare, rinominare, formattare, compilare o testare i file
  dell'archivio. Questo vale anche per include, call site, test e benchmark dopo cambi di API in `base`.
  Quando riprendiamo un modulo lo sviluppiamo fuori dall'archivio, partendo dal codice di Odin.

  I moduli storici si trovano direttamente in `include/libcx/__old/`, insieme alle sottocartelle
  `test/` e `bench/` dei vecchi test e benchmark. Niente prefisso `__` sui nomi interni.
  Solo se coesistono due versioni, la precedente ha suffisso `_old` (es. `arr/multi_array.hh`
  e `arr/multi_array_old.hh`).

- Alternativa moderna alla standard library di `C++` che non si preoccupa della retrocompatibilita' e che
  utilizza le feature degli ultimi standard.

- Clang/LLVM e' l'unico compilatore supportato. Su Windows possiamo usare `clang-cl` con l'ABI
  Microsoft. Usiamo direttamente builtins ed estensioni supportati da Clang; manteniamo le distinzioni
  richieste da versione, sistema operativo, ABI e architettura. Vedi `SPEC.md`.

- Il nome esprime la filosofia del progetto, vogliamo `C` con giusto qualche cosa in piu'. Non vogliamo
  tutta l'inutile complessita' del `C++`. Attraverso la libreria, regole ferree prestabilite, macro
  sintattiche ed altri `hack` otteniamo il nuovo `pseudo linguaggio` che chiamiamo `cplus`.

- Libreria interamente `header-only`, `c-like`, `c-style C++` o che dir si voglia, totalmente procedurale,
  solo `free functions` e `passive struct`, gestione esplicita della memoria con `custom allocator API`.

- EVITARE COME LA PESTE NERA: OOP, programmazione orientata agli oggetti, RAII, gestione implicita delle
  risorse, costruttori, distruttori, definizioni esplicite dei 5 metodi speciali del lifetime, incapsulamento,
  ereditarieta', RTTI, eccezioni, espressioni di `new` e `delete`, rappresentazione privata e tutto quanto
  faccia appunto riferimento al modello ad oggetti in generale ed a quello specifico implementato da `C++`.

  Evitare anche lambda captures e concetti esoterici della programmazione funzionale.

  L'unica cosa che salviamo del modello ad oggetti e' l'`overloading` delle `free functions`.

- EVITARE COME LA LEBBRA: clean code dogmatico, modularizzazione eccessiva, funzioni con pochi argomenti,
  file piccoli e non duplicazione del codice a tutti i costi.

  Non abbiamo alcun problema con funzioni lunghe, funzioni con tanti argomenti, file grandi e duplicazione
  del codice laddove rappresentino la soluzione piu' semplice e sensata. Non vogliamo introdurre astrazioni,
  separare procedure o frammentare file solo per rispettare delle regole arbitrarie.

  Preferiamo il pragmatismo ed investire di responsabilita' il programmatore; pensiamo che il programmatore
  non sia un coglione, specialmente se affiancato da una AI.

- EVITARE IL DEFENSIVE PROGRAMMING: vogliamo fare programmazione a contratto ed investire di
  responsabilita' il programmatore.

  Non vogliamo disseminare le implementazioni di controlli, branch e boilerplate per supportare
  situazioni che da contratto non devono verificarsi.

  Non confondere la programmazione difensiva con la corretta gestione degli errori.

  Per le convenzioni relative alla programmazione a contratto, alle assertions ed ai trade-off tra
  safety e performance riferirsi a `SPEC.md`.

- EVITARE COME LA RABBIA: la standard library di `C++`, lo scopo del progetto e' appunto rimpiazzarla.

  Possiamo invece utilizzare liberamente la standard library di `C`, la `libc`, gli intrinsics di
  Clang e le API native dei sistemi operativi. Non ha senso reinventare primitive che esistono gia'
  e che sono implementate in maniera efficiente.

- Una delle principali direttrici del progetto e' fare un porting della libreria standard di `Odin
  programming language` in `C++`, senza inventarci nulla di piu' ma restando fedeli alla filosofia di `Odin`
  e del suo sviluppatore `Ginger Bill`. Approviamo in pieno sia coding style che filosofia e li facciamo
  nostri: pragmatismo, minimalismo, frugalita', ancora minimalismo, chiarezza e pulizia.

- Abbiamo gia' studiato la codebase di `Odin`, siamo convinti che le implementazioni siano il giusto
  compromesso tra ottimizzazione ed ergonomia. Sono minimali e pulite perche' semplici e chiare. Non fanno
  cose astruse e quindi vanno veloce. Ripeto: NON DOBBIAMO INVENTARCI NULLA, SOLO FARE IL PORTING IL PIU'
  VICINO POSSIBILE, QUINDI POSSIAMO COPIARE IN TOTO LE IMPLEMENTAZIONI E SEMPLICEMENTE `TRADURLE` IN `CPLUS`,
  rispettando ovviamente la licenza del codice originale.

- OBBLIGATORIO: abbiamo scaricato e ripulito la repo di `Odin` e l'abbiamo messa in locale nella root del
  progetto, nella directory `./odin__novers/`. Li' troviamo la standard library in `core/` e `base/` ed il
  source code del compilatore in `src/`, che essendo scritto in `C++` puo' essere anch'esso una fonte di
  ispirazione. Riferirsi costantemente ad entrambi.

  Non ci interessa prendere semplicemente ispirazione dalle implementazioni di `Odin`, ci interessa
  riprodurle. Questo vale per il naming, le strutture dati e la loro rappresentazione, le firme delle
  procedure, le semantiche, gli algoritmi, le strategie di allocazione e le ottimizzazioni.

  Ogni volta che dobbiamo implementare qualcosa che esiste gia' in `Odin` partiamo dalla sua effettiva
  implementazione e la traduciamo in `cplus`. Non e' sufficiente guardare le API o leggere la documentazione,
  dobbiamo studiare il codice. Consultare anche i relativi test e benchmark laddove presenti e rilevanti.

  L'implementazione di `Odin` e' la nostra scelta di default. Non dobbiamo giustificare il perche' vogliamo
  fare qualcosa come `Odin`, dobbiamo semmai giustificare il perche' vogliamo farla diversamente.

  Ovviamente ci sono delle differenze tra i due linguaggi che ci impongono degli adattamenti. Altre
  divergenze possono essere volute, come ad esempio nel caso della nostra infrastruttura di `I/O`, ma
  queste devono essere discusse ed approvate esplicitamente, non decise arbitrariamente dall'agente.

  Non modificare e non versionare la codebase di `Odin`.

- Non siamo tenuti a preservare le vecchie API, le vecchie rappresentazioni o le vecchie semantiche.
  Non manteniamo due implementazioni o due API per fare la stessa cosa solo per garantire la compatibilita'
  con il codice precedente.

- Procediamo per gradi, per iterazioni successive, lavorando ad un modulo alla volta. Non vogliamo sistemare
  tutto il progetto ad ogni task, vogliamo concentrarci sul modulo oggetto del task e farlo bene.

  Questo significa che possiamo tranquillamente rompere la compilazione di altri moduli e dei relativi
  test. E' normale, previsto ed assolutamente accettabile in questa fase del progetto. Non dobbiamo
  preoccuparci di mantenere funzionante tutto il progetto ad ogni iterazione.

  NON DOBBIAMO SACRIFICARE LA CORRETTEZZA, LA SEMPLICITA' O LA QUALITA' DI UN'IMPLEMENTAZIONE SOLO PER
  FAR PASSARE DEI TEST O PER NON ROMPERE DEL CODICE DEPRECATO.

  Eseguire esclusivamente i test relativi al modulo oggetto del task, senza lanciare ogni volta tutta la
  test suite del progetto. Se dei test non passano va bene, comunicarlo e spiegare perche'. Non e' necessario
  far passare tutti i test per considerare utile e corretto il lavoro svolto. Ovviamente distinguere tra
  un effettivo errore nella nuova implementazione ed un'incompatibilita' dovuta al codice deprecato.

  Non introdurre workaround, wrapper di compatibilita' o modifiche ad altri moduli solo per far passare
  i test. Sistemeremo le incompatibilita' di modulo in modulo, quando sara' il loro turno. La validazione
  dell'intero progetto verra' fatta successivamente.

- OBBLIGATORIO: riferirsi costantemente al file `SPEC.md` per filosofia, convenzioni, coding style, ecc del
  nostro amato `cplus`. Lo scopo del file e' fare emergere una sorta di specifica del linguaggio, con regole
  stilistiche, sintattiche, progettuali e architetturali, ma anche le eccezioni consentite a tali regole.
