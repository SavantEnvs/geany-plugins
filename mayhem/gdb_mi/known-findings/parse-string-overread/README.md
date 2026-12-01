# gdb_mi: heap over-read in `parse_string` (debugger/src/gdb_mi.c:187)

`parse_string()` loops `while (g_ascii_isalnum(**p) || strchr("-_.", **p))`; `strchr` matches the
string terminator, so a scan that starts at (or reaches) `'\0'` runs past the end of the line.
`gdb_mi_record_parse()` reaches it whenever a record ends where a result is expected (after `,`, `{`
or `[`, or right after a bare record type such as `*`): the whitespace skip consumes the trailing `'\n'` and `parse_string` starts at the NUL.
The debugger plugin hits it if gdb writes a truncated MI line, e.g. `^done,`.

Reproduce (unfiltered parser): `printf '^done,\n'` fed to `gdb_mi_record_parse()` -> ASan
heap-buffer-overflow READ of size 1 in `parse_string`. The fuzz harness tolerates this one over-read
(a stop byte after the line terminator keeps that scan in-bounds) so the rest of the parser stays fuzzable; `crash-input` is the line.
