/* Oracle driver: convert Markdown on stdin with markdown_to_string(); argv[1] = format (0 HTML,
 * 1 LaTeX, 2 groff mm, 3 ODF), argv[2] = extension bitmask. Output on stdout. */
#include <stdio.h>
#include <stdlib.h>
#include <glib.h>
#include "markdown_lib.h"
int main(int argc, char **argv)
{
	GString *in = g_string_new(NULL);
	char buf[4096];
	size_t n;
	while ((n = fread(buf, 1, sizeof buf, stdin)) > 0)
		g_string_append_len(in, buf, n);
	char *out = markdown_to_string(in->str, argc > 2 ? atoi(argv[2]) : 0, argc > 1 ? atoi(argv[1]) : 0);
	fputs(out, stdout);
	g_free(out);
	g_string_free(in, TRUE);
	return 0;
}
