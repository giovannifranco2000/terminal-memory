# terminal-memory

Un gioco del Memory (trova le coppie) da giocare nel terminale, scritto in C.

**Versione:** 1.0

## Come si gioca

La griglia è 4×4 e contiene 8 coppie di numeri, tutti inizialmente coperti (`*`).

A ogni turno inserisci due coppie di coordinate, nel formato `x1 y1 x2 y2` (ad esempio `1 1 2 3`).
Sono accettati anche altri separatori, come `(1,1) (2,3)`.

- `x` è la **riga** e `y` è la **colonna**, entrambe da 1 a 4.
- Le due celle scelte vengono scoperte.
- Se i numeri corrispondono, restano scoperti. Altrimenti vengono ricoperti dopo due secondi.
- Vinci quando tutte le coppie sono state trovate.

### Comandi

| Tasto | Azione |
| --- | --- |
| Invio | Conferma le coordinate |
| Backspace | Cancella l'ultimo carattere |
| Frecce su/giù | Scorrono il log |
| Esc | Esce dal gioco |

## Compilazione ed esecuzione

Serve un compilatore C (ad esempio `gcc`).

```sh
gcc memory.c -o memory
./memory
```

Il codice contiene anche un ramo per Windows (compilabile ad esempio con MinGW).

Il terminale deve essere almeno di circa 21×12 caratteri, altrimenti il gioco mostra un avviso e chiede di ridimensionare la finestra.

## Limiti noti

Questa è una prima versione e verrà rivista. Tra le cose previste:

- correzione di un memory leak nel parsing dei comandi
- ripristino corretto del terminale con Ctrl+C
- messaggi per le coordinate non valide
- gestione dell'input durante i timer

## Licenza

Non ancora specificata.
