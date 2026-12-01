/* Fuzz the debugger plugin's GDB/MI parser (debugger/src/gdb_mi.c), which parses every line the
 * plugin reads from gdb's stdout. Each input line is one MI record, as in dbm_gdb.c. */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <glib.h>
#include "gdb_mi.h"

static void walk(const struct gdb_mi_record *rec)
{
	if (!rec->first)
		return;
	/* the lookups the plugin does on parsed records */
	gdb_mi_result_var(rec->first, "msg", GDB_MI_VAL_STRING);
	gdb_mi_result_var(rec->first, "bkpt", GDB_MI_VAL_LIST);
	gdb_mi_result_var(rec->first, "frame", GDB_MI_VAL_LIST);
	/* the matches dbm_gdb.c does (name/out pairs) */
	const gchar *id = NULL, *v = NULL;
	gdb_mi_record_matches(rec, '=', "thread-group-started", "pid", &id, NULL);
	gdb_mi_record_matches(rec, '=', "thread-created", "id", &id, NULL);
	gdb_mi_record_matches(rec, '^', "done", "value", &v, NULL);
	gdb_mi_record_matches(rec, '*', "stopped", "reason", &v, "thread-id", &id, NULL);
}

/* KNOWN BUG (mayhem/gdb_mi/known-findings/parse-string-overread): parse_string() treats '\0' as a
 * name character (strchr("-_.", '\0') matches the terminator), so whenever the parser reaches the end
 * of a record where a name or result is expected (a bare "*", a trailing ',', '{' or '[', ...) it
 * reads past the end of the line. Any truncated record hits it, the fuzzer finds it within ~100 execs
 * and it drowns every other path. So each line is followed in its buffer by a stop byte and a second
 * NUL ("...\n\0#\0"): that scan halts on '#' in-bounds, the parser then stops cleanly, and every
 * input is still parsed in full. The line the parser sees is unchanged. */
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	/* one record per line, delivered as dbm_gdb.c gets it from g_io_channel_read_line: a C string
	 * that KEEPS its '\n' terminator (anything after an embedded NUL is invisible to the parser).
	 * gdb newline-terminates every MI record, so an unterminated tail gets one too. */
	const uint8_t *p = data, *end = data + size;
	while (p < end) {
		const uint8_t *nl = memchr(p, '\n', end - p);
		size_t len = nl ? (size_t)(nl - p) : (size_t)(end - p);
		gchar *line = g_malloc(len + 4);
		memcpy(line, p, len);
		memcpy(line + len, "\n\0#\0", 4);
		struct gdb_mi_record *rec = gdb_mi_record_parse(line);
		if (rec) {
			walk(rec);
			gdb_mi_record_free(rec);
		}
		g_free(line);
		p += len + 1;
	}
	return 0;
}
