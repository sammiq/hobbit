# Inside the port

## How it is built

The program's globals are one C struct, `struct game` (`game.h`), reached as
`game->quit`, `game->ctx`, `game->actors[i].main`. Each field's comment gives
the Mac global it replaces (`DAT_000xxxxx`, its address in the Mac program). `game.c`
pairs every field with that address and copies the start-up values from CODE 256,
so nothing is hard-coded.

The database stays as the bytes the game loads from the data fork, in one byte
array `M[]` (`mem.h`). The bytecode, text, object records and heap contexts
are big-endian and refer to each other by 16-bit offsets. Some heap structures
(parse nodes, the text call stack) hold 32-bit pointers. They are read and written with
`records.h`, which names
every record's fields: contexts (`ctx_flag(c)`, `ctx_kind(c)`, `ctx_reg(c, 1)`),
operands (`op_byte`, `op_word`), objects (`obj_location(o)`, `obj_status(o)`),
rooms (`room_flags(r)`, `room_exit(r, i)`), verb and handler records, parse nodes
and tokens. Their flag bits are named too (`ST_DEAD`, `OF_IN_ROOM`, `RF_VISITED`,
`VF1_NO_A`, `NT_SHARED`, `TC_ARTICLE`...). Underneath, the plain byte accessors
`rb`/`rw`/`rl` and `wb`/`ww`/`wl` remain for the heap allocator, text and dictionary
bytes, and the bytecode's own peek/poke opcodes.

| address in `M[]` | contents |
|---|---|
| `0x10000`, `0x17000` | CODE 1 and 2, for their constants (built-in messages, the words the program looks up) |
| `0x15138` | CODE 256 with its relocations: read once by `game_init` (and for the picture dither tables) |
| `0x20000` | the 32000-byte database buffer |
| `0x28000` | work buffers: decoded word, output line, last input line |

Functions have descriptive names. Each definition carries the name it had in the
decompilation in a comment (`addr dict_lookup(addr word)  /* jt_56 */`: `jt_NN` is
jump-table entry NN, `FUN_000xxxxx` / `f_xxxxx` a function at that address).

| file | contents |
|---|---|
| `db.c` | start-up data, RNG, heap allocator, dynamic strings, database loader, save/restore |
| `interp.c` | actor contexts, the turn loop, the bytecode interpreter |
| `actions.c` | the action machinery (matching objects to actions, pre-checks), failure messages, reactions |
| `text.c` | dictionary lookup, word decoding, the token-string printer, word wrap |
| `objects.c` | rooms, the object tree, visibility |
| `parser.c` | line input, tokenizer, parser, compiler from a command to bytecode |
| `pictures.c` | room pictures: index, decoding, the Mac's dithered drawing, a small PNG writer |
| `platform.h` | what a front end provides: text, line input, prompts, pictures |
| `console.c` | the console front end |
| `sdl.c` | the SDL3 front end |
| `game.h`, `game.c` | `struct game`, the global state, and its initial values |
| `records.h` | named fields and flag bits of the data records |
| `main.c` | `CODE1_start`'s main loop, passing the Mac UI's calls to the front end |

## Where it came from

The C was translated from a Ghidra decompilation of the Mac program's 68000 code,
checked against the assembly wherever the decompiler was wrong. Nothing of the
program's data is in the source: the start-up values, messages, dictionary and
bytecode are all read at run time from the files `tools/extract_mac.py` makes
from your own disk.

## Testing

`HTRACE=1 src/hobbit` logs every instruction (actor, address, opcode, operands)
and every compiled command to stderr. Random command sequences (thousands of
turns, built with `-DMEMCHECK` for bounds checks) run without faults.
