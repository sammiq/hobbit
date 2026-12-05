# *Inglish* portable adventure engine

A portable C version of the *Inglish* adventure game engine, as used in
Melbourne House's adventure games *The Hobbit* (version 1.1) and
*The Fellowship of the Ring* (parts 1 and 2, version 1.0),
*The Shadows of Mordor* and *The Crack of Doom*, as it ran on the Macintosh.
It runs each game's own data unchanged: the bytecode,
text and tables are interpreted exactly as the Mac program does.
It has two front ends: a plain console, and an SDL3 window with
the room pictures displayed at the top.

**No game data is included.** This repository holds only the engine and tools.
To play you need your own copy of the Mac game, as a disk image; the tools turn it
into the files the engine reads. Optionally, the room pictures of other versions of
the game (C64, BBC Micro, MSX, PC) can be shown instead of the Mac's, again made
from your own copies of those disks.

## *The Hobbit* History

*The Hobbit* was initially developed by Australian software house Beam Software,
and published by Melbourne House, for the Sinclair ZX Spectrum in 1982.

The *Inglish* text parser was praised on release for its advanced vocabulary
handling (for the time) which allowed for input to be written in a more intuitive fashion,
allowing the player to more easily interact with the game world.

It was subsequently ported to the Commodore 64 (both tape and disk versions), IBM PC,
Apple II, BBC Micro and Oric in 1983, and then the MSX, Amstrad CPC, and Apple Mac later.

The Mac version was the last version published and is unique in that it runs byte-code
interpreted scripts rather than the game being hard-coded. The tape versions have much
more primitive graphics than disk versions, probably due to space and load times.

*The Fellowship of the Ring* followed in 1985 as the start of a trilogy of
*The Lord of the Rings* game adaptations, with the sequels *The Shadows of Mordor*
released in 1987 and *The Crack of Doom* in 1989. Due to declining demand for
ZX Spectrum games, the last game was not released on the Spectrum.

There is another *Inglish* game, Sherlock, but that was only ever on the Spectrum and
the Commodore 64, so this engine cannot support it.

## What you need

- A C99 compiler and `make`.
- For the window version: SDL3 (3.4 or later) and SDL3_ttf, with their development
  files (e.g. Fedora `SDL3-devel SDL3_ttf-devel`, Debian/Ubuntu `libsdl3-dev
  libsdl3-ttf-dev`), and `pkg-config`.
- Python 3 for the tools. `extract_mac.py` needs nothing else; the picture tools
  need Pillow (`pip install pillow`).
- Your Mac disk image: *The Hobbit* 1.1, *The Fellowship of the Ring* 1.0 (both
  parts are on one disk), *The Shadows of Mordor* or *The Crack of Doom*. The 800K floppy as a raw HFS volume, or a DiskCopy 4.2 image.

## Getting started

    python3 tools/extract_mac.py YOUR_MAC_DISK.dsk data   # makes data/hobbit, or
                                                         # data/fellowship1 and data/fellowship2,
                                                         # or data/shadows, data/crack
    make                                                 # builds src/hobbit and src/hobbit-sdl
    src/hobbit-sdl                                       # or src/hobbit for the console
    src/hobbit-sdl fellowship1                           # a particular game

`extract_mac.py` finds the games on the disk and writes, for each, a folder with
`game.data` (the application's data fork: database, title screen, pictures) and
`CODE_1.bin`, `CODE_2.bin`, `CODE_256.bin`, `CODE_257.bin` (code resources the
engine takes its built-in messages and start-up values from). The programs look for
`data/` in the current directory or one level up. The last argument picks the game:
its name (`hobbit`, `fellowship1`, `fellowship2`, `shadows`, `crack`) or the path of its folder. Without
one they play the first of those found. A `data/` folder made by an older
`extract_mac.py` (`Hobbit.data` with no subfolder) still works.

`make hobbit` or `make hobbit-sdl` builds just one; the console version needs only
a C compiler.

## Playing

Both versions:

    -t N     time passes after N seconds without input (default 20, as on the Mac;
             0 waits for ever)
    -s N     random seed (by default from the clock)

Type commands at the `>` prompt, as in the original ("take the rope", "say to
thorin "go east"", `@` repeats the last command). `save` and `restore` ask for a
file name (default `hobbit.sav`, `fellowship1.sav`, `fellowship2.sav`, `shadows.sav`, `crack.sav`).

*The Fellowship of the Ring* starts by asking which hobbits you play: type their
names with "and" or commas between them ("frodo and sam", "frodo, sam, pippin";
"frodo sam" gives just Frodo). "become sam" switches between them. At the end
of part 1 the game offers to save the ending (default `fellowship.end`). Part 2
offers to load it when it starts, so the hobbits and what they carry go on from
part 1.

*The Shadows of Mordor* asks which characters you play ("frodo", "sam" or "frodo
and sam") and tells the story in the third person. "become sam" switches
character. The Mac lists the characters in a Become menu. In the console the
prompt names your character (`Frodo> `), and the characters are listed when the
game starts or the list changes. In the window they appear in a strip under the
picture, with yours highlighted; F5, F6 and so on, or a click, switches to
another. *The Crack of Doom* is played as Sam.

**Console** (`src/hobbit`): text on stdin/stdout. Each room picture the Mac would
show is saved as `pictures/roomNN.png` in its own colours and as `roomNN-mac.png` (the
Mac's black-and-white version); `-p DIR` picks another folder, `-n` turns it off.
*The Hobbit*'s pictures are Spectrum-style (240×128), as are *Shadows*' (176×136), and
*Fellowship*'s are C64 multicolour screens (192×160), shown in the C64's colours.
*The Crack of Doom*'s are the Mac's own black-and-white bitmaps (352×304), saved
only as `roomNN-mac.png`; in the window, F2's colour set shows them too.

**Window** (`src/hobbit-sdl`): the room picture at the top, the text below.

| key | |
|---|---|
| Return, Backspace, Escape | enter, edit, clear the line |
| Up / Down | earlier commands |
| Page Up / Page Down, mouse wheel | scroll back |
| F2 | next picture set (see below) |
| F3 | light text on dark / dark on light |
| F5, F6, ... | *Shadows*: become that character (as clicking its name) |

    --pictures DIR   room pictures from DIR (see below); may be given more than once
    --set N          start with the N-th picture set
    --dark           start with light text on dark
    --font F.ttf     another monospace font;  --size N  its size in points (16)

Text is drawn in Liberation Mono (in `src/fonts`, SIL Open Font Licence), or SDL's
built-in font if no font is found.

## Pictures from other versions of *The Hobbit*

The engine numbers its pictures by room. These tools decode the other versions'
pictures from your own disk images into a folder of `roomNN.png` with the same
numbering (and the title screen as `title.png`), exactly as each game draws them:

| version | your disk image(s) | command |
|---|---|---|
| Commodore 64 (disk) | both disks, `.D64` | `python3 tools/c64pic.py DISK_A.D64 DISK_B.D64 pictures-c64` |
| BBC Micro (DFS) | the picture disk, `.ssd` | `python3 tools/bbcpic.py PICTURE_DISK.ssd pictures-bbc [C64_DISK_B.D64]` |
| BBC Micro title | the game disk, `.ssd` | `python3 tools/bbcpic.py --title GAME_DISK.ssd pictures-bbc/title.png` |
| MSX (disk) | the 720K disk, `.dsk` | `python3 tools/msxpic.py DISK.dsk pictures-msx` |
| PC (booter) | `HOBBIT.DAT`, the 360K disk | `python3 tools/dospic.py HOBBIT.DAT pictures-dos` |

Then, for example:

    src/hobbit-sdl --pictures pictures-c64 --pictures pictures-dos

F2 cycles through the folders given, the Mac's pictures as it showed them
(black and white), and the Mac's pictures in colour. Without `--pictures` the
window starts with the Mac's black and white pictures. Any size of picture works: a plain
border is cut off and each is fitted to the size the Mac's is shown at. A room a
folder has no picture for (the MSX has 22) shows the Mac's.

Notes on the versions:

- The C64, BBC and PC pictures are the same drawings as the Mac's, made of lines
  and fills; the C64 and BBC colour them in 8×8 cells (the colour "bleed"), the PC
  in three dithered colour layers. The MSX has its own simpler drawings for 22
  rooms.
- The BBC's picture data is the C64's. Some copies of the BBC picture disk have
  lost part of the end-scene picture; given a C64 disk B, `bbcpic.py` takes that
  picture from it.
- `c64pic.py ... --no-fills` draws the C64 pictures as line art only.

## Layout

    src/        the engine (C99): game code, console.c and sdl.c front ends, fonts/
    tools/      extract_mac.py, and The Hobbit's picture decoders for other versions
                (c64pic, bbcpic + teletext, msxpic, dospic + hobbitpic)
    docs/       internals.md: how the engine is organised
    data/       made by extract_mac.py from your disk; not part of the repository

## Licence

This repository's code is under the MIT licence (`LICENSE`). The bundled font is
under the SIL Open Font Licence (`src/fonts/`). The game, its text and pictures
belong to their rights holders and are not part of this repository.
