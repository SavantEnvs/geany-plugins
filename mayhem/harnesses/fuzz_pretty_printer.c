/* Fuzz the pretty-printer plugin's XML reformatter (pretty-printer/src/PrettyPrinter.c).
 * Mirrors PluginEntry.c xmlprettyprinter(): the document is first checked with libxml2's
 * xmlParseDoc() and only a parseable document reaches processXMLPrettyPrinting() — that check is
 * the plugin's own precondition ("process the pretty-printing on a valid xml string (no check
 * done !!!)", PrettyPrinter.h). Byte 0/1 flip the boolean options the plugin's config UI exposes. */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <glib.h>
#include <libxml/parser.h>
#include "PrettyPrinter.h"

static void quiet(void *ctx, const char *msg, ...) { (void)ctx; (void)msg; }

int LLVMFuzzerInitialize(int *argc, char ***argv)
{
	xmlSetGenericErrorFunc(NULL, quiet);
	return 0;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	if (size < 2)
		return -1;
	unsigned o = data[0] | (data[1] << 8);
	size -= 2;
	char *xml = g_malloc(size + 1);
	memcpy(xml, data + 2, size);
	xml[size] = '\0';

	xmlDocPtr doc = xmlParseDoc((const xmlChar *)xml);
	if (doc == NULL) { /* the plugin refuses non-XML with an error dialog */
		g_free(xml);
		return 0;
	}
	xmlFreeDoc(doc);

	PrettyPrintingOptions *opt = createDefaultPrettyPrintingOptions();
	opt->oneLineText = o & 1;
	opt->inlineText = o & 2;
	opt->oneLineComment = o & 4;
	opt->inlineComment = o & 8;
	opt->oneLineCdata = o & 16;
	opt->inlineCdata = o & 32;
	opt->emptyNodeStripping = o & 64;
	opt->emptyNodeStrippingSpace = o & 128;
	opt->forceEmptyNodeSplit = o & 256;
	opt->trimLeadingWhites = o & 512;
	opt->trimTrailingWhites = o & 1024;
	opt->alignComment = o & 2048;
	opt->alignText = o & 4096;
	opt->alignCdata = o & 8192;
	opt->indentChar = (o & 16384) ? '\t' : ' ';
	opt->newLineChars = (o & 32768) ? "\r\n" : "\n";

	char *out = NULL;
	int outlen = 0;
	processXMLPrettyPrinting(xml, (int)size, &out, &outlen, opt);
	g_free(out);
	g_free(opt);
	g_free(xml);
	return 0;
}
