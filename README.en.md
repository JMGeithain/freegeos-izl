# IZL 3 for GeoWorks – new German and English edition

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
* Window sized to its content and no status window at start-up
  (GEOS front end, stage 2).

## Status

Stage 1 is done: the interpreter core (`core/`, plain C89) with all IZL 2.0
statements, objects and built-in functions, plus a command-line host for
testing. All 17 sample programs from the original packages load without
errors. Stage 2 is the GEOS application for GeoWorks 1.x.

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
