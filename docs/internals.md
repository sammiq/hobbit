# Inside the port

## How it is built

The program's globals are one C struct, `struct game` (`game.h`), reached as
`game->quit`, `game->ctx`, `game->actors[i].main`. Each field's comment gives
the Mac global it replaces (`DAT_000xxxxx`, its address in the Mac *Hobbit*). `game.c`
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
| below `0x16000` (A5) | CODE 256 with its relocations (from `0x15138` in *The Hobbit*): read once by `game_init` (and for the picture dither tables) |
| `0x20000` | the 32000-byte database buffer |
| `0x28000` | work buffers: decoded word, output line, last input line |

Functions have descriptive names. Each definition carries the name it had in the
decompilation in a comment (`addr dict_lookup(addr word)  /* jt_56 */`: `jt_NN` is
jump-table entry NN, `FUN_000xxxxx` / `f_xxxxx` a function at that address).

| file | contents |
|---|---|
| `db.c` | start-up data, RNG, heap allocator, dynamic strings, database loader, save/restore, endings |
| `interp.c` | actor contexts, the turn loop, the bytecode interpreter |
| `actions.c` | the action machinery (matching objects to actions, pre-checks), failure messages, reactions |
| `text.c` | dictionary lookup, word decoding, the token-string printer, word wrap |
| `objects.c` | rooms, the object tree, visibility |
| `parser.c` | line input, tokenizer, parser, compiler from a command to bytecode |
| `pictures.c` | room pictures (both formats): index, decoding, the Mac's dithered drawing, a small PNG writer |
| `platform.h` | what a front end provides: text, line input, prompts, pictures |
| `console.c` | the console front end |
| `sdl.c` | the SDL3 front end |
| `game.h`, `game.c` | `struct game`, the global state, and its initial values; the games (`struct profile`) |
| `records.h` | named fields and flag bits of the data records |
| `main.c` | `CODE1_start`'s main loop, passing the Mac UI's calls to the front end |

## The games

*The Fellowship of the Ring* (parts 1 and 2) is the same program as *The Hobbit*.
Its interpreter is the same, instruction for instruction, and so are its opcodes,
parser, text code and CODE 1 constants. What differs, in `struct profile` (`game.c`):

- **Which game:** `mem_init` recognises it by the sizes of CODE 1 and 2.
- **Globals:** the A5 globals area is a few bytes larger (`globals`), and some
  globals are elsewhere. `gaddr` turns a *Hobbit* address into the game's, by
  ranges found by comparing the A5 references at matching instructions of the
  two programs. The start-up values themselves are the same.
- **Actors:** up to 31 (`MAX_ACTORS`).
- **Pictures:** C64 multicolour character screens instead of Spectrum-style ones
  (`pictures.c`), with their own dither tables (`dither`).
- **Endings:** opcodes 0x162 and 0x163, which do nothing in *The Hobbit*. Part 1's
  ending saves the state of a list of objects, the hobbits and what they carry
  (`ending_write`). Part 2 starts from that file if the player wants (`ending_read`).
  The file begins with the `V_END_SIGNATURE` variable's 5 bytes, and part 2
  checks them against its `V_START_SIGNATURE`.

The start dialog's character buttons are left out: they only type the chosen names
in answer to the game's own question, which the player types instead.

*The Shadows of Mordor* is a later version of the same program (`ENGINE_SHADOWS`,
the `SHADOWS` tests). Its globals are mapped the same way, and its pictures are
Spectrum-style on a 22×17-cell grid (`cells_w`, `cells_h`). The engine changes:

- **Opcodes:** primitives are renumbered. `shadows_primitive` (`interp.c`) turns
  them into the Hobbit's numbers, and the new ones become 0x259–0x260: the Become
  menu, listing every verb, a third-person verb, an object's record, dropping
  queued orders, choosing an action, and reading and clearing a long. set_xlat,
  the two modes, the ending opcodes and set_player are gone.
- **The Become menu:** 0x259 sends the game's text to the menu while it is on.
  The first line becomes the menu's title ("You are Frodo."), and each later line
  an item ("Become Sam."). On the Mac, choosing an item typed its text, without
  the full stop, as a command. `main.c` turns the lines into a `struct characters`
  for the front end (`platform_characters`). Each character keeps the place where
  it first appeared, so its F key stays the same.
- **Variables:** nine, in another order (`shadows_vars`, `db.c`), with a new
  `V_RESTORED`. The restore variable asks for a restore when it is non-zero.
- **Actor 0** is object 0, "You", which reads the commands and orders the
  characters. `subject()` is the player when the actor is 0. A turn (`run_turn_shadows`)
  first runs actor 0 if the player has no order waiting, then the player's actor,
  then the others while the player lives, then actor 1. Contexts of kind 0 are
  queued orders, and freeing a context frees its parents.
- **Text** is in the third person: `print_verb`'s third argument adds the verb's
  suffix ("goes"), `print_name` never says "you", the conditional text code tests
  object 0, and code 0x0B is a one-byte no-op.
- **Failures:** `fail_with` keeps the operands of the context that failed, and
  the explanation uses them.
- **Input:** while the player is a character, the first key is waited for with a
  time-out, and a time-out or an empty line gives no command.
- Smaller changes: `move_to_room` keeps an object's other flags, `can_be_a`,
  `give_order` and `update_visibility` use `subject()`, and a `"` in a verb
  pattern that doesn't match the input is skipped.
- Opcode 0x15D (dropping queued orders) has no `break` in the original and runs on
  into 0x15C; the port does the same.

*The Crack of Doom* is Shadows' program changed a little more and built with
another compiler (`ENGINE_CRACK`, the `CRACK` tests; `SHADOWS` is true for it
too). Because the compiler differs, its globals map (`crack_shift`) comes from
lining up the global references in matching functions of the two decompilations,
not from their instructions. The opcodes are Shadows'. What changed:

- **Database:** block lengths and the actor, code and actor-table counts are
  words (`rd_len`).
- **Pictures:** the Mac's own 1-bit bitmaps, 352×304, compressed with PackBits
  (`draw_mac`), still found through the 6-byte index. There is no colour version.
- **Opcodes:** the four memory arithmetic opcodes also return their result in A
  or B (and the borrow or carry), and the print-message opcode that doesn't set
  `printing` first calls `update_visibility`.
- **Text:** a failed action is always reported with "tries to". Capitals follow
  `. ? !` and opening quotes, but not closing quotes, and in the main window a word
  after "(" or an opening quote has no space before it (`after_open`,
  `in_messages`).
- Smaller changes: `noun_matches` uses `subject()`; the loop in `machinery` never
  starts below its first object; `str_index` finds the last match; and the
  random number step tests the top bit before shifting.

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
