# IZL 3 for FreeGEOS – new German and English edition

[Deutsch](README.md) · Analysis (German): [docs/ANALYSE.md](docs/ANALYSE.md)

IZL is a small, easy-to-learn scripting language that runs directly under
GEOS: buttons, menu items, input fields and simple graphics in a few lines.
The original **IZL 2.0** was freeware by Feras Information Technologies
(1995); its source code is not available.

This project re-implements IZL, compatible with IZL 2.0 programs, but:

* **Locale-independent.** IZL 2.0 sent every expression to the GEOS parse
  library, which follows the system's number settings. Under a German GEOS
  the decimal separator becomes `,` and the list separator `;`, so `55.223`
  and `left(s, 3)` stop working. IZL 3 has its own expression evaluator:
  source code always uses `.` and `,`.
* **Localized display.** The German edition shows `3,5` and `1.234,50` and
  accepts input such as `1.234,5`; the English edition keeps `3.5`.
  `numbers neutral;` restores the exact IZL 2.0 behaviour.
* Window sized to its content and no status window at start-up.

## FreeGEOS

Copy `freegeos/fertig/izlen.geo` (English, "IZL English") or
`freegeos/fertig/izl.geo` (German) to `WORLD`, start it and use
*File > Open Program…* (Ctrl+O). Program menu items appear in the
*Program* menu.

*File > New Program…* (Ctrl+N) asks for a name, creates `NAME.IZL` with a
small working example in `DOCUMENT\IZL-APPS`, loads it and opens it in the
FreeGEOS **Text Editor**. Edit, save, then choose *File > Restart Program*
(Ctrl+R). IZL programs are text files: DOS text files as written by the Text
Editor and IZL 2.0 (IZL converts umlauts from the DOS code page when
loading), or, since 3.2, UTF-8 files as written by Windows/Linux
editors, with or without a BOM – umlauts come out right either way.
File names must fit the DOS 8.3 scheme (eight characters plus `.IZL`). Build instructions (German): `freegeos/BAUEN.md`.

![English edition](bilder/02-mwst-englisch.png)

## Status

Version 3.7.4 runs on FreeGEOS (tested in DOSBox with the Dec 2026 CI build).
It needs FreeGEOS from July 2025 or later (with `watcomc.geo`); it also runs
with the older `watcomc.geo` from before May 2026, because IZL does its
rounding, square roots, logarithms etc. through the GEOS math library.
New in 3.7.4 (German and English help, F1 and ?; plus the CSV fix from 3.7.3): Bernd's CSV find (thanks to Bernd and to Dirk
Haase for the original program): programs that open a file once
and append line by line (seek_end, a long `&` concatenation,
put) stopped writing to the file after a few attempts. Cause:
concatenation evaluates recursively and kept two 1025-byte
buffers per level on the stack - since the 1024-character text
fields (3.7), a 13-part concatenation overflowed the 16 KB
GEOS stack. All large text buffers now live on the heap. Also,
`put` commits data to disk at once (FileCommit) and sets
`error_code` when not everything was written. New in 3.7.1: main window starts at the upper left with a margin, the file selector starts in DOCUMENT\IZL if present (otherwise DOCUMENT), window size stays stable across show/hide (DEMO.IZL), AI credit line in About. New in 3.7: Bernd's extensive test and his two genuine `.IZT`
files (thank you!) – ORRERY.IZT and MOVE.IZT now run: the original
stores only the symbol number instead of an expression for
`append text, bytearray;` (ORRERY) and sometimes writes fewer
handles into the header than the file uses (MOVE); the loader now
understands both, see `docs/IZT-FORMAT.md`. Plus Bernd's other
points: umlauts from a byte array appear correctly in the text
field, the start window is narrow and no longer visibly shrinks,
a text field now holds **1024 characters** instead of 255, and
there is a **single-line text field with ENTER**: `single_line;`
in the object definition, ENTER triggers the `invokes` function
instead of a line break (example `EINGABE.IZL`).
New in 3.6.1: source restructuring only, behaviour unchanged
(same pattern as Notensatz 2.0.1, thanks to Rainer, Jirka and
Wilfried for the criticism): the user-interface implementation now
lives in its own translation unit `freegeos/izlapp.goc`,
`izlapp.goh` holds only the class declarations (interface), and
cryptic variable names were renamed to readable ones. Token,
resources and the core in `core/` are unchanged.
New in 3.6: three more points from Bernd (Mütze), thank you!
Byte arrays in `.IZT` files are now allowed, reading and writing –
IZL 2 could do that, 3.5 could not, so some programs failed. TXT
files use the standard DOS text format of the time (CP850, CR+LF
line endings) for reading and writing, as IZL 2 and PC/GEOS did:
`put` writes every line break as CR+LF (up to 3.5 it wrote CR
only), and a DOS TXT read line by line and written back is
byte-identical. Valid UTF-8 is only recognised as a reading
tolerance; writing is always DOS format, no Windows ANSI and no
bare CR or LF. The `.IZT` loader is more robust and names what it
cannot handle instead of aborting with a generic message.
New in 3.4: three points from Bernd (Mütze) in the forum, thank you!
The German error message now says "Fehler beim Öffnen von ..." with a
proper Ö. Reading a file line by line (`get f, line;` without a count)
now returns the line including its break, so a text file reader shows
separate lines instead of one glued block (CR+LF, LF only and CR only
all become one paragraph; block reads into a byte array are unchanged,
and umlauts from DOS text files (CP850) are converted correctly).
And `move obj, x, y;` and `position x, y;` now really place the object
at that spot inside its parent (the parent must be large enough, e.g.
`pixel_size` on the frame; menu items have no window position).
New in 3.5: old `.IZT` token files from IZL 2.0 open and run – the
file selector shows them, they are recognised by content, and a
damaged file gives a clear message instead of crashing. The format
was rebuilt from two genuine files (`POKRSLOT.IZT` with its source
and `SOUND.IZT`); both run, the poker machine as a token file too,
with deal, hold, timer and scoring. *File > Save as .IZT* writes a
loaded program as a token file next to the program file, as the
IZL 2.0 developer edition could; the round trip through our own
loader is tested, whether the 1995 original accepts the file is
not. Limits of the old format (names up to 10 characters, at most
122 variables) are reported when saving. Format
details (German): `docs/IZT-FORMAT.md`.
New in 3.3: the pen width `set g, pen_width, n;` now really works:
lines and rectangle/ellipse outlines are drawn as thick as set at the
`draw` statement (1 to 255 pixels), also after the window is redrawn.
Up to 3.2 everything stayed 1 pixel thin because the user interface
did not take over the width – found by Bernd (Mütze) with the IZL
demo, thank you!
New in 3.2: UTF-8 program files (Windows/Linux editors, BOM allowed)
are detected when loading and shown with correct umlauts; DOS text
files from the GEOS Text Editor keep working unchanged. The bundled
test and example programs are now DOS text files (CP850, CR+LF line
endings, 8.3 file names) and show up line by line in the GEOS editor.
New in 3.1: `bytesread` and `error_code` can be assigned as in IZL 2.0
(e.g. `bytesread = 50;` before a read loop), and
`append text, buffer, bytesread;` appends only that many bytes from a
byte array. `invoker`, `invokersub` and `curdir` stay read-only.
The interpreter core (`core/`, plain C89) has all IZL 2.0 statements,
objects and built-in functions and is tested on Linux with a command-line
host. Not yet supported: serial ports and WAV files. A text object shows
at most 255 characters; longer text files are cut off there when
appended.

```sh
make && make test
build/izlhost -en beispiele/mwst.izl
```

Operator precedence and function semantics follow the GEOS parse library
(e.g. `-2^2 = 4`, `MID`/`FIND`/`CHOOSE` count from 0, date number 1 =
1 Jan 1900).

## License

IZL 3 contains no code from the original.
Copyright 2026 Johannes Möller, Apache License 2.0.
