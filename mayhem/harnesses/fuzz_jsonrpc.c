/* Fuzz the LSP plugin's JSON-RPC reader: the vendored jsonrpc-glib input stream parses the
 * Content-Length framed messages an LSP server writes to its stdout, then the vendored json-glib
 * parser and its GVariant conversion. The input is the raw server output stream. */
#include <stdint.h>
#include <stdlib.h>
#include <gio/gio.h>
#include "jsonrpc-input-stream.h"

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	GInputStream *base = g_memory_input_stream_new_from_data(g_memdup2(data, size), size, g_free);
	JsonrpcInputStream *in = jsonrpc_input_stream_new(base);
	for (int i = 0; i < 64; i++) {
		GVariant *msg = NULL;
		GError *err = NULL;
		gboolean ok = jsonrpc_input_stream_read_message(in, NULL, &msg, &err);
		if (msg) {
			gchar *s = g_variant_print(msg, TRUE);
			g_free(s);
			g_variant_unref(msg);
		}
		if (err)
			g_error_free(err);
		if (!ok)
			break;
	}
	g_object_unref(in);
	g_object_unref(base);
	return 0;
}
