# libcx — SOA e consolidamento del modulo base

La prossima iterazione di libcx riguarda l'implementazione delle Structure of Arrays (SOA) e il consolidamento delle convenzioni relative ai tipi builtin di cplus.

Leggi attentamente AGENTS.md e SPEC.md prima di procedere. Mantieni come riferimento principale Odin, studiandone le implementazioni effettive nel runtime e nel compilatore, disponibili nella directory locale `odin_novers/`.

Abbiamo già svolto una parte consistente dell'analisi progettuale e prestazionale, riportata di seguito. Tuttavia, la specifica non è definitiva. Voglio rivedere tutto insieme a te, approfondire le questioni ancora aperte e concordare l'implementazione prima di procedere con le modifiche.

## 1. Naming dei tipi builtin

Abbiamo deciso di trattare alcuni tipi fondamentali di libcx come builtin di cplus, adottando il naming minuscolo analogamente ai tipi primitivi.

La nomenclatura concordata è:

- `array`
- `array_static`
- `array_inline`
- `slice`
- `map`
- `tuple`
- `bit_set`
- `soa`
- `soa_static`
- `soa_slice`

Il renaming di `bit_set` è già stato effettuato. Verifica lo stato effettivo del repository per gli altri tipi.

Utilizziamo il nome della famiglia come prefisso, seguito dall'eventuale qualificatore, come in `array_static`, `array_inline` e `soa_static`.

Manteniamo PascalCase per i normali tipi della libreria, inclusi `Context`, `Allocator`, `Distinct`, gli enum e tutti i concepts.

Manteniamo inoltre gli operatori di estrazione dei tipi già presenti, come `ElemIn<T>`, evitando l'accesso diretto agli alias mediante `typename T::Elem` nelle API.

Per la costruzione delle slice, riprendi la discussione relativa alle factory `slice_of` e `slice_from`, distinguendo opportunamente i casi d'uso.

Aggiorna SPEC.md affinché questa distinzione sia formalizzata e coerente in tutto il nuovo modulo base.

## 2. Implementazioni di riferimento

Prima di progettare la SOA, studia attentamente la nostra implementazione precedente:

- `include/libcx/arr/multi_array.hh`
- `include/libcx/arr/__multi_array_old.hh`
- `include/libcx/mem/multi.hh`

La versione più recente di `MultiArray` è già una buona base implementativa. Utilizza:

- una singola allocazione condivisa;
- puntatori tipizzati alle singole colonne;
- lunghezza e capacità condivise;
- custom allocator;
- calcolo degli offset e degli allineamenti;
- rilocazione delle colonne mediante memmove;
- ripristino del layout in caso di fallimento durante lo shrink.

Recuperiamo le scelte implementative valide, adattandole alla nuova filosofia e alle API di base. Non siamo vincolati alle vecchie API.

Studia inoltre il codice effettivo di Odin, in particolare:

- `base/runtime/core_builtin_soa.odin`
- `src/types.cpp`
- `src/llvm_backend_utility.cpp`
- `src/llvm_backend_expr.cpp`
- `src/llvm_backend_stmt.cpp`
- `tests/core/runtime/test_core_runtime.odin`
- `tests/internal/test_soa_fixed_stagger.odin`
- `tests/internal/test_soa_split.odin`

Una precedente analisi è stata effettuata sulla revisione Odin `39feafa5f56b3b1e687b747eecf03ee82a72b631`. Alcune ottimizzazioni potrebbero differire nella copia locale.

Mantieni le attribuzioni e le licenze richieste per il codice derivato da Odin, aggiornando `base/LICENSE.txt`.

## 3. Tipi SOA

Per il momento voglio esclusivamente tre tipi:

- `soa<Ts...>`: SOA dinamica, equivalente di `array`.
- `soa_slice<Ts...>`: vista SOA, equivalente di `slice`.
- `soa_static<N, Ts...>`: SOA statica, equivalente di `array_static`.

Non implementare `soa_inline` o ulteriori varianti al momento.

La SOA dinamica deve avere una singola allocazione contenente tutte le colonne, con puntatori tipizzati, `len`, `cap` e `Allocator`.

La SOA slice deve essere una vista leggera, contenente i puntatori alle colonne e una lunghezza condivisa.

La SOA statica deve contenere direttamente gli array dei campi, con dimensioni e offset determinati a compile time. Non deve memorizzare puntatori alla propria rappresentazione.

Mantieni strutture passive, rappresentazione pubblica, gestione esplicita della memoria e free functions.

## 4. Layout e ottimizzazione della cache

Una delle ottimizzazioni più interessanti individuate in Odin è il padding selettivo delle colonne, implementato in:

- `_soa_layout` nel runtime;
- `soa_stagger_column` nel compilatore.

Vogliamo recuperare questa ottimizzazione sia per `soa` che per `soa_static`.

Quando le colonne iniziano a indirizzi distanti multipli di 4 KiB, accessi simultanei agli stessi indici delle diverse colonne possono causare conflitti nei set della cache L1.

Odin utilizza una periodicità di 4096 byte e una distanza desiderata di 128 byte modulo 4096. Introduce padding soltanto quando necessario, limitandolo alla dimensione della colonna e comunque a 4096 byte. L'ottimizzazione riguarda le prime 32 colonne e preserva l'ordine originale dei campi.

Esempio con sei colonne f32 e capacità 1024:

    Offset tradizionali: 0, 4096, 8192, 12288, 16384, 20480
    Offset Odin:         0, 4224, 8448, 12672, 16896, 21120

    Dimensione tradizionale: 24576 byte
    Dimensione Odin:         25216 byte

Una precedente serie di microbenchmark, effettuata con Clang 19.1.7, AVX2, -O3 e un AMD EPYC virtualizzato, ha prodotto i seguenti fattori di accelerazione del layout Odin:

    Colonne    1024 elem.    1152 elem.    4096 elem.
       6          1.01x         0.98x         1.04x
       8          1.34x         0.99x         1.11x
      12          4.51x         0.99x         4.84x
      16          8.10x         1.00x         9.97x

Sono risultati sintetici e dipendenti dall'hardware e dal workload. Dimostrano però che vale decisamente la pena integrare questa ottimizzazione.

Non confondere il padding selettivo con l'allineamento indiscriminato di tutte le allocazioni a 64 o 128 byte. Quest'ultimo potrebbe impedire al nostro heap allocator di utilizzare il percorso efficiente basato su realloc.

Prevedi un calcolo centralizzato del layout che restituisca gli offset, la dimensione totale e l'allineamento richiesto. Gestisci correttamente gli overflow nell'aritmetica delle dimensioni.

## 5. Rilocazione e gestione della memoria

Il padding di Odin modifica un presupposto del nostro vecchio `_multi_relayout`.

Nel layout precedente era possibile determinare la direzione degli spostamenti di tutte le colonne in funzione della crescita o della riduzione della capacità.

Con il nuovo layout, gli offset delle colonne non sono necessariamente monotoni rispetto alla capacità. Aumentare la capacità può persino ridurre la dimensione totale dell'allocazione.

Caso concreto con i tipi u8, f64, u16, f32:

    Capacità precedente: 421
    Offset precedenti:   0, 424, 3792, 4736
    Dimensione:          6424 byte

    Nuova capacità:      422
    Nuovi offset:        0, 424, 3800, 4648
    Dimensione:          6336 byte

Studia `_reserve_soa` di Odin e recupera la sua strategia:

- Spostare le colonne dirette verso indirizzi superiori procedendo dall'ultima alla prima.
- Spostare le colonne dirette verso indirizzi inferiori procedendo dalla prima all'ultima.
- Quando il nuovo blocco è più piccolo, considerare la ricostruzione mediante allocazione separata e copia diretta.
- Gestire correttamente overlap e fallimenti dell'allocator.
- Aggiornare puntatori e metadata rispettando le garanzie dell'API.

Un prototipo sperimentale basato su questa strategia ha superato 24576 prove di crescita utilizzando heap e arena di libcx.

Un caso di regressione particolarmente utile è costituito da colonne di dimensioni `{4, 1, 8, 2, 2, 1}`, allineamento massimo 8 e passaggio da capacità 1039 a 1040. Applicare il vecchio algoritmo a passaggio singolo al nuovo layout provoca la sovrascrittura di dati ancora da rilocare.

Per lo shrink, studia la strategia di Odin e confrontala con quella del nostro vecchio MultiArray e con il nuovo array. Decidiamo insieme le semantiche, soprattutto rispetto a eventuale troncamento, allocator che non supportano Free e garanzie in caso di fallimento.

Valuta inoltre quanto sia opportuno preservare l'intera vecchia capacità oppure soltanto gli elementi vivi. Odin e la nostra vecchia implementazione adottano strategie differenti in alcuni percorsi. La decisione deve essere coerente con i contratti di base.

## 6. Strategie alternative di riallocazione

Abbiamo analizzato due strategie:

1. Resize del blocco seguito dalla rilocazione delle colonne.
2. Nuova allocazione e copia diretta delle colonne nelle posizioni definitive.

La prima è eccellente quando il blocco può crescere in-place. La seconda può evitare una copia intermedia dell'intero blocco quando l'allocator deve comunque spostarlo.

Microbenchmark con gli allocator di libcx, capacità iniziale 65536, occupazione del 25%, operazioni non-zeroed:

- Heap, allineamento 8 byte: resize circa 2.2x più veloce.
- Heap, allineamento 64 byte: allocazione e copia circa 5.7x più veloci.
- Arena, ultima allocazione: resize circa 5.9x più veloce.
- Arena, allocazione intermedia: allocazione e copia circa 6.9x più veloci.

I risultati sono indicativi e dipendono dalle condizioni di allocazione.

Per il momento partiamo dalla strategia di Odin e non modifichiamo arbitrariamente l'allocator API.

In futuro potremmo valutare un'operazione che tenti esclusivamente il resize in-place, permettendo alla SOA di scegliere una copia diretta in caso di impossibilità. Documenta questa possibilità nel TODO.md.

Presta attenzione anche al comportamento dei nostri allocator rispetto al protocollo QueryFeatures e al mancato supporto al rilascio individuale.

## 7. Estensione di tuple e rappresentazione delle SOA

Abbiamo deciso di estendere `tuple` da 8 a 32 elementi e di riutilizzarla come primitiva per tutte le rappresentazioni SOA.

Manteniamo l'attuale approccio basato su specializzazioni esplicite, aggregati passivi e structured binding nativi.

Per ridurre la ripetizione del codice, generiamo le specializzazioni mediante una macro `CX_DEFINE_TUPLE`, sfruttando le macro `CX_FOR_EACH` e `CX_FOR_EACH_COMMA` già presenti nel progetto.

Proposta:

    #define CX__TUPLE_PARAM(i) typename E##i
    #define CX__TUPLE_TYPE(i)  E##i
    #define CX__TUPLE_FIELD(i) E##i e##i;

    #define CX_DEFINE_TUPLE(...)                                   \
        template<CX_FOR_EACH_COMMA(CX__TUPLE_PARAM, __VA_ARGS__)>    \
        struct tuple<CX_FOR_EACH_COMMA(CX__TUPLE_TYPE, __VA_ARGS__)> \
        {                                                          \
            CX_FOR_EACH(CX__TUPLE_FIELD, __VA_ARGS__)                \
        };

Genera tutte le specializzazioni da 1 a 32 elementi:

    CX_DEFINE_TUPLE(00)
    CX_DEFINE_TUPLE(00, 01)
    CX_DEFINE_TUPLE(00, 01, 02)
    ...

La specializzazione di arità zero rimane esplicita.

Usa `E00`, `E01`, ..., `E31` per i parametri template e `e00`, `e01`, ..., `e31` per i membri.

Aggiorna conseguentemente:

- get<I>;
- is_tuple e i relativi concepts;
- deduction guide e alias;
- accessi diretti ai membri nei call site;
- documentazione e test.

Preserva lo static_assert che impedisce l'estrazione di array da tuple temporanee mediante get, indicando di utilizzare gli structured binding.

Verifica il corretto funzionamento delle macro per tutte le arità fino a 32. I suffissi 00, 01, ..., 31 sono token destinati alla concatenazione dei nomi, non valori numerici da interpretare direttamente.

### Integrazione con le SOA

Utilizza tuple come rappresentazione interna delle colonne:

- `soa`: tuple di puntatori tipizzati.
- `soa_slice`: tuple di puntatori tipizzati.
- `soa_static`: tuple di SoaColumn.

Per la SOA statica, la proposta è:

    template<PassiveType T, ssize N, ssize P>
    struct SoaColumn
    {
        array_static<T, N> buf;
        u8                 padding[P];
    };

Prevedi una specializzazione per P == 0.

Genera a compile time la tuple di SoaColumn con i padding determinati dall'algoritmo di layout discusso precedentemente.

Verifica che gli offset effettivi prodotti dal compilatore corrispondano al layout previsto, considerando anche gli allineamenti e l'eventuale padding implicito delle strutture.

Non introdurre una rappresentazione ricorsiva dedicata alle SOA. Riutilizziamo tuple e array_static, che abbiamo già implementato e che rappresentano precisamente le primitive necessarie.

Il limite di 32 colonne è accettabile per questa iterazione. Potremo estenderlo facilmente quando necessario e rivalutare l'intera implementazione di tuple quando sarà disponibile la reflection.

L'utilizzo di tuple fino a 32 elementi costituisce una decisione progettuale già concordata.

## 8. API e accesso ai dati

Vorrei un'API il più possibile coerente con gli array e le slice già presenti in base.

Considera le operazioni di Odin:

- len, cap;
- accesso tipizzato alle colonne;
- slicing;
- soa_zip, soa_unzip;
- copy;
- cx_make, cx_delete;
- reserve, resize, shrink;
- append, append_nothing;
- inject_at;
- ordered_remove, unordered_remove;
- pop, pop_safe;
- clear;
- relative varianti non_zeroed, dove appropriate.

L'accesso a una colonna dovrebbe restituire una normale slice tipizzata. Una possibile proposta di naming è `column<I>(s)`, da discutere.

Esempio indicativo:

    soa<f32, f32, u32> entities = none;

    append(entities, 10.0f, 20.0f, u32(42));

    auto xs  = column<0>(entities);
    auto ys  = column<1>(entities);
    auto ids = column<2>(entities);

    cx_delete(entities);

Vorrei recuperare anche `soa_zip` e `soa_unzip` di Odin, che permettono di costruire e scomporre viste SOA senza allocazioni e copie.

    auto stereo = soa_zip(left, right);
    auto [l, r] = soa_unzip(stereo);

Odin utilizza la lunghezza minima delle slice ricevute da soa_zip.

Dobbiamo ancora discutere:

- accesso al singolo elemento logico distribuito su più colonne;
- restituzione di valori oppure riferimenti ai campi;
- possibilità di utilizzare structured binding;
- gestione di soa_unzip con più campi di quanti ne supporti tuple;
- iterazione sugli elementi e sulle colonne;
- const correctness;
- ownership ed eventuale allocazione esplicita di soa_slice;
- invalidazione delle viste e dei puntatori;
- semantica di copy e delle operazioni che ricevono viste sovrapposte.

Considera che anche una rilocazione in-place può invalidare i puntatori delle colonne quando cambiano i loro offset.

In particolare voglio supportare correttamente il self-append:

    append(a, slice_of(a));

La sorgente deve essere ricostruibile anche dopo una riallocazione. Studia l'approccio di Odin basato sull'indice della sottovista.

Attenzione alle viste costruite mediante soa_zip: non possiamo assumere che tutte le colonne siano disgiunte o che una vista arbitraria rappresenti necessariamente una sottosequenza coerente di una singola SOA.

## 9. Prestazioni, zeroing e SIMD

Cura la separazione tra le operazioni che modificano la length, quelle che modificano la capacity e quelle che devono inizializzare effettivamente i dati.

Evita zeroing e copie ridondanti, preservando i contratti delle operazioni:

- clear deve modificare soltanto la length;
- resize_non_zeroed entro la capacità deve modificare soltanto la length;
- unordered_remove deve spostare soltanto l'ultimo elemento;
- ordered_remove deve utilizzare spostamenti per colonna;
- copy deve sfruttare copie contigue per colonna;
- append deve mantenere minimale il percorso senza riallocazione.

Separa opportunamente il percorso frequente di append dal percorso di crescita, seguendo Odin.

Sfrutta cx_restrict nelle procedure in cui la non sovrapposizione delle regioni è garantita da contratto.

Abbiamo verificato che Clang riesce a vettorizzare cicli con 24 e 32 colonne indipendenti quando dispone delle informazioni di non-aliasing, mentre nei corrispondenti esperimenti con puntatori ordinari rinuncia alla vettorizzazione.

Questo è stato verificato sia per AVX2 sia cross-compilando per Apple M1 con NEON.

Studia inoltre le conversioni AoS ↔ SoA presenti in Odin:

- trasposizioni SIMD di blocchi 4x4;
- trasposizioni 8x8 con AVX2;
- specializzazioni per campi omogenei da 4 e 8 byte;
- load/store strutturati NEON;
- gestione scalare degli elementi residui;
- percorsi specializzati in funzione del numero e della dimensione dei campi.

Abbiamo verificato che semplici cicli C++ specializzati a compile time permettono già a Clang di generare ld2, ld3, ld4 e le corrispondenti istruzioni st2, st3, st4 su Apple M1.

Sfruttiamo l'autovettorizzazione dove possibile. Recuperiamo le specializzazioni esplicite di Odin quando offrono vantaggi dimostrabili.

Sono particolarmente interessato anche alle applicazioni audio, come interleaving e deinterleaving di buffer multicanale.

## 10. Reflection e sviluppi futuri

Per il momento la rappresentazione variadica esplicita è sufficiente:

    soa<f32, f32, u32>

Permette anche di controllare esplicitamente quali campi mantenere aggregati e quali separare, ottenendo parte della flessibilità di #soa_split di Odin.

In futuro, quando Clang supporterà adeguatamente la reflection di C++26, vogliamo valutare:

    soa<Particle>

con generazione automatica delle colonne a partire da una struttura definita dall'utente.

La reflection rappresenterà una seconda importante iterazione di cplus e potrà semplificare anche tuple, type information, traits, enum, hashing strutturale, formatting e serializzazione.

Non introdurre adesso complesse infrastrutture per emulare queste funzionalità.

## 11. TODO.md del modulo base

Crea o aggiorna:

    include/libcx/base/TODO.md

Il file deve raccogliere le opportunità di miglioramento, le ottimizzazioni rimandate e le questioni che vogliamo rivalutare nelle successive iterazioni di base.

Includi almeno:

- eventuale operazione dell'allocator per tentare esclusivamente il resize in-place;
- scelta delle strategie di riallocazione in funzione dell'allocator e dell'occupazione;
- ottimizzazione delle copie intermedie durante la crescita;
- ulteriori benchmark del padding della SOA sulle diverse architetture;
- specializzazioni SIMD delle conversioni AoS ↔ SoA eventualmente rimandate;
- ottimizzazioni legate a lifetime, aliasing e autovettorizzazione;
- futura revisione di tuple e type information mediante reflection;
- generazione automatica delle SOA mediante reflection;
- eventuali ulteriori opportunità individuate durante l'analisi.

Per ogni punto descrivi brevemente il problema, il possibile miglioramento, le motivazioni e le eventuali condizioni per adottarlo.

Non considerare il TODO come una lista di modifiche da implementare immediatamente.

## 12. Test e benchmark

Quando procederemo con l'implementazione, prepara test e benchmark specifici per le SOA.

Verifica almeno:

- layout con tipi e allineamenti differenti;
- padding selettivo della cache;
- capacità zero;
- crescita, shrink e rilocazione delle colonne;
- offset decrescenti durante la crescita;
- conservazione dei dati e gestione degli errori;
- allocator heap e arena;
- zeroing e varianti non_zeroed;
- viste, slicing, zip e unzip;
- self-append e overlap supportati;
- accesso const e mutable;
- copia per valore della SOA statica;
- utilizzo constexpr;
- SOA con più di otto colonne.

Per le prestazioni confronta AoS, SOA tradizionali e SOA con padding di Odin, includendo campi omogenei ed eterogenei, workload su particelle, aggiornamento simultaneo di più colonne e conversioni di buffer audio.

Utilizza anche l'analisi dell'assembly generato da Clang dove utile.

## 13. Modalità di lavoro

IMPORTANTE: non partire immediatamente con l'implementazione completa.

Voglio che tu studi nuovamente il codice di Odin e le implementazioni precedenti di libcx, valuti quanto riportato in questo documento e mi presenti le tue considerazioni.

Proponi una rappresentazione concreta dei tre tipi e degli esempi di utilizzo realistici, discutendo le questioni ancora aperte, le opportunità di ottimizzazione e gli eventuali problemi che individui.

Voglio mantenere un confronto progettuale prima di iniziare. Non dare per definitive le proposte implementative riportate qui, salvo le decisioni di naming e di scope già concordate.

L'obiettivo è ottenere un'implementazione estremamente efficiente, minimale, pragmatica e coerente con cplus, recuperando tutto il know-how rilevante di Odin e il lavoro di qualità già presente nella nostra vecchia implementazione.

Non effettuare commit o push senza indicazioni esplicite.
