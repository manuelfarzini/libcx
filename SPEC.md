# CPlus — Style and conventions

- Questo file vuole essere una sorta di specifica di `cplus`, lo pseudo linguaggio che otteniamo grazie una
  selezione di feature degli ultimi standard `C++`, `libcx`, le nostre macro e le nostre convenzioni.

- Per la filosofia generale del progetto e la metodologia di lavoro riferirsi ad `AGENTS.md`.

- Gli esempi servono a rendere inequivocabili le regole, non sono implementazioni complete o API definitive.

- Dove una questione è ancora aperta non ci inventiamo una convenzione.

- Quanto imposto da una regola si applica obbligatoriamente salvo casi particolari definiti in altre regole.

  Ad esempio:
  - Regola1: '[...] sono consentite solo free functions, banditi i metodi [...]'.
  - Regola2: '[...] in una collezione è consentito definire iteratori e subscript operator [...]'.

## Linguaggio e paradigma

- Utilizziamo `C++` in modo strettamente procedurale. `cplus` è fondamentalmente `C` con qualche cosa in
  più, non un altro modo di fare OOP in C++.

- Solo `struct` passive per rappresentare i dati e `free functions` per operarci.

- Banditi: `class`, rappresentazioni private, ereditarietà, virtual methods, costruttori, distruttori,
  gestione implicita delle risorse, eccezioni ed RTTI.

- Utilizziamo templates, concepts, `constexpr`, overloading delle `ff`, `aggregate initalization`, sistemi
  di macro, metaprogramming controllato e le altre feature che ci servono concretamente.

- Consentiti alcuni operatori e member functions necessari (e.g. iteratori), ma non sono il modello su cui
  basare le API. Si vedano le sezioni relative.

- Preferire procedure con un nome alle lambda. Evitare le lambda captures. Sono ammesse le lambda interne a
  macro o meccanismi che le richiedono tecnicamente, come `defer`, `cx_often` e `cx_rare`.

- Le implementazioni di `defer` e `Distinct` sono approvate e costituiscono eccezioni alle regole di cui
  sopra, nei limiti descritti nella sezione Language Extensions.

- Seguono esempi di styling

## Standard library e dipendenze

- Evitiamo la standard library di C++ e, per quanto possibile, anche quella di C. Preferiamo compiler
  builtins, intrinsics, header e API native del sistema operativo e le nostre implementazioni.

- Non confondere l'utilizzo diretto delle standard library con le eventuali dipendenze binarie dalla libc e
  dal runtime del compilatore. Non stiamo imponendo una build freestanding.

- Centralizziamo gli include degli header C e del sistema operativo della libreria in `base/prelude.hh`.
  `<stdlib.h>` fa eccezione ed è incluso dal backend heap POSIX in `base/allocator.hh`. Altre eccezioni
  vanno concordate caso per caso. Gli include diretti degli header di libcx restano espliciti.

- Se manca una funzionalità non introdurre silenziosamente una dipendenza da `std::` o da una libreria
  esterna. Valutare la primitive effettivamente necessaria. Non introdurre nuove dipendenze esterne senza
  approvazione esplicita.

- Non aggiungere wrapper che non introducano alcuna semantica utile.

- Le dipendenze residue già presenti, come `<initializer_list>`, non costituiscono precedenti per introdurne
  altre. Il loro progressivo rimpiazzo verrà affrontato nei relativi task.

## Organizzazione delle directory

- Organizzazione delle directory principali del progetto:

  ```
  libcx/
  ├── include/
  │   └── libcx/
  │       ├── __old/
  │       ├── bench/
  │       │   └── bench.hh
  │       └── base/
  │           ├── LICENSE.txt
  │           ├── TODO.md
  │           ├── prelude.hh
  │           ├── trait.hh
  │           ├── concept.hh
  │           ├── iterator.hh
  │           ├── tuple.hh
  │           ├── bit_set.hh
  │           ├── memory.hh
  │           ├── internal/
  │           │   └── memory.hh
  │           ├── alloc_mode.hh
  │           ├── allocator.hh
  │           ├── hash.hh
  │           ├── context.hh
  │           ├── slice.hh
  │           ├── array.hh
  │           ├── soa.hh
  │           ├── map.hh
  │           ├── string.hh
  │           └── builtin.hh
  ├── test/
  ├── bench/
  └── tool/
  ```

## Foundation

- `include/libcx/base/prelude.hh` è la foundation di tutta la libreria, il primo header nella gerarchia
  delle dipendenze. Non dipende da nessun altro header di libcx e tutti gli altri ne dipendono.

- Contiene le definizioni di piattaforma (HAL), inclusi attributes e decorators, i tipi e le utilities
  fondamentali, le language extensions, le macro generative e le nostre macro sintattiche e semantiche.

- Clang/LLVM è l'unico compilatore supportato su Windows, Linux e macOS. Sono supportati
  esclusivamente target a 64 bit. La configurazione di default è C++23. Si possono usare builtins
  ed estensioni di Clang, incluse le estensioni GNU che Clang implementa, sui target interessati.
  Se una feature dipende dalla versione di Clang o dal target, verificarne la disponibilità.

- I flag HAL di sistema e ABI sono sempre definiti a `0` o `1`: usare `#if CX_SYSTEM_WIN`,
  `#if CX_ABI_MSVC`, ecc. `clang-cl` è Clang con il driver in stile Microsoft;
  `CX_ABI_MSVC` identifica l'ABI e rimane utile anche con un solo compilatore.

- Gli overload pubblici di `mem_copy` sono in `base/memory.hh`; l'implementazione della copia
  è in `base/internal/memory.hh`, inclusa dall'header pubblico.

- Le macro sintattiche (custom keywords) sono definite all'inizio di `base/prelude.hh`.
  Le definizioni successive usano la sintassi di `cplus` come il resto della libreria.

- Il modulo `base/` ha lo scopo di contenere i meccanismi e i tipi fondamentali su cui si basa il resto
  della libreria, analogamente a `base/runtime` di Odin: allocator, context, gestione della temporary
  memory, rappresentazioni fondamentali dei dati e primitive di allocazione.

  `tuple` e il relativo alias `Res` sono definiti in `base/tuple.hh`. I tipi di errore specifici dei vari
  domini sono definiti nei rispettivi moduli, non nella foundation.

- Il futuro modulo `mem/` conterrà gli allocator e i meccanismi di memoria destinati all'utilizzo
  pubblico (fixed arena, virtual arena, pool, ecc.).

- Mantenere unidirezionali le dipendenze tra i moduli, evitando dipendenze circolari. I meccanismi di base
  non dipendono dai moduli di livello superiore, come `io/` e `fmt/`.

## Macro sintattiche e semantiche

- Utilizzare le keyword di `cplus` al posto delle corrispondenti keyword native di C++.

- Keyword per la definizione di procedure, tipi funzione e variabili:

  - `fn` (`inline auto`): definizione di funzione. Utilizzarla per tutte le free functions, anche quelle con
    internal linkage.

    - Lo specificatore `inline` non altera l'eventuale internal linkage della funzione. Trattandosi inoltre
      di un caso molto raro nella nostra libreria header-only, utilizziamo semplicemente `fn` per tutte le
      free functions.

  - `proc` (`auto`): dichiarazione di tipi funzione e puntatori a funzione, NON definizione di procedure.

  - `odef` (`inline`): definizione condivisa di una variabile o costante tra translation units.

  - `tloc` (`thread_local`): definizione di una variabile con storage specifico per thread. Utilizzare
    `odef tloc` quando la definizione deve essere condivisa tra translation units.

  - `sloc` (`static`): definizione di una variabile locale persistente tra le chiamate.

  - `glob` (`static`): definizione di variabili globali con internal linkage e/o static members.

    A namespace scope, ogni translation unit ha una propria istanza della variabile; non confondere
    questa semantica con quella di `odef`.

- Attributi e decoratori delle funzioni:

  - Sono prefissati con `cx_`, non abbravviati quanto le keyword e precedono queste nelle dichiarazioni.

  - `cx_inline` e `cx_noinline`: richieste effettive di inlining e no-inlining, da non confondere con la
    semantica di `inline` in C++.

  - `cx_inline_clos` e `cx_noinline_clos` sono i decoratori da scrivere dopo gli argomenti di una lambda.
    Dove supportati, richiedono rispettivamente inlining (hot) e no-inlining (cold). `cx_often` e
    `cx_rare` e le loro varianti `_if` eseguono il blocco all'interno di una lambda.

  - `cx_intern` (`static`): internal linkage intenzionale, NON un marker per le funzioni private.

    In C++ `static` è uno specificatore, in questo contesto noi lo trattiamo semanticamente come un
    decoratore della funzione.

  - `cx_hide`: riguarda la visibilità del simbolo.

- Altre keyword e macro sintattiche da utilizzare in sostituzione alla sintassi nativa:

  - `cons` (`constexpr`): per le dichiarazioni di variabili, funzioni, ecc. Nei rami a compile time
    utilizziamo la sintassi nativa `if constexpr`, senza sostituire `constexpr` con `cons`.

  - `comp` (`consteval`).

  - `noexce` (`noexcept`).

  - `with` (`requires`) per le clausole di vincolo delle dichiarazioni. Nelle requires-expression
    utilizzate per definire un concept si usa invece la keyword nativa `requires`.

  - `declt(x)` (`decltype(x)`).

  - `proposition` (`inline constexpr bool`).

  - `none` (`{}`): inizializzazione al valore di assenza o all'insieme vuoto, secondo il tipo
    previsto dal contesto. Si veda la sezione relativa ai valori speciali.

  - `size_of(T)`, `size_of...(Ts)` (parameter pack), `align_of`, `align_as` e `count_of` (array nativi).

  - `like` (`[[likely]]`) e `unlike` (`[[unlikely]]`).

- NON aggiungere altri alias sintattici se non esplicitamente richiesto.

- Esempi:

  ```
  using TransformProc = proc (*)(f32 x) noexce -> f32;

  odef cons ssize DEFAULT_CAP = 16;

  odef tloc ssize thread_counter = 0;

  cx_inline cons fn square(f32 x) noexce -> f32
  {
      return x * x;
  }

  cx_noinline fn next_id() noexce -> ssize
  {
      sloc ssize id = 0;
      ssize result = id;
      id += 1;
      return result;
  }

  cx_intern fn test_allocator() noexce -> void
  {
  }

  // If a long function doesn't fit the line, then the attributes will break first.
  cx_inline cx_intern
  fn do_a_specific_job_from_one_buffer_to_another(mutaptr dst, readptr src, ssize len) noexce -> ssize
  {
  }
  ```

## Language Extensions

- `defer` e `Distinct` sono meccanismi generali di `cplus`, definiti nella foundation. Non costituiscono
  un precedente per introdurre normalmente costruttori, distruttori, conversion operators o RAII.

### `defer`

- `defer` consente di specificare esplicitamente un'operazione da eseguire all'uscita dallo scope corrente.
  Le operazioni differite nello stesso scope vengono eseguite in ordine inverso rispetto alla loro
  dichiarazione.

- Sono ammesse le lambda captures e i meccanismi di lifetime necessari alla sua implementazione.
  L'operazione differita è esplicita nel codice del chiamante, non associata implicitamente al tipo di
  una risorsa. `defer` non introduce un modello generale di ownership.

- `cx_defer_loop(init, cleanup)` inizializza una volta e ripete il corpo. `cx_dl_stop()` fa terminare il
  ciclo dopo l'iterazione corrente. Il cleanup vede le variabili dichiarate in `init` e viene eseguito
  una volta all'uscita dal ciclo, anche su `break` o `return`.

### `Distinct`

- `Distinct<T, Tag>` consente di definire tipi distinti a partire da uno stesso tipo sottostante,
  analogamente ai distinct types di Odin. Un semplice alias non sarebbe sufficiente a distinguerli.

- Utilizziamo un tag specifico per ogni tipo, generato dalla macro `CX_DISTINCT`. Il tag identifica il
  tipo e non occupa spazio nella rappresentazione dei suoi valori.

- Sono ammesse le conversioni implicite dal e verso il tipo sottostante. Due tipi distinct con tag diversi
  non sono implicitamente convertibili direttamente l'uno nell'altro attraverso le normali conversioni
  del wrapper. Non si tratta di un meccanismo che impedisce qualsiasi operazione tra domini differenti.

- L'implementazione costituisce un'eccezione al divieto di costruttori e conversion operators.

  ```
  template<typename T, typename Tag>
  struct Distinct
  {
      T val;
      cons Distinct() noexce = default;
      cons Distinct(T v) noexce : val{v} {}
      cons operator T() const noexce { return val; }
  };

  #ifndef CX_DISTINCT
  #    define CX_DISTINCT(Name, T) Name = ::cx::Distinct<T, struct Name##Tag>
  #endif
  ```

- Un caso d'uso è distinguere identificatori con lo stesso tipo sottostante.

  ```
  using CX_DISTINCT(UserID, u64);
  using CX_DISTINCT(GroupID, u64);
  ```

### Enum e `bit_set`

- Per un insieme di valori enumerati usiamo `enum` nativi non scoped con tipo sottostante esplicito.
  I valori sono enumeratori, non costanti definite su un alias intero o su un `Distinct`. Riservare
  le costanti esterne a valori derivati, combinazioni e default effettivi.

- Se lo zero indica assenza, dichiarare `NomeTipo_None = 0` nell'enum e usare `none` per esprimere
  l'assenza. Se lo zero è un valore effettivo, come `AllocMode_Alloc`, non aggiungere un enumeratore
  per l'assenza.

- `bit_set<E, U>` rappresenta un insieme di valori dell'enum `E` in un intero unsigned `U` (`u32`
  di default). Gli enumeratori sono indici a partire da zero, non maschere. L'indice zero occupa
  il bit meno significativo. Un indice fuori dallo storage è assente e non modifica il set.

  ```
  bit_set<AllocMode> modes = none;
  insert(modes, AllocMode_Alloc);
  modes = modes | bit_set_of(AllocMode_Free, AllocMode_Resize);
  remove(modes, AllocMode_Free);
  cx_assert(contains(modes, AllocMode_Alloc));
  ```

## Naming

- Tipi ordinari e concepts in `PascalCase` (`Context`, `Allocator`, `Distinct`, `AllocMode`,
  `SomeArray`), funzioni, variabili, argomenti e campi in `snake_case`.

  - Se un `concept` insiste su una famiglia di tipi, utilizza il prefisso `Some`, e.g. `SomeArray`,
    `SomeIntegral`, `SomeSoa`. Può trattarsi sia di una famiglia di specializzazioni di un template
    generico, sia di una famiglia di tipi accomunati da una proprietà.

- I tipi primitivi e quelli trattati come primitivi sono minuscoli: `s32`, `ssize`, `b32`, `mutaptr`,
  `readptr`, `string`, `string16`, `cstring`, `cstring16`, ecc.

- Anche i tipi builtin di `cplus` sono minuscoli. Il nome della famiglia precede il qualificatore:
  `array`, `array_static`, `array_inline`, `slice`, `map`, `tuple`, `bit_set`, `soa`, `soa_static`,
  `soa_slice`. La convenzione non si estende ai tipi ausiliari, ad es. `SoaColumn`, né a `Res`.

- Mantenere minuscoli anche gli alias fondamentali come `initls` e `dtype`.

- I trait che esprimono una proposizione si chiamano `is_snake_case`, e.g. `is_passive_type`.

- Quando serve un simbolo ausiliario per implementare un trait, una proposition o un concept
  e occorre distinguerlo dal simbolo pubblico, anteporre `_cx` al nome pubblico conservandone
  lo stile: `TupElemIn` → `_cxTupElemIn`, `is_implicit_lifetime` → `_cx_is_implicit_lifetime`.
  La regola è limitata a questa disambiguazione. Le definizioni dirette (`Plain`, `ElemIn`,
  `is_same`, `SomeTuple`, ecc.) non richiedono intermediari.

- I moduli sono minuscoli e singolari: `mem`, `trait`, `concept`, ecc.

- Gli enumeratori sono prefissati con il nome del loro tipo: `AllocMode_Alloc`, `Color_Red`.

- Le factory non allocanti usano normalmente il nome minuscolo del tipo. Quando non è possibile,
  preferire il suffisso `_of` se gli argomenti descrivono direttamente il valore, come in
  `bit_set_of(AllocMode_Alloc, AllocMode_Free)`. Preferire `_from` quando il valore è ricavato
  da una sorgente esistente. Usare altri nomi quando esprimono meglio la semantica.
  `cx_make` è invece il builtin per le operazioni che allocano storage tramite allocator.

- Per lo slicing distinguiamo `slice_of(a)` e `slice_of(a, lo, hi)`, che usano i limiti logici
  di una collezione, da `slice_from(ptr, count)`, che descrive storage esterno fornito dal chiamante.
  Gli intervalli sono semiaperti, `[lo, hi)`. `slice_of` si applica anche a sottoviste, incluse
  stringhe e SOA. Nessuna di queste operazioni alloca o copia elementi.

- Le normali costanti di modulo sono in uppercase, e.g. `DEF_ALIGN`.

- Preferire abbreviazioni solo se chiare nel contesto: `alc`, `buf`, `len`, `cap`, `ptr`, `AllocMode`, ecc.

  Preferire nomi espliciti quando il significato non è evidente.

  ```
  fn example_allocate_thing(Allocator alc, mutaptr ptr) noexce -> AllocError;  // contesto evidente
  ```

- Per i parametri template, una sola lettera va bene se il ruolo è chiaro. Usare nomi come `Arr`, `Slc`
  o `Elm` quando rendono più leggibile il codice.

- Le funzioni interne all'implementazione, non destinate all'API pubblica, hanno un singolo underscore
  iniziale, e.g. `_rep_ok`. Non aggiungere `static` o `cx_intern` per questo motivo.

- Evitare preferibilmente suffissi come `_impl`, `_raw`, `_native`, usarli solo per effettive semantiche.

- Le macro function-like hanno normalmente prefisso `cx_`, quelle generative `CX_`. Le macro interne hanno
  prefisso `cx__` o `CX__`.

  - Le keyword e macro sintattiche sono eccezioni, mentre gli attributi hanno anch'essi prefisso `cx_`.

  ```
  enum Color : u8
  {
      Color_Red,
      Color_Green,
      Color_Blue,
  };

  struct Buffer
  {
      u8*    buf;
      ssize  len;
      ssize  cap;
  };

  cons fn _rep_ok(Buffer const& b) noexce -> b32
  {
      return b.len >= 0 && b.len <= b.cap;
  }
  ```

## Formattazione generale

- Quattro spazi per ogni indentazione, niente tab. Limite generale di 100 colonne inclusive.

- Sono ammesse piccole eccezioni per trait/propositions che risultano decisamente più chiari su una
  singola riga.

- Usare sempre east const, ovvero `T const&`, `T const*`, (quindi NON `const T&` e `const T*`).

- Mantenere compatto ciò che è semplice, in particolare espressioni booleane e loop headers.

- Allineare solo elementi correlati: membri di struct, argomenti/parametri, enumeratori,
  gruppi di costanti correlate.

  Non allineare variabili locali o espressioni scollegate.

- In generale non si allineano i (rarissimi) trailing comments.

  Un caso particolare di allineamento di trailing comments si ha per chiusura concomitante di namespace e
  include guards: in tal caso si utilizza la seguente forma:

  ```
  }       // namespace mem
  }       // namespace cx
  #endif  // SOME_HEADER_HH
  ```

  Nel caso in cui si chiudano solo namespace si usa la regola generale di due spazi.

  ```
  }  // namespace mem
  }  // namespace cx
  ```

- Nelle dichiarazioni allineate utilizzare due spazi tra le colonne tipo/nome. Per i default dei
  parametri su più righe si applica la regola nella sezione Function signatures.

- Non applicare clang-format meccanicamente se non rispetta queste convenzioni.

- Esempi:

  ```
  struct Example
  {
      u8 const*  buf;
      ssize      len;
      ssize      cap;
  };

  ssize offset = 0;
  b32 found = false;

  for (ssize i = 0; i < len; i += 1) {
  }
  ```

## Parentesi graffe e control flow

- Va a capo prima di aprire la graffa per `struct`, `enum` e `union`. Fanno eccezione casi particolari
  ben specificati (come struct vuote o traits) che possono essere compatti o one-liner.

- Le funzioni applicano delle regole custom da vedere nelle sezioni successive.

- `if`, `else`, `for`, `while`, `switch`, ecc. hanno la graffa sulla stessa riga se la condizione
  sta su una riga, altrimenti su una riga a parte.

- Mettere sempre le graffe in `if` ed `else` scritti a mano, anche per un solo statement.

- Per le macro di error propagation `or_*` (si veda la sezione Error handling) utilizziamo le seguenti
  convenzioni di formattazione:

  - In caso di `or_return`, `or_continue`, `or_goto` e `or_break`, se l'intera istruzione, comprese la
    keyword e le eventuali espressioni che la seguono, rientra nelle 100 colonne, la si lascia inline.

  - Altrimenti andare a capo prima della keyword `or_*`, indentandola di DUE spazi rispetto all'inizio dello
    statement. Tenere l'assegnazione e la chiamata sulla stessa riga se ci stanno.

  - In caso di `or_else` si applica lo stesso criterio, contando anche lo spazio e la graffa di apertura
    dopo la keyword. La graffa di apertura rimane sempre sulla stessa riga della keyword.

    - Se `or_else` è inline, il contenuto del blocco è indentato di QUATTRO spazi e la graffa di chiusura è
      allineata all'inizio dello statement.

    - Se `or_else` è su una continuation line, il contenuto del blocco è indentato di ulteriori DUE spazi,
      per un totale di QUATTRO rispetto all'inizio dello statement. La graffa di chiusura è allineata alla
      continuation line.

- NON va a capo prima di `else` e del `while` di un `do ... while`.

- I `case` e `default` sono indentati un livello dentro lo `switch`, i relativi statement un altro livello.

  Non aggiungere uno scope dove non serve.

- Esempi:

  ```
  struct Person
  {
      string  name;
      s32     age;
  };

  struct Tag {};

  if (len == 0) {
      return none;
  } else {
      len -= 1;
  }

  if (a.len == b.len &&
      a.cap == b.cap &&
      a.buf == b.buf)
  {
      return true;
  }

  switch (color) {
      case Color_Red:
          handle_red();
          break;
      default:
          break;
  }

  err = do_something() or_return err;

  err = do_the_job() or_else {
      handle_cleanup();
      return err;
  }

  auto [example_payload, err] = example_long_operation_call(ex_argument_1, ex_argument_2)
    or_return {Payload{0, 0, "", null}, err};
  ```

  ```
  auto [example_payload, err] = example_long_function_invocation(ex_argument_1, ex_argument_2, x)
    or_else {
      handle_cleanup();
      return {Payload{0, 0, "", null}, err};
    }
  ```

  ```
  auto [ptr, err] = mem_alloc(alc, size) or_return {null, err};
  ```

  ```
  auto [ptr, err] = mem_alloc(alc, size) or_else {
      printn("Error in mem_alloc");
      return {null, err};
  }
  ```

## Function signatures

- Utilizzare le trailing return types e le nostre keyword. La formattazione segue le regole seguenti
  nell'ordine specificato, salvo eccezioni ben definite.

  - I constraint a compile time, in `cplus` espressi mediante il blocco `with (<constraints>)`, vanno sempre
    dopo il trailing return type. Utilizzare SEMPRE le parentesi tonde, anche in presenza di un singolo
    constraint.

  - Tutte le funzioni utilizzano `noexce`.

- Si va sempre a capo dopo l'eventuale template parameter list.

- Se tutta la firma, dagli attributi ai constraint, rientra nelle 100 colonne, tutto rimane sulla stessa
  riga (tranne l'eventuale template declaration) e la graffa di apertura va a capo.

  ```
  template<typename T>
  cx_inline cons fn do_something(T x) noexce -> void with (is_integral<T>)
  {
  }
  ```

- Superato il limite delle 100 colonne, i primi a staccarsi sono gli attributi, che vengono raggruppati
  sulla propria riga, come già specificato.

  Se a questo punto il resto della firma rientra nelle 100 colonne non occorre andare ulteriormente a capo.
  La graffa di apertura va a capo.

  ```
  template<typename T>
  cx_inline cx_intern
  cons fn do_a_certain_operation(T arg_x, T arg_y) noexce -> void with (is_integral<T>)
  {
  }
  ```

- Se la firma supera ancora il limite delle 100 colonne, o non ci sono attributi da staccare, si va a capo
  dopo la parentesi tonda di apertura della lista degli argomenti.

  - Si verifica innanzitutto se tutti gli argomenti possono stare insieme sulla riga successiva. In tal caso
    rimangono sulla stessa riga, indentati di quattro spazi.

    ```
    cons fn do_something_with_warlords(
        Crocodile croco, Doflamingo flamingo, Mihawk farmer
    ) noexce -> Shichibukai {
    }
    ```

    Notare la graffa di apertura sulla stessa riga del trailing return type.

    Questo vale anche in presenza di un blocco `with`, purché l'intera riga, compresa la graffa di apertura,
    rientri nelle 100 colonne.

    ```
    cons fn do_something_else(
        auto x, auto y
    ) noexce -> void with (is_integral<declt(x)> && is_integral<declt(y)>) {
    }
    ```

  - Se gli argomenti non rientrano tutti sulla riga successiva, ciascuno va sulla propria riga. I nomi degli
    argomenti sono allineati a due spazi dal tipo più lungo. Allineare gli `=` dei valori di default una
    colonna a destra della virgola dopo il nome più lungo, anche se la virgola è solo ideale perché quel
    parametro ha un default o è l'ultimo. Se dopo il nome più lungo con default rimane un solo spazio,
    spostare la colonna degli `=` di uno spazio. Lasciare due spazi dopo ogni `=`.

    ```
    cons fn do_something_with_an_emperor(
        Crocodile const&   first_warlord,
        Doflamingo const&  second_warlord,
        Mihawk const&      third_warlord,
        Emperor const&     emperor
    ) noexce -> void {
    }
    ```

  - La parentesi tonda di chiusura della lista degli argomenti va sulla propria riga, seguita da `noexce`,
    dal trailing return type, dall'eventuale blocco `with` e dalla graffa di apertura.

- Se a questo punto il blocco `with` non rientra nella stessa riga del trailing return type, contando anche
  la graffa di apertura, si va a capo dopo `with (`.

  - `with (` rimane attaccato al trailing return type.

  - I constraint sono indentati di quattro spazi. Se rientrano nelle 100 colonne rimangono tutti sulla
    stessa riga.

  - Altrimenti si va a capo in corrispondenza degli operatori logici, lasciando l'operatore alla fine della
    riga precedente.

  - La parentesi tonda di chiusura del blocco `with` va sulla propria riga, seguita dalla graffa di
    apertura: `) {`.

  - La formattazione del blocco `with` è indipendente da quella della lista degli argomenti: possiamo avere
    argomenti compatti e constraint multilinea, o viceversa.

    ```
    cx_inline
    cons fn do_something_else(
        auto first, auto second, auto third
    ) noexce -> void with (
        is_integral<declt(first)> && is_integral<declt(second)> && is_integral<declt(third)>
    ) {
    }
    ```

    ```
    cx_inline
    cons fn do_something_else(
        auto  first_integral_value,
        auto  second_integral_value,
        auto  third_integral_value,
        auto  fourth_integral_value
    ) noexce -> void with (
        is_integral<declt(first_integral_value)> && is_integral<declt(second_integral_value)> &&
        is_integral<declt(third_integral_value)> && is_integral<declt(fourth_integral_value)> &&
        is_same<declt(first_integral_value), declt(second_integral_value)>
    ) {
    }
    ```

- Il limite delle 100 colonne include l'eventuale indentazione, gli spazi e la graffa di apertura quando
  questa si trova sulla stessa riga della firma.

- Queste regole valgono anche per funzioni vuote. Un template parameter list multilinea non cambia le regole
  di formattazione della firma.

- Ulteriori esempi:

  - Signature su una singola riga:

    ```
    template<typename T>
    cons fn read(T const& value) noexce -> T with (PassiveType<T>)
    {
        return value;
    }
    ```

  - Signature con attributi sulla propria riga e argomenti su una singola riga intermedia:

    ```
    template<typename T>
    cx_inline
    cons fn validate_container_element(
        T const& value
    ) noexce -> b32 with (PassiveType<T> && TrivCopyable<T>) {
    }
    ```

  - Argomenti su una singola riga intermedia:

    ```
    fn example_with_a_long_name(
        Allocator alc, ssize requested_size, ssize requested_alignment, mutaptr previous_storage
    ) noexce -> Res<mutaptr, AllocError> {
    }
    ```

  - Argomenti su una singola riga intermedia, anche in presenza di valori di default:

    ```
    cx_inline
    fn mem_alloc(
        Allocator alc, ssize size, ssize align = DEF_ALIGN, SourceLoc loc = source_location()
    ) noexce -> Res<mutaptr, AllocError> {
    }
    ```

  - Un argomento per riga, con allineamento dei nomi e degli eventuali valori di default:

    ```
    cx_inline
    fn mem_resize(
        Allocator  alc,
        mutaptr    previous_storage,
        ssize      previous_allocation_size,
        ssize      requested_allocation_size,
        ssize      align                     =  DEF_ALIGN,
        SourceLoc  loc                       =  source_location()
    ) noexce -> Res<mutaptr, AllocError> {
    }
    ```

  - Argomenti compatti e blocco `with` multilinea:

    ```
    template<typename E, typename S, typename Source>
    cons fn allocate_array_storage(
        Allocator alc, Source const* source, S requested_cap, ssize align = DEF_ALIGN
    ) noexce -> Res<array<E>, AllocError> with (
        PassiveType<E> && SameAs<Plain<E>, Plain<Source>>
    ) {
    }
    ```

  - Argomenti multilinea e blocco `with` multilinea:

    ```
    template<typename E, typename S, typename Source>
    cons fn allocate_array_storage(
        Allocator      alc,
        Source const*  source,
        S              requested_cap,
        ssize          requested_alignment,
        ssize          previous_allocation_size
    ) noexce -> Res<array<E>, AllocError> with (
        PassiveType<E> && SameAs<Plain<E>, Plain<Source>>
    ) {
    }
    ```

## Formattazione delle macro

- Proteggere le definizioni delle macro della libreria con un proprio `#ifndef`, anche per le macro interne
  e per quelle definite in un ramo di piattaforma.

- Le macro semplici che stanno entro 100 colonne rimangono su una riga, comprese le macro sintattiche
  volutamente compatte.

- Nelle macro multilinea indentare il replacement normalmente. Andare a capo in punti significativi,
  preservando eventuali dichiarazioni o statement generati separatamente.

- Allineare i backslash localmente alla singola macro, con uno spazio dopo la sua riga continuata più lunga.
  Non contare la riga finale che non ha backslash. Con un solo backslash di continuazione, mettere un solo
  spazio prima di esso.

- Il backslash e lo spazio contano nel limite delle 100 colonne. Niente padding a un margine fisso,
  allineamenti con altre macro o trailing whitespace.

- Non cambiare la semantica di espansione per motivi di formattazione. Una macro non può generare nuove
  direttive eseguibili del preprocessore (`#undef`, ecc.).

  ```
  #ifndef fn
  #    define fn inline auto
  #endif

  #ifndef or_return
  #    define or_return ; if (err) unlike return
  #endif

  #ifndef CX_DEFINE_PAIR
  #    define CX_DEFINE_PAIR(T) \
          using First = T;     \
          using Second = T
  #endif
  ```

## Templates e constraints

- Il template declaration va normalmente su una riga a parte. Se il template parameter list non ci sta su
  una riga si applica lo stesso approccio degli argomenti di una funzione, ovvero break dopo l'apertura
  della parameter list `<`  e, se non eccedono i 100 caratteri, si mettono tutti i template parameter
  alla riga successiva, altrimenti uno per riga. Si chiude con `>` sulla propria riga e si fa break di nuovo
  prima della dichiarazione di funzione, aggregato, ecc.

- Preferire NON utilizzare `enable_if` o altri strumenti similari all'interno della parameter list ove
  possibile utilizzare invece `with` per esprimere constraints al di fuori delle parentesi angolari.

  ```
  template<typename T>
      with (is_integral<T>)
  struct Something
  {
      T x;
  };
  ```

- Si preferisce utilizzare direttamente il concept nella parameter list, quindi l'esempio precedente sarebbe
  da evitare in favore del seguente:

  ```
  template<IntegralType T>
  struct Something
  {
      T x;
  };
  ```

- Per i parametri di tipo vincolati da un concept, preferire una template parameter list esplicita con il
  nome del parametro anziché la forma abbreviata con `auto`, anche quando il tipo compare una sola volta.

  ```
  template<SomeDynamicArray Arr>
  cons fn cap(Arr const& arr) noexce -> ssize
  {
      return arr.cap;
  }
  ```

  Preferire quindi `template<SomeDynamicArray Arr>` e `Arr const&` a `SomeDynamicArray auto const&`.

- Utilizzare i nostri traits e concepts prima di introdurne di nuovi.

- Non fare metaprogramming astruso laddove bastano una semplice condizione o fold expression.

- Usare `template for` di C++26 quando rende più leggibile l'espansione a compile time o quando è
  utile per unrolling esplicito, sulle toolchain che supportano la sintassi.

- I trait e concept semplici possono avere template declaration e definizione sulla stessa riga.

- `CX_DEF_CONCEPT` genera il trait per una famiglia di specializzazioni e il relativo concept, che
  riconosce anche le varianti cv/ref. Le liste di parametri e argomenti del template sono tra parentesi.

- `CX_DEF_MEMBER_TYPES(E, S)` dichiara `Elem`, `Size`, `Iter`, `Cter`, `Rter` e `CRter` per
  elementi contigui. `CX_USE_MEMBER_TYPES(x)` ricava `Elem` e `Size` da un'espressione e definisce
  i medesimi alias per gli iteratori. `ElemIn<T>`, `SizeIn<T>` e le corrispondenti utility degli
  iteratori estraggono gli alias da un tipo; `elem_in(x)`, `size_in(x)` e le varianti per gli
  iteratori li estraggono dal tipo di un'espressione, senza valutarla.

- Nelle API generiche usare `ElemIn<T>`, `SizeIn<T>` e le altre utility di estrazione, invece di
  accedere direttamente agli alias con `typename T::Elem` e simili.

- Per `map`, `KeyIn<T>`, `ValIn<T>`, `CKeyIn<T>` e `CValIn<T>` estraggono i tipi di chiave e
  valore, rispettivamente senza e con `const`. Le macro `key_in(x)`, `val_in(x)`, `ckey_in(x)` e
  `cval_in(x)` li ricavano dal tipo di un'espressione senza valutarla. Come per `ElemIn`, i
  qualificatori cv/ref della mappa non modificano i tipi estratti.

- Esempi:

  ```
  template<
      typename AllocatorType,
      typename DestinationElement,
      typename SourceElement,
      typename ElementIndex
  >
  cons fn copy_with_allocator(
      AllocatorType alc, DestinationElement* dst, SourceElement* src, ElementIndex idx
  ) noexce -> AllocError with (
      PassiveType<DestinationElement> && SameAs<Plain<DestinationElement>, Plain<SourceElement>>
  ) {
  }
  ```

## Namespace e moduli

- Libreria interamente header-only. Ci riferiamo alle directory come `mem`, `io`, ecc. con il termine
  moduli, ma al momento non utilizziamo i moduli introdotti in `C++20`.

- Il `namespace cx` è il namespace pubblico. I moduli utilizzano `inline namespace`. Tipi fondamentali,
  traits, concepts e altre utilities particolari vivono direttamente in `cx`.

  ```
  namespace cx {
  inline namespace mem {

  // code...

  }  // namespace mem
  }  // namespace cx
  ```

- Non aggiungere namespace per nascondere dettagli di implementazione.

- Non utilizzare il prefisso `cx_` per le free functions che sono già in `cx`, fanno eccezione `cx_new`,
  `cx_make`, `cx_free` e `cx_delete`.

- Una directory interamente prototipale ha prefisso `__`. Se solo un file è prototipale, applicare il
  prefisso solo ad esso.

- Evitare di definire il contanuto di namespace differenti nel medesimo header.

## Organizzazione degli header

- Estensione `.hh` e uso di include guards.

- Utilizziamo include espliciti delle dipendenze dirette. All'interno della libreria evtiare di utilizzare
  gli header di forwarding. Non fare affidamento sugli include transitivi.

- Vogliamo header coesi, anche se lunghi, e non li frammentiamo per ridurne forzosamente le dimensioni.

- Ogni header va organizzato per dipendenze logiche e semantica dell'API. Di seguito un ordinamento
  indicativo:

  - Include guards e includes.

  - Costanti e dichiarazioni preliminari.

  - Definizioni dei tipi e relativi alias.

  - Traits e concepts relativi ai tipi.

  - Operatori e procedure di controllo degli invarianti.

  - Procedure di creazione, inizializzazione e rilascio delle risorse.

  - Procedure che operano sulle entità rappresentate.

  - Eventuali test locali.

- Se un header contiene più entità differenti, dare priorità alla coesione semantica. Non imporre un
  ordinamento globale per categoria: raggruppare le definizioni e le procedure relative a ciascuna entità
  quando risulta più naturale, seguendo l'ordinamento precedente all'interno di ciascun gruppo logico.

- Gli helper possono stare dove è più naturale in funzione delle effettive dipendenze.

- La chiusura dei namespace e quella della include guard sono adiacenti. Per l'allineamento dei commenti
  si veda la sezione Formattazione generale.

- `base/prelude.hh` segue le convenzioni specifiche della Foundation.

  ```
  /** @file libcx/mem/example.hh **/

  #ifndef CX_MEM_EXAMPLE_HH
  #define CX_MEM_EXAMPLE_HH

  #include "libcx/base/prelude.hh"

  namespace cx {
  inline namespace mem {


  }       // namespace mem
  }       // namespace cx
  #endif  // CX_MEM_EXAMPLE_HH
  ```

## Tipi fondamentali e booleani

- Utilizzare i tipi definiti da libcx, non disseminare il codice di tipi nativi del C++.

- Utilizziamo una nomenclatura simmetrica per gli interi signed e unsigned: `s8`/`u8`, `s16`/`u16`,
  `s32`/`u32`, `s64`/`u64`, `ssize`/`usize` e `sptr`/`uptr`.

  `ssize` e `usize` rappresentano size, indici, length e capacity; `sptr` e `uptr` sono i tipi interi
  destinati alla rappresentazione degli indirizzi.

- Utilizzare `ssize` per size, indici, length e capacity dove appropriato.

  Si utiliza quindi `ssize` in luogo a `size_t`, preferiamo usare la size con segno.

  NON introdurre conversioni signed/unsigned inutili per gestire casi fuori contratto o con probabilità di
  verificarsi molto basse: preferire in tal caso un `cx_assert`.

- `b32` è il tipo booleano di default per argomenti, valori di ritorno, campi e variabili.

  Usare `b8` o `b16` quando la rappresentazione lo richiede o per usi particolari (e.g. SOA).

- `bool` rimane il tipo utilizzato a compile time: propositions, concepts, template parameters booleani,
  ecc. Rimane inoltre necessario laddove lo impongono C++, ABI e API esterne.

- Non bisogna fare cast di ogni espressione logica o di confronto: il fatto che l'espressione
  produca un `bool` nativo non è un problema.

- I tipi primitivi stringa e le relative convenzioni di rappresentazione sono descritti sotto.

  ```
  b32 found = false;
  ssize len = 0;

  template<typename T> proposition is_byte_sized = size_of(T) == 1;
  ```

## Valori speciali `null` e `none`

- Utilizziamo il tipo `ZeroType` per implementare la costante builtin `null` di `cplus`.

  Tale costante consente di generare gli zeri di alcuni tipi ed adattare di conseguenza la conversione.

  Tale costante è una istanze di `ZeroType` e si utilizza principalmente per i puntatori o casi con
  semantica affine.

- Utilizziamo una macro per implementare `none` in `cplus`.

  ```
  #define none {}
  ```

  `none` è una empty braced-init-list che inizializza il tipo previsto dal contesto. Si utilizza in
  inizializzazioni, assegnazioni e ritorni per esprimere l'assenza, inclusi il successo di una
  procedura e l'insieme vuoto. Tutti i tipi di errore devono rappresentare il successo con lo zero.

  ```
  AllocError err = none;
  bit_set<AllocMode> modes = none;
  ```

  Per verificare la presenza o meno di un errore utilizziamo `if (err)` o `if (!err)`, non `err == none`,
  dato che `{}` non è un'espressione.

- Esempi:

  ```
  fn probe(s32 x, mutaptr ptr) noexce -> Res<mutaptr, AllocError>
  {
      if (x == 0) {
          return {null, AllocError_Exhausted};
      }
      return {ptr, none};
  }
  ```

## Casts

- Preferire i cast funzionali `Type(x)` laddove la sintassi lo consente.

- Altrimenti usare `cast(Type, x)`.

- NON usare cast C-style `(Type)x` direttamente ed evitare i named casts di C++ a meno che non si tratti di
  contesti particolari, come nel caso dell'implementazione di `cx::take`.

- Non inserire cast superflui.

- Le definizioni low-level dei traits possono dover esprimere esattamente il cast nativo del quale stanno
  verificando la validità. Questa è un'eccezione tecnica, non una convenzione per le normali procedure.

- Un cast non rende lecito ciò che il linguaggio vieta: rispettare le regole di aliasing, allineamento,
  conversione e lifetime.

  ```
  auto n = ssize(count);
  auto q = byteptr(p);
  auto dst = cast(u16*, ptr);
  ```

## Traits, concepts e tipi passivi

- Utilizzare `proposition` per i trait che rappresentano proposizioni e `concept` per esprimere constraints
  semantici sui tipi.

- Utilizzare i compiler intrinsics laddove esprimono direttamente la proprietà di interesse.

- Comporre i trait di più alto livello a partire dai trait elementari già disponibili. Definire i concept
  a partire dai trait corrispondenti quando appropriato.

- `NoRef<T>` rimuove la reference, `NoCV<T>` rimuove `const` e `volatile` al livello più esterno.
  `Plain<T>` equivale a `NoCV<NoRef<T>>`. `CV<T>` esprime la proprietà `is_cv<T>`.
  `TypeAt<I, Ts...>` seleziona il tipo di indice `I` nel pack, a partire da zero.

- Nella definizione di un concept utilizzare la keyword nativa `requires` per le requires-expression,
  non la macro `with`. `with` rimane riservata alle clausole di vincolo delle dichiarazioni.

  ```
  template<typename T>
  concept EqualityComparable = requires (T const& a, T const& b) {
      { a == b } noexce -> OneOf<bool, b32>;
  };
  ```

- I trait sono preferibilmente unari, salvo quelli che per loro natura operano su più tipi (e.g.
  `is_same`, `is_constructible`). Non renderli variadici per verificare la stessa proprietà su più tipi.

- I concept che esprimono una proprietà di un tipo sono unari. Utilizzare parametri variadici solo quando
  la semantica li richiede, come per gli argomenti di costruzione o per l'appartenenza a un insieme.
  Applicare fold expressions nei punti d'uso quando occorre verificare più tipi. Un concept può essere
  utilizzato anche come espressione booleana a compile time, non soltanto come constraint.

- Non creare un trait/concept per ogni espressione immaginabile. Deve esserci un significato effettivo e
  possibilmente riutilizzabile.

- Formattazione: proposizioni semplici e/o composte da pochi trait semplici rimangono inline.

  Utilizzare forme multilinea con braced initialization in presenza di una o più `requires` expression o, in
  generale, di espressioni complesse, in modo da renderle effettivamente più leggibili.

  Naturalmente, se la definizione è costituita da una singola e semplice require expression, allora può
  rimanere inline.

- `PassiveType` indica la proprietà di essere value-initializable, trivially copyable e trivially
  destructible. Non richiede necessariamente un trivial default constructor. Eventuali default member
  initializers non sono di per sé incompatibili con questa proprietà.

- Distinguere le proprietà tecniche espresse da `PassiveType` dalle convenzioni di `cplus` relative alla
  rappresentazione dei tipi. Non tutte le nostre convenzioni devono necessariamente essere espresse mediante
  un constraint.

- Utilizzare tipi passivi nei container e nelle normali strutture dati. Le proprietà aggiuntive richieste da
  una particolare operazione (e.g. implicit lifetime, assignability, standard layout) vanno espresse
  separatamente quando necessarie.

- Le API di `cplus` sono progettate per aggregati passivi con campi pubblici e normale semantica
  di copia. Nell'interazione con codice C++ esterno, un tipo può soddisfare `StorageType`
  ed essere trivially copyable anche se il suo copy constructor è eliminato. Non complicare le
  implementazioni per coprire tutte le combinazioni di metodi speciali dei tipi esterni, ad es.
  i tipi move-only. Documentare i limiti delle operazioni interessate.

  ```
  template<typename T> proposition is_triv_copyable = __is_trivially_copyable(T);
  template<typename T> concept TrivCopyable = is_triv_copyable<T>;

  template<typename T> proposition is_passive_type = {
      is_value_initable<T> && is_triv_copyable<T> && is_triv_destructible<T> && !is_ref<T>
  };

  template<typename T> concept PassiveType = is_passive_type<T>;
  ```

## Passaggio degli argomenti

- Passare per valore i tipi piccoli e poco costosi da copiare, per `T const&` gli oggetti di
  dimensioni maggiori che vengono solamente letti.

- Non imponiamo qui una convenzione generale tra `T*` e `T&` per gli oggetti mutabili, ma per la mutazione
  esplicita, il passaggio dell'indirizzo e le operazioni low-level utilizziamo i puntatori quando esprimono
  meglio la semantica, in particolare per raw memory, buffer, nullability, ownership e pointer arithmetic,
  altrimenti utilizzere una reference.

- Preferire le reference ordinarie per riferirsi ad oggetti non-null quando non è richiesta la semantica
  di un puntatore. Non emulare le reference introducendo puntatori con annotazioni di non-nullability.

- Non copiare inutilmente aggregati grandi, non passare per reference i tipi piccoli a priori.

- Nelle operazioni sui container l'aggregato su cui operiamo è normalmente il primo argomento, e viene
  passato come reference.

- In generale, usare la reference nel caso di operazioni che prendono come primo argomento un riferimento ad
  un aggregato sulla quale l'operazione viene implementata (come fosse un metodo), e.g.

  ```
  fn find(S32Array const& arr, s32 x) noexce -> ssize;
  ```

- Altri esempi:

  ```
  fn consume(Allocator alc, ssize size) noexce -> void;
  fn inspect(Buffer const& buf) noexce -> void;
  fn clear_bytes(mutaptr ptr, ssize size) noexce -> void;
  ```

## Struct, rappresentazione e ownership

- Utilizzare aggregati passivi, con rappresentazione pubblica e semplice. Niente costruttori, distruttori,
  metodi copy/move espliciti o allocazioni nascoste, salvo le eccezioni esplicitamente previste dalla
  specifica (si vedano Language Extensions e Operatori e iteratori).

- L'inizializzazione si fa con aggregati o procedure esplicite; la cleanup, quando necessaria, con le
  relative procedure libere. Disaccoppiamo sempre allocazione e inizializzazione.

- Non introdurre default member initializers in strutture che richiedono inizializzazione esplicita. Non
  confondere questa convenzione di rappresentazione con i requisiti del concept `PassiveType`.

- Copiare una struct contenente puntatori copia i puntatori, non i dati puntati. Non esiste ownership
  implicita, deep copy implicita o cleanup ricorsiva implicita.

- Il programmatore è responsabile delle risorse, del lifetime, degli alias e degli invarianti. Documentare
  la rappresentazione quando queste proprietà non sono ovvie.

- Non aggiungere campi di bookkeeping, flag di ownership o altri meccanismi difensivi se non richiesti dalla
  reale rappresentazione del tipo.

  ```
  template<typename E>
  struct slice
  {
      E*     buf;
      ssize  len;
  };

  template<typename E>
  struct array
  {
      E*         buf;
      ssize      len;
      ssize      cap;
      Allocator  alc;
  };

  array<s32> a{};
  // Inizializzazione, allocazione ed eventuale cleanup sono operazioni esplicite.
  ```

## Operatori e iteratori

- In `cplus` non si usano `++` e `--`, né prefissi né postfissi. Usare `+= 1` e `-= 1`
  anche nei cicli `for`. Se l'espressione usa il valore prima o dopo l'aggiornamento,
  separare la modifica dall'uso del valore. Fanno eccezione solo eventuali overload
  di `operator++` e `operator--` strettamente necessari.

- L'overloading degli operatori è un'eccezione da utilizzare con parsimonia. Preferire operatori
  implementati come free functions, es. `operator==`, `operator!=`, `operator<=>`.

- Evitare i `friend` operators e i member functions se non imposti da una necessità tecnica.

- Se un `operator==` restituisce `b32`, fornire esplicitamente anche `operator!=` quando serve:
  la riscrittura automatica di `!=` a partire da `==` in C++ richiede il ritorno di `bool`.

- Sono ammessi `operator[]` e i member functions strettamente necessari agli iteratori (`begin`, `end`). Non
  utilizzare questa eccezione per introdurre normali metodi nelle struct.

- Per array e slice contigui, `begin` e `end` sono free functions e gli iteratori diretti sono puntatori.
  `reverse` restituisce una vista presa in prestito per il range-for inverso. `RevIterator` conserva il
  puntatore un elemento oltre quello corrente e fornisce gli operatori minimi richiesti dal range-for.
  Un range-for calcola i propri estremi all'inizio; usare un ciclo esplicito quando servono l'indice
  originale o una diversa semantica rispetto alle modifiche della collezione.

- Per i member operators definiti dentro la struct, tenere tutta la definizione su una riga se sta entro le
  100 colonne. Le famiglie di overload devono avere formattazione uniforme: se uno richiede più righe, tutti
  i membri della famiglia vanno su più righe.

  Questa eccezione vale anche per le famiglie `begin`/`end` ammesse nello scope della struct, ma non si
  applica alle free functions.

- Esempi:

  ```
  cons fn operator==(Point a, Point b) noexce -> b32
  {
      return a.x == b.x && a.y == b.y;
  }

  cons fn operator!=(Point a, Point b) noexce -> b32
  {
      return !(a == b);
  }
  ```

  Eccezione:

  ```
  template<typename T>
  struct Example
  {
      using Elem = T;
      T* buf;

      cx_inline cons fn operator[](ssize i) noexce -> Elem& { return buf[i]; }
      cx_inline cons fn operator[](ssize i) const noexce -> Elem const& { return buf[i]; }
  };
  ```

## Allocazione, inizializzazione e lifetime

- Gestione esplicita della memoria attraverso la nostra custom allocator API.

  Occorre mantenere perché sia il più possibile fedele a quella di Odin.

  Non introdurre modelli di ownership alternativi.

- Allocazione, byte zeroing, inizializzazione, copia, relocation e deallocazione sono operazioni distinte.

  `AllocMode_Alloc` azzera la memoria. `AllocMode_Resize` conserva il prefisso comune e azzera solo
  la crescita. `AllocMode_AllocNonZeroed` e `AllocMode_ResizeNonZeroed` non richiedono l'azzeramento.
  Evitare doppi passaggi di inizializzazione inutili.

- Una chiamata all'allocator richiede una singola operazione `AllocMode`. Per `AllocMode_QueryFeatures`
  l'allocator scrive le modalità supportate nel `bit_set<AllocMode>` puntato da `old_ptr`.

- Tutte le operazioni fornite dagli allocatori, salvo eccezioni necessarie all'implementazione di altre
  operazioni, lavorano sempre con allineamento, con valore di default.

- Utilizzare le costanti, le utilities di allineamento e le primitive low-level già disponibili in libcx.
  Per la copia di valori passivi utilizzare le primitive di memoria di libcx quando la copia dei byte è
  semanticamente valida.

- Non utilizzare espressioni di `new` e `delete`. L'eventuale supporto a placement new/delete custom rimane
  disabilitato di default e non va utilizzato salvo richiesta esplicita. Non introdurre l'header `<new>`
  della standard library per questo motivo.

- Le operazioni di inizializzazione vengono definite in funzione del modulo, dell'aggregato o dell'entità
  che stiamo modellando. Non prevediamo per ora un'infrastruttura di inizializzazione generica. Eventuali
  primitive di questo tipo verranno introdotte solo in presenza di una necessità concreta.

- Zeroare i byte di un tipo non equivale necessariamente ad inizializzarlo con `T{}`.

  Rispettare gli eventuali default member initializers e la validità della rappresentazione.

- Rispettare le regole di object lifetime di C++, anche se il modello che esponiamo è C-like. La trivial
  copyability non autorizza indiscriminatamente a creare oggetti in storage raw: rispettare le regole di
  implicit lifetime applicabili all'operazione e ai tipi coinvolti. Non si possono eludere con un cast o
  con il fatto che la struct non abbia distruttori custom.

  ```
  struct Defaults
  {
      s32 value = 42;
  };

  Defaults a{};  // value == 42, non un oggetto con tutti i byte a zero.
  ```

## Allocator API e primitive di allocazione

- L'allocator è un handle passivo che associa una procedura ai dati che le servono.

  Non introdurre livelli di dispatch ulteriori senza un'effettiva necessità.

  ```
  struct Allocator
  {
      AllocProc  call;
      mutaptr    data;
  };
  ```

- Distinguere semanticamente le primitive di allocazione, seguendo l'approccio di Odin:

  - `cx_new`: allocazione dello storage per un singolo oggetto tipizzato. In caso di successo si ottiene
    un puntatore al tipo richiesto.

  - `cx_free`: rilascio dello storage tramite puntatore.

  - `cx_make`: allocazione dello storage necessario ad una collezione o ad un altro tipo per cui è
    prevista tale semantica, e inizializzazione della relativa rappresentazione (e.g. `buf`, `len`, `cap`,
    `alc`). In caso di successo si ottiene direttamente un valore del tipo richiesto, non un puntatore
    a tale valore.

  - `cx_delete`: rilascio dello storage sottostante una collezione, una stringa o un altro tipo per cui
    è prevista tale semantica.

- `cx_new` e `cx_make` azzerano la memoria allocata. Usare `cx_new_non_zeroed` e `cx_make_non_zeroed`
  quando non serve. NON si intende la value initialization di C++ degli oggetti o degli elementi.

  Nel caso di `cx_make`, disattivare lo zeroing dello storage non significa lasciare indeterminati i
  metadati della collezione, che vanno inizializzati secondo la semantica del tipo.

- Queste primitive non implicano né l'utilizzo delle espressioni C++ `new` e `delete`, né l'invocazione
  automatica di costruttori e distruttori, né ownership o cleanup ricorsiva implicite.

- Il rilascio dello storage deve avvenire attraverso l'allocator che lo ha allocato.

- `mem_free` e `mem_free_size` sono operazioni distinte (unsized/sized). Nel secondo caso la size è
  l'extent effettivamente allocato, non necessariamente la length logica del container.

- Non nascondere le limitazioni dei singoli allocator. Le operazioni di temporary memory e il relativo
  rollback sono espliciti, come le altre operazioni di allocazione.

- `cx_delete` su storage allocato propaga l'errore del rilascio individuale, incluso
  `AllocError_ModeNotImplemented`, anche per `map` e SOA. Durante una ricostruzione interna,
  invece, un'arena può conservare il vecchio blocco fino al reset. Una ricostruzione SOA con
  allocazione separata verifica prima tramite `QueryFeatures` la disponibilità di `Free` o
  `FreeAll`. Il fallback generico di `mem_resize` richiede `Free`.

## Container e stringhe

- Rappresentazioni semplici, passive, il più possibile aderenti a Odin. Free functions per le
  operazioni, niente allocazioni o invalidazioni nascoste dietro a metodi.

- Distinguere creazione, gestione della capacity, gestione della length, rilascio dello storage.
  - `reserve`: modifica la capacity, non la length.
  - `resize`: modifica la length, con la semantica di inizializzazione prevista dal tipo.
  - `shrink`: riduce la capacity dove supportato, senza modificare la length.

- Conservare i valori già presenti e una rappresentazione valida in caso di fallimento
  recuperabile della riallocazione.

- Utilizzare `_rep_ok` per il controllo degli invarianti, ma utilizzarlo solo ed unicamente sotto assert
  per la fase di progettazione, non come infrastruttura difensiva in release.

- `string`, `string16`, `cstring`, `cstring16` sono trattati come tipi primitivi, quindi minuscoli. Le
  stringhe con length esplicita sono rappresentazioni pointer + length, senza capacity, ownership,
  terminatore obbligatorio o SSO. I tipi C-string seguono la propria semantica di stringhe terminate.

- Una slice/stringa presa in prestito non implica alcuna allocazione, e la copia della sua
  rappresentazione non implica la copia dei dati.

- Non ridurre automaticamente la capacity di una stringa prodotta da un builder solo perché il risultato
  finale è rappresentato da un puntatore e una length. Rispettare il contratto di rilascio della memoria e
  l'extent realmente allocato (seguire quindi l'approccio di Odin, come sempre).

- Esempio di rappresentazione.

  ```
  struct string
  {
      u8 const*  buf;
      ssize      len;
  };
  ```

### Tuple e Structure of Arrays

- `tuple<Ts...>` è un aggregato piatto da 0 a 32 elementi, con campi `e00`…`e31`, in ordine.
  `TupElemIn<I, T>` estrae il tipo dichiarato del campo, incluse reference e dimensioni degli array.
  `TupNoCV<T>` applica `NoCV` a ciascun campo, preservando reference e qualificatori dei tipi puntati.
  Entrambi ignorano i qualificatori e le reference della tuple stessa.

- `get<I>(t)` su una tuple lvalue restituisce una reference al campo, rispettando la constness.
  Su una tuple rvalue restituisce un valore: per i campi dichiarati per valore usa il move se
  disponibile, altrimenti copia. Per i campi `T&` o `T&&` copia sempre l'oggetto referenziato,
  che deve quindi essere copiabile. Per estrarre un array nativo da un temporaneo usare gli
  structured binding, evitando il decadimento a un puntatore non più valido.

- Una SOA ha da 1 a 32 colonne tipizzate, con length comune. Ogni tipo indicato è una colonna,
  anche quando è a sua volta un aggregato. `ElemIn<S>` è la `tuple` dei tipi delle colonne.
  - `soa<Ts...>`: una sola allocazione, una `tuple` di puntatori, `len`, `cap` e `alc`.
  - `soa_static<N, Ts...>`: esattamente `N` righe, anche zero. Gli array sono interni, senza
    puntatori alla propria rappresentazione. La copia dell'aggregato copia i dati.
  - `soa_slice<Ts...>`: una `tuple` di puntatori e `len`. Una vista `const` conserva la mutabilità
    di ciascuna colonna, mentre da un contenitore `const` si ottengono colonne di elementi `const`.

- `column<I>(s)` restituisce una normale `slice`. `soa_zip` prende in prestito le colonne fino alla
  length minima; `soa_unzip` restituisce una `tuple` di slice della stessa length. `row` raccoglie
  una copia dei valori, `set_row` li scrive, `row_ptrs` e il range-for espongono i puntatori ai campi.
  Non esiste un indirizzo contiguo dell'intera riga.

- `row` restituisce `TupNoCV<ElemIn<S>>`. Per `row` e le varianti di `pop` richiediamo che la
  tuple della riga sia copiabile da `const&`, anche quando contiene array nativi. Le varianti
  `_safe` devono poter produrre la riga vuota con `{}`. `copy`, le conversioni AoS ↔ SOA e gli
  spostamenti di colonne lavorano direttamente sullo storage e non richiedono la costruzione
  di una riga. Restano quindi utilizzabili anche con campi esterni privi di copy constructor.

  ```
  soa_static<128, f32, f32, u32> particles{};
  set_row(particles, 0, {1.0f, 2.0f, 42});
  auto [xs, ys, ids] = soa_unzip(particles);
  for (auto [x, y] : soa_zip(xs, ys)) {
      *x += *y;
  }
  ```

- Il layout mantiene l'ordine dei campi. La dinamica e le slice allocate allineano ogni colonna al
  massimo allineamento dei campi, la statica all'allineamento del singolo campo. Come in Odin, per
  ridurre i conflitti L1, le colonne distanti circa un multiplo di 4096 byte possono essere spostate
  a slot di 128 byte, entro `min(size_colonna, 4096)` byte di padding aggiuntivo per colonna.
  Una modifica della capacity può invalidare tutti i puntatori e le viste, anche a parità di base
  o di dimensione complessiva dello storage.

- `reserve` conserva le colonne fino alla vecchia capacity e azzera solo i nuovi slot.
  `resize` azzera le righe appena esposte. Le varianti `_non_zeroed` omettono l'azzeramento.
  `clear` si limita ad azzerare la length. `shrink` conserva le righe vive, senza troncamento;
  restituisce `false, none` se la capacity richiesta è inferiore alla length o non riduce la capacity.
  Un valore negativo richiede la riduzione alla length corrente.

- `append` e `inject_at` accettano una sorgente esterna o una sottovista coerente delle righe vive
  della destinazione: stesse colonne nello stesso ordine e stesso intervallo. Questo vale anche con
  riallocazione e quando la sorgente attraversa il punto di inserimento. Se la crescita fallisce,
  `append` multiplo utilizza gli slot disponibili e restituisce conteggio ed errore; `inject_at` lascia
  intatta la collezione. L'append di una vista SOA, come in Odin, non azzera la capacità residua.

- `copy` tra SOA ammette overlap tra colonne corrispondenti. Ogni colonna scritta dev'essere disgiunta
  dalle altre destinazioni e dalle sorgenti non corrispondenti. Le colonne in sola lettura possono
  coincidere. Le conversioni `copy` con slice di `tuple` o `array_static` richiedono storage disgiunto.
  Per buffer interleaved di campioni omogenei, `interleave` e `deinterleave` restituiscono il numero
  di frame completi trasferiti.

- Una `soa_slice` può anche essere allocata esplicitamente con `cx_make`. In questo caso `cx_delete`
  richiede l'intera vista originale e lo stesso allocator. Non rilasciare sottoviste, viste ottenute
  da contenitori o zip di colonne indipendenti.

## Error handling

- NON utilizziamo un tipo `ErrorCode` globale nei nuovi moduli. Ogni dominio definisce il proprio
  tipo di errore con un enum nativo.

  ```
  enum AllocError : u8
  {
      AllocError_None                = 0,
      AllocError_Exhausted           = 1,
      AllocError_InvalidPointer      = 2,
      AllocError_InvalidArgument     = 3,
      AllocError_ModeNotImplemented  = 4,
  };
  ```

- La numerazione degli errori è indipendente per ogni dominio. Non riservare intervalli numerici globali
  ai diversi domini. Lo zero rappresenta sempre il successo, espresso mediante `none` quando si vuole
  restituire l'assenza di errore.

- Quando un'API deve propagare un errore proveniente da un altro dominio, tradurlo esplicitamente in un
  errore semanticamente appropriato del proprio dominio. Non reinterpretare semplicemente il codice
  numerico, poiché lo stesso numero può avere significati diversi.

- Quando occorre conservare l'identità di errori appartenenti a domini diversi, è possibile utilizzare
  una tagged union. Non introdurre un sistema generico di composizione degli errori in assenza di una
  necessità concreta.

- `Res` è un alias di `tuple`, definito insieme a quest'ultima in `base/tuple.hh`, per esprimere più valori
  di ritorno, non una struct dedicata all'error handling.

  ```
  template<typename... Ts>
  using Res = tuple<Ts...>;
  ```

- Distinguere gli errori del programmatore dai fallimenti recuperabili e dalle operazioni per cui un
  risultato parziale costituisce comunque un valore utile.

- Restituire uno status o un `Res` quando il chiamante puo' prendere una decisione sulla base dell'errore.
  Non propagare error codes inutilmente attraverso ogni livello dell'API.

- Non ignorare un fallimento solo perché è raro, nè fare automaticamente panic per un normale fallimento di
  allocazione. In generale la decisione spetta al chiamante.

- Rendere osservabili i fallimenti di allocazione al confine dell'allocator; le API di livello superiore
  possono avere una semantica di partial result quando è appropriato.

- Preferire `or_return`, `or_else`, `or_continue`, `or_break`, `or_goto` alle sequenze ripetitive di `if
  (err)` quando applicabili. Non inventare framework di error handling alternativi. Branch normali rimangono
  validi quando l'operazione lo richiede.

- Le macro `or_*` operano implicitamente sulla variabile `err`, che deve essere visibile nello scope in
  cui vengono utilizzate e contenere l'errore da verificare. In caso di structured binding, il valore di
  errore deve quindi essere chiamato `err`.

  Per la formattazione e gli esempi si veda la sezione Parentesi graffe e control flow.

- In caso di errore preservare invarianti, ownership e progress secondo la semantica della procedura. Non
  nascondere errori che possono portare a perdita o corruzione dei dati.

- In generale `or_else` viene quindi utilizzato per la gestione esplicita dell'errore, ma nulla vieta di
  utilizzare anche pattern in cui si setta un jump a del codice di cleanup. Non ripudiamo i jump ma se li
  utilizziamo lo facciamo in maniera ben studiata e disegnata, minimale ed efficace. Siamo convinti che
  talvolta possa essere la soluzione migliore per l'ergonomia del codice.

## Safety, performance e programmazione a contratto

- Investiamo di responsabilità il programmatore. NON VOGLIAMO FARE DEFENSIVE PROGRAMMING, vogliamo fare
  programmazione a contratto.

- Non vogliamo sacrificare semplicità, leggibilità e performance delle implementazioni per supportare
  situazioni che, da contratto, non devono verificarsi.

- Ove possibile sfruttiamo il type system e i meccanismi a compile time di cui disponiamo per esprimere
  e garantire determinate proprietà.

- Per le condizioni verificabili solo a runtime utilizziamo, laddove appropriato, assertions disattivabili
  in release. Il contratto rimane naturalmente valido anche quando tali assertions sono disabilitate.

- Non confondere la programmazione difensiva con la corretta gestione degli errori. Un fallimento che può
  verificarsi nonostante il rispetto del contratto non costituisce necessariamente un errore del
  programmatore. Non trasformiamo ogni possibile violazione del contratto in un errore recuperabile.

- Valutiamo i trade-off tra safety e performance in funzione della natura delle operazioni che stiamo
  implementando, senza introdurre indiscriminatamente controlli a runtime o, viceversa, eliminarli solo
  per motivi prestazionali.

- Utilizzare constraints statici (traits, concepts, `with`, `static_assert`) per le condizioni verificabili
  a compile time. Per le precondizioni runtime utilizzare `@req` per la documentazione e, laddove
  verificabili localmente, `cx_assert` per l'implementazione del check. La violazione di una precondizione
  deve fallire catastroficamente quando il relativo check è abilitato, non costituire un normale errore
  recuperabile. Il rispetto del contratto è responsabilità del chiamante anche in release.

- Non duplicare a runtime mediante check o assertions le condizioni già garantite dai constraint statici.

- Le procedure di inizializzazione che non possono fallire in modo recuperabile possono restituire `void`,
  con `cx_assert` sulle precondizioni verificabili localmente.

- `cx_assert` è una soft assertion, disattivabile in release. Serve per verificare durante lo sviluppo
  precondizioni, invarianti e assunzioni interne.

- Non ripetere come branch difensivo una condizione già garantita dal contratto. Esplicitare range e
  condizioni di rappresentabilità quando necessarie.

- Alcune tipologie di errori, come gli overflow, sono da considerare in funzione della natura e del
  contratto della procedura che stiamo implementando.

  Ad esempio, nel calcolare il numero di byte da allocare a partire dal numero di elementi e dalla loro
  size, non ha senso introdurre sistematicamente un `if` per gestire un eventuale overflow. Su una
  piattaforma a 64 bit una richiesta di allocazione di dimensioni superiori a quelle rappresentabili
  da `ssize` non ha alcun senso pratico. Possiamo quindi imporre la rappresentabilità della size come
  precondizione e verificarla mediante soft assert, anziché introdurre un branch difensivo in release.

  ```
  cx_assert(count >= 0 && count <= SSIZE_MAX / size_of(E));
  ssize size = count * size_of(E);
  ```

  Nell'esempio `SSIZE_MAX` indica il massimo valore rappresentabile da `ssize`. La precondizione è che
  `count` sia non negativo e che il prodotto tra `count` e `size_of(E)` sia rappresentabile da `ssize`.
  Spetta al chiamante garantirla, anche quando `count` deriva da dati esterni da validare. L'eventuale
  fallimento dell'allocazione per una richiesta valida da contratto va invece gestito come tale.

  Non vogliamo introdurre checked arithmetic ovunque solo perché esiste una possibilità teorica di
  overflow. La rarità di un evento non basta però a renderlo una violazione del contratto. Non utilizzare
  le assertions per nascondere fallimenti runtime che possono verificarsi nonostante il rispetto del
  contratto e che sarebbe utile gestire.

  Nel verificare la rappresentabilità del risultato di un'operazione occorre prestare attenzione a non
  incorrere in undefined behavior durante la verifica stessa. In particolare, verificare le condizioni
  necessarie PRIMA di eseguire un'operazione che potrebbe produrre signed overflow.

- `cx_assert_hard` e `cx_panic` rimangono attivi in release, per condizioni fatal che devono rimanere
  osservabili. Non sono un sostituto dell'error handling.

- Le assertion fallite e `cx_panic` condividono il reporter `assert_failure_proc`, configurabile per thread.
  Riceve `SourceLoc`, il tipo di errore, l'espressione e il messaggio. Se nullo, viene usato il reporter
  di default, che scrive su stderr con l'API nativa, senza dipendere da allocator, context, `io` o `fmt`.
  Dopo il ritorno del reporter, il percorso comune termina con `cx_unreachable()`, senza usare `abort`.
  Anche se il reporter non riesce a scrivere, il trap resta obbligatorio.

- `cx_unreachable()` è una funzione che esegue un trap terminale. `cx_debug_trap()` è invece un breakpoint
  per il debugger e non garantisce da solo la terminazione.

- `cx_debug` è una facility di debug disattivabile in release.

- `cx_assume` è uno strumento di ottimizzazione, non un check. Usarlo solo per condizioni realmente
  garantite ogni volta che l'esecuzione raggiunge l'assunzione. Una assunzione falsa può portare a
  undefined behavior.

- Non aggiungere boilerplate o controlli che servono solamente a supportare input al di fuori del contratto.
  Una assertion interna non crea automaticamente una precondizione del chiamante.

  ```
  /**
      Returns the element at `i`.
      @req
      - `i` is in the range [0, `s.len`).
      - `s` refers to accessible storage.
  **/
  template<typename E>
  cons fn at(slice<E> s, ssize i) noexce -> E&
  {
      cx_assert(i >= 0 && i < s.len);
      return s.buf[i];
  }
  ```

- Nota: in particolare, il precedente esempio probabilmente verrà rimpiazzato da un meccanismo
  specializzato per il bound checking (tipo `#if CX_BOUND_CHECK_ENABLED`, una cosa del genere), ma l'esempio
  vuol rendere l'idea.

## Documentazione delle procedure

- Documentare le procedure con blocchi compatti Doxygen-like `/** ... **/`, quattro spazi
  di indentazione per il contenuto, senza asterisco a inizio di ogni riga.

- Lingua inglese.

- Descrizione breve all'inizio. Utilizzare backtick per identificatori, argomenti ed espressioni. Ogni tag
  contiene una lista compatta con `-`, senza righe vuote inutili.

- `@par`: template parameters.

- `@arg`: argomenti della procedura.

- `@req`: esclusivamente precondizioni RUNTIME che il chiamante deve garantire.

- `@ret`: valore di ritorno e fallimenti recuperabili significativi.

- `@inf`: ulteriori informazioni utili, ad es. invalidazioni, semantica di ownership, costi o limitazioni
  che non si evincono facilmente dalla signature.

- Omettere sezioni inutili o vuote, `@ret` per funzioni `void`, informazioni ovvie e ripetizioni. Una
  procedura banale puo' avere anche solo una descrizione su una riga.

- Generalmente terminare gli elementi delle liste con il punto.

  ```
  /**
      Copies `size` bytes from `src` to `dst`.
      @arg
      - `dst`: the destination buffer.
      - `src`: the source buffer.
      - `size`: the number of bytes to copy.
      @req
      - `size` is non-negative.
      - Both ranges refer to accessible storage of at least `size` bytes.
      - The ranges do not overlap.
  **/
  fn mem_copy_no_over(mutaptr dst, readptr src, ssize size) noexce -> void
  {
  }
  ```

## Semantica di `@req` e `@ret`

- `@req` NON è una lista di tutto ciò che l'implementazione verifica, è il contratto del chiamante, che
  rimane valido anche con le soft assertions disattivate.

- Non documentare qui constraints statici, concept, trait, condizioni di `static_assert` o fatti già
  garantiti dal type system.

- Non documentare qui condizioni che la funzione verifica e gestisce restituendo un errore recuperabile, nè
  condizioni particolari gestite tramite `cx_assert_hard`.

- Documentare le precondizioni del chiamante controllate con `cx_assert`, ma anche quelle non verificabili
  localmente (ad es. accessibilità dello storage o ownership).

- `cx_assert` e `@req` devono esprimere lo stesso contratto quando l'assertion controlla una precondizione.
  Non trasformare assertion su invarianti interni o postcondizioni in `@req`.

- `@ret` descrive i risultati utili, il significato degli errori e dei risultati parziali, come distinguerli
  da quelli completi quando possibile. Non elencare meccanicamente ogni errore ovvio.

- Non duplicare la stessa informazione in `@req`, `@ret` e descrizione.

  ```
  /**
      Allocates storage through `alc`.
      @req
      - `align` is a positive power of two.
      @ret
      - `ptr, none` if allocation succeeds.
      - `null, err` if allocation fails.
  **/
  fn example_alloc(Allocator alc, ssize size, ssize align) noexce -> Res<mutaptr, AllocError>
  {
      cx_assert(align > 0 && (align & (align - 1)) == 0);
      return mem_alloc(alc, size, align);
  }
  ```

## Documentazione delle struct

- Stesso formato compatto delle procedure, ma tag relativi alla rappresentazione del tipo.

- `@par`: template parameters.

- `@rep`: membri e loro significato.

- `@inv`: invarianti significativi della rappresentazione.

- `@inf`: ulteriori informazioni, ad es. ownership e layout.

- Non utilizzare `@arg`, `@req`, `@ret` o `@ope` nella documentazione delle struct. Documentare le singole
  operazioni presso le rispettive free functions, non mediante un elenco di operazioni della struct.

- Una struct semplice puo' avere solo la descrizione iniziale e `@rep` Evitare documentazione ridondante.

  ```
  /**
      A non-owning view of contiguous elements.
      @par
      - `T`: the element type.
      @rep
      - `buf`: the element storage.
      - `len`: the number of elements.
      @inv
      - `len` is non-negative.
      - Non-empty storage is accessible and aligned for `T`.
      @inf
      - Copying the slice does not copy its elements.
  **/
  template<typename T>
  struct slice
  {
      T*     buf;
      ssize  len;
  };
  ```

## Commenti e annotazioni

- Commenti normali con `//`, concisi e preferibilmente sopra il codice a cui si riferiscono.

- Due spazi esatti prima di un trailing comment inline. Usarlo solo se aggiunge un'informazione utile. Deve
  essere molto breve e privo di punteggiatura

- Non commentare ciò che il codice rende già evidente. Commentare assunzioni, motivazioni, comportamenti
  non ovvi; non usare un commento al posto di un nome significativo.

- Per introdurre e/o separare le diverse sezioni di codice utilizzare semplici commenti `//`, con righe
  vuote sopra e sotto. Niente separatori decorativi di trattini, uguali, ecc.

- Niente commenti in coda a direttive condizionali del preprocessore (`#if`, `#ifdef`, `#ifndef`, `#elif`,
  `#else`, `#endif`), ad eccezione dell'`#endif` della include guard. Eventuali commenti di sezione
  rimangono su una riga a parte.

- Utilizzare i tag `TODO:(manu)`, `FIX:(manu)`, `NOTE:(manu)`, `XXX:(manu)` quando c'è qualcosa di
  significativo da segnalare. Il colon segue immediatamente il tag per mantenere il riconoscimento da nvim.
  Posizionare tali annotazioni preferibilmente sopra il codice a cui si riferiscono.

- Per i fix che vogliamo rimandare si può utilizzare il solo `// FIX:(manu)` se è evidente cosa ci sia da
  sistemare. Non serve aggiungere una spiegazione ridondante.

- Esempi:

  ```
  ssize extent = size + padding;  // includes alignment padding

  // Testing

  #if CX_TEST_ARRAY
  #endif
  ```

## Struttura dei test

- Per la politica di testing e la gestione delle incompatibilità durante il refactor, riferirsi ad
  `AGENTS.md`.

- Niente switch globale `CX_TEST`. Utilizzare flag specifici `CX_TEST_<CONTEXT>` per le strutture che ne
  hanno bisogno, abilitati via compiler flags, non definiti dagli header.

- Un semplice eseguibile per modulo, ad es. `test/test_soa.cc`, utilizzando i meccanismi `CX_TEST_DEFINE`,
  `CX_TEST_CASE` e `CX_TEST_RUN` della nostra infrastruttura.

- I test locali verificano i comportamenti di base e le API dal punto di vista del chiamante; i test più
  ampi rimangono in `./test`.
