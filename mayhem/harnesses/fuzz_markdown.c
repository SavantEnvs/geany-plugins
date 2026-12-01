/* Fuzz the bundled peg-markdown converter (markdown plugin) through its public entry point
 * markdown_to_string(). Byte 0 picks the extension bitmask, byte 1 the output format; the rest is
 * the Markdown document, NUL-terminated as the plugin passes it (it hands over the editor text). */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <glib.h>
#include "markdown_lib.h"

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	if (size < 2)
		return -1;
	int extensions = data[0] & (EXT_SMART | EXT_NOTES | EXT_FILTER_HTML | EXT_FILTER_STYLES);
	int format = data[1] % 4; /* HTML, LATEX, GROFF_MM, ODF */
	char *text = g_malloc(size - 2 + 1);
	memcpy(text, data + 2, size - 2);
	text[size - 2] = '\0';
	char *out = markdown_to_string(text, extensions, format);
	g_free(out);
	g_free(text);
	return 0;
}
