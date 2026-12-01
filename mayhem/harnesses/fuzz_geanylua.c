/* Fuzz geanylua's document bindings (geanylua/glspi_doc.c): the input is a Lua script, run the way
 * geanylua runs a user script (glspi_run.c registers glspi_doc_funcs into the "geany" module), so
 * geany.save/open/close/activate/fileinfo/documents/... are called with script-chosen indexes and
 * filenames. The plugin code is upstream's own; only the Geany HOST API it calls into (document_*,
 * filetypes_lookup_by_name, the notebook) is provided here, modelled on Geany 2.0's behaviour, over
 * a real documents_array of three open documents. */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "glspi.h"

GeanyData *glspi_geany_data;

static GeanyData gdata;
static GeanyMainWidgets widgets;
static GeanyFiletype ft_c = { .id = GEANY_FILETYPES_C, .name = "C" };
static GeanyFiletype ft_none = { .id = GEANY_FILETYPES_NONE, .name = "None" };
static gint current;

static GeanyDocument *add_doc(const gchar *name)
{
	GeanyDocument *doc = g_new0(GeanyDocument, 1);
	doc->is_valid = TRUE;
	doc->index = gdata.documents_array->len;
	doc->file_name = name ? g_strdup(name) : NULL;
	doc->encoding = g_strdup("UTF-8");
	doc->file_type = &ft_none;
	g_ptr_array_add(gdata.documents_array, doc);
	return doc;
}

static void reset_docs(void)
{
	if (gdata.documents_array) {
		for (guint i = 0; i < gdata.documents_array->len; i++) {
			GeanyDocument *doc = g_ptr_array_index(gdata.documents_array, i);
			g_free(doc->file_name);
			g_free(doc->encoding);
			g_free(doc);
		}
		g_ptr_array_free(gdata.documents_array, TRUE);
	}
	gdata.documents_array = g_ptr_array_new();
	add_doc("/tmp/project/main.c")->file_type = &ft_c;
	add_doc("notes.txt");
	add_doc(NULL); /* untitled */
	current = 0;
}

/* ---- Geany host API (Geany 2.0 semantics) ---- */
GeanyDocument *document_get_current(void)
{
	return (current >= 0 && (guint)current < gdata.documents_array->len) ?
		g_ptr_array_index(gdata.documents_array, current) : NULL;
}
GeanyDocument *document_index(gint idx)
{
	return (idx >= 0 && idx < (gint)gdata.documents_array->len) ?
		g_ptr_array_index(gdata.documents_array, idx) : NULL;
}
gint document_get_notebook_page(GeanyDocument *doc) { return doc->index; }
gboolean document_save_file(GeanyDocument *doc, gboolean force)
{
	(void)force;
	return doc->is_valid && doc->file_name != NULL;
}
gboolean document_reload_force(GeanyDocument *doc, const gchar *forced_enc)
{
	(void)forced_enc;
	return doc->is_valid && doc->file_name != NULL;
}
gboolean document_close(GeanyDocument *doc)
{
	if (!doc->is_valid)
		return FALSE;
	doc->is_valid = FALSE; /* Geany keeps the slot, invalidated, for reuse */
	return TRUE;
}
GeanyDocument *document_open_file(const gchar *locale_filename, gboolean readonly,
		GeanyFiletype *ft, const gchar *forced_enc)
{
	(void)readonly; (void)forced_enc;
	if (!locale_filename || !*locale_filename)
		return NULL;
	GeanyDocument *doc = add_doc(locale_filename);
	if (ft) doc->file_type = ft;
	return doc;
}
GeanyDocument *document_new_file(const gchar *utf8_filename, GeanyFiletype *ft, const gchar *text)
{
	(void)text;
	GeanyDocument *doc = add_doc(utf8_filename);
	if (ft) doc->file_type = ft;
	current = doc->index;
	return doc;
}
void document_set_filetype(GeanyDocument *doc, GeanyFiletype *type) { doc->file_type = type; }
GeanyFiletype *filetypes_lookup_by_name(const gchar *name)
{
	if (!g_ascii_strcasecmp(name, "C")) return &ft_c;
	if (!g_ascii_strcasecmp(name, "None")) return &ft_none;
	return NULL;
}
/* the notebook (NOTEBOOK == main_widgets->notebook, NULL here) */
GType gtk_notebook_get_type(void) { return G_TYPE_POINTER; }
gint gtk_notebook_get_n_pages(GtkNotebook *nb) { (void)nb; return (gint)gdata.documents_array->len; }
void gtk_notebook_set_current_page(GtkNotebook *nb, gint page) { (void)nb; current = page; }

/* ---- Lua sandbox: bounded memory and instructions, no file or process access ---- */
static size_t lua_mem;
#define LUA_MEM_MAX (64u << 20)
static void *bounded_alloc(void *ud, void *ptr, size_t osize, size_t nsize)
{
	(void)ud;
	if (nsize == 0) {
		lua_mem -= osize;
		free(ptr);
		return NULL;
	}
	if (nsize > osize && lua_mem + (nsize - osize) > LUA_MEM_MAX)
		return NULL;
	void *p = realloc(ptr, nsize);
	if (p)
		lua_mem += nsize - osize;
	return p;
}
static void count_hook(lua_State *L, lua_Debug *ar)
{
	(void)ar;
	luaL_error(L, "instruction limit");
}
static int noop(lua_State *L) { (void)L; return 0; }

int LLVMFuzzerInitialize(int *argc, char ***argv)
{
	(void)argc; (void)argv;
	widgets.notebook = NULL;
	glspi_geany_data = &gdata;
	main_widgets = &widgets; /* glspi.h: main_widgets == geany_data->main_widgets */
	return 0;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	/* precompiled Lua 5.1 bytecode is unverified by design; geanylua runs source scripts */
	if (size && data[0] == LUA_SIGNATURE[0])
		return 0;
	reset_docs();
	lua_mem = 0;
	lua_State *L = lua_newstate(bounded_alloc, NULL);
	if (!L)
		return 0;
	lua_pushcfunction(L, luaopen_base); lua_call(L, 0, 0);
	lua_pushcfunction(L, luaopen_string); lua_call(L, 0, 0);
	lua_pushcfunction(L, luaopen_table); lua_call(L, 0, 0);
	lua_pushcfunction(L, luaopen_math); lua_call(L, 0, 0);
	/* no file access, and no way around the bytecode check above: in Lua 5.1, load and
	 * loadstring also accept precompiled chunks; geanylua scripts don't need them */
	static const char *const drop[] = { "dofile", "loadfile", "load", "loadstring",
		"require", "module", NULL };
	for (int i = 0; drop[i]; i++) {
		lua_pushnil(L);
		lua_setglobal(L, drop[i]);
	}
	lua_pushcfunction(L, noop);
	lua_setglobal(L, "print");
	/* the "geany" module, as glspi_init_module() builds it */
	static const struct luaL_Reg none[] = { { NULL, NULL } };
	luaL_register(L, LUA_MODULE_NAME, none);
	glspi_init_doc_funcs(L);
	lua_pop(L, 1);
	lua_sethook(L, count_hook, LUA_MASKCOUNT, 1000000);
	if (luaL_loadbuffer(L, (const char *)data, size, "fuzz") == 0)
		lua_pcall(L, 0, 0, 0);
	lua_close(L);
	return 0;
}
