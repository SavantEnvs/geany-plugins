/* Fuzz the xmlsnippets plugin's tag/attribute scanner and snippet merger, get_completion()
 * (xmlsnippets/src/xmlsnippets.c), built with upstream's own -DTEST editor stubs (test-stubs.c),
 * exactly as upstream's tests.c does.
 * Input: <typed text> NUL <snippet name> NUL <snippet body>. The typed text is what plugin.c
 * passes: at most the last 512 characters before the cursor, ending with the '>' just typed
 * (plugin.c calls get_completion only on SCN_CHARADDED '>'; get_completion asserts it). */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <glib.h>
#include "test-stubs.h"
#include "xmlsnippets.h"

int LLVMFuzzerInitialize(int *argc, char ***argv)
{
	test_stubs_init();
	return 0;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	const uint8_t *z1 = memchr(data, 0, size);
	if (!z1)
		return -1;
	size_t sel_len = z1 - data;
	const uint8_t *rest = z1 + 1;
	size_t rest_len = size - sel_len - 1;
	const uint8_t *z2 = memchr(rest, 0, rest_len);
	if (!z2)
		return -1;
	if (sel_len == 0 || data[sel_len - 1] != '>')
		return -1; /* precondition: called right after '>' was typed */
	if (sel_len > 512) { /* plugin.c grabs at most 512 characters */
		data += sel_len - 512;
		sel_len = 512;
	}
	gchar *sel = g_strndup((const gchar *)data, sel_len);
	gchar *name = g_strndup((const gchar *)rest, z2 - rest);
	gchar *body = g_strndup((const gchar *)z2 + 1, rest_len - (z2 - rest) - 1);
	g_hash_table_insert(completions, name, body);

	CompletionInfo c;
	InputInfo i;
	if (get_completion(NULL, sel, (gint)sel_len, &c, &i))
		g_free(c.completion);

	g_hash_table_remove(completions, name); /* reset per input */
	g_free(name);
	g_free(body);
	g_free(sel);
	return 0;
}
