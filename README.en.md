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

Version 3.2 runs on FreeGEOS (tested in DOSBox with the Dec 2026 CI build).
It needs FreeGEOS from July 2025 or later (with `watcomc.geo`); it also runs
with the older `watcomc.geo` from before May 2026, because IZL does its
rounding, square roots, logarithms etc. through the GEOS math library.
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
host. Not yet supported: `move`/`position`, serial ports, WAV files, old
`.IZT` token files.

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
