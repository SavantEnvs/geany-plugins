/* Oracle driver: pretty-print the XML on stdin with the default options (PrettyPrinter.c). */
#include <stdio.h>
#include <glib.h>
#include "PrettyPrinter.h"
int main(void)
{
	GString *in = g_string_new(NULL);
	char buf[4096];
	size_t n;
	while ((n = fread(buf, 1, sizeof buf, stdin)) > 0)
		g_string_append_len(in, buf, n);
	PrettyPrintingOptions *o = createDefaultPrettyPrintingOptions();
	char *out = NULL;
	int len = 0;
	int r = processXMLPrettyPrinting(in->str, (int)in->len, &out, &len, o);
	if (r != PRETTY_PRINTING_SUCCESS) {
		fprintf(stderr, "pretty-printing failed: %d\n", r);
		return 1;
	}
	fputs(out, stdout); /* PluginEntry.c uses the NUL-terminated buffer (sci_set_text) */
	(void)len;
	return 0;
}
