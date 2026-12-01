#!/usr/bin/env bash
# mayhem/build.sh — build the geany-plugins fuzz harnesses and the oracle test programs.
#
# geany-plugins is a set of Geany IDE plugins (GTK .so modules). The parsers they run on untrusted
# data are plain glib C, so each harness compiles the plugin's own parser sources directly (no
# Geany/GTK needed), with $SANITIZER_FLAGS so the parser itself is instrumented:
#   markdown       markdown/peg-markdown (parser generated from markdown_parser.leg by the bundled leg)
#   gdb_mi         debugger/src/gdb_mi.c
#   pretty_printer pretty-printer/src/PrettyPrinter.c (+ libxml2 validation, as the plugin does)
#   readtags       geanyctags/src/readtags.c
#   jsonrpc        lsp/deps/jsonrpc-glib + lsp/deps/json-glib (vendored)
#   xmlsnippets    xmlsnippets/src/xmlsnippets.c with upstream's -DTEST stubs
#   geanylua       geanylua/glspi_doc.c (the geany.* document bindings) running a Lua script, against
#                  Geany 2.0's plugin headers + liblua5.1 (apt); the harness supplies the host API
# All intermediate output goes to mayhem/build/ (gitignored); binaries to /mayhem/fuzz_<target>.
set -euo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
: "${SRC:=/mayhem}"
cd "$SRC"

B="$SRC/mayhem/build"
H="$SRC/mayhem/harnesses"
mkdir -p "$B/gen" "$B/test"

GLIB_CFLAGS="$(pkg-config --cflags glib-2.0)"
GLIB_LIBS="$(pkg-config --libs glib-2.0)"
GIO_CFLAGS="$(pkg-config --cflags gio-2.0 gobject-2.0 glib-2.0)"
GIO_LIBS="$(pkg-config --libs gio-2.0 gobject-2.0 glib-2.0)"
XML_CFLAGS="$(pkg-config --cflags libxml-2.0)"
XML_LIBS="$(pkg-config --libs libxml-2.0)"

# --- generate the peg-markdown parser with the bundled leg (a build tool: plain flags) ---
PEG="$SRC/markdown/peg-markdown"
$CC -O1 -w -o "$B/gen/leg" "$PEG/peg-0.1.9/leg.c" "$PEG/peg-0.1.9/tree.c" "$PEG/peg-0.1.9/compile.c"
"$B/gen/leg" -o "$B/gen/markdown_parser.c.tmp" "$PEG/markdown_parser.leg"
mv "$B/gen/markdown_parser.c.tmp" "$B/gen/markdown_parser.c"

MD_SRCS="$PEG/markdown_lib.c $PEG/markdown_output.c $PEG/parsing_functions.c $PEG/utility_functions.c $PEG/odf.c $B/gen/markdown_parser.c"
MD_FLAGS="-I$PEG $GLIB_CFLAGS -w"
GL_CFLAGS="$(pkg-config --cflags geany lua5.1) -I$SRC/geanylua"
GL_LIBS="$(pkg-config --libs gobject-2.0 glib-2.0) $(pkg-config --variable=libdir lua5.1)/liblua5.1.a -lm"
JS="$SRC/lsp/deps"
JS_SRCS="$(ls "$JS"/json-glib/*.c "$JS"/jsonrpc-glib/*.c | tr '\n' ' ')"
JS_FLAGS="-DG_LOG_DOMAIN=\"LSP\" -DJSON_COMPILATION -DJSONRPC_GLIB_COMPILATION -I$SRC/mayhem/harnesses/include -I$JS -I$JS/json-glib -I$JS/jsonrpc-glib $GIO_CFLAGS -w"

# name | sources | cflags | libs
targets=(
  "markdown|$MD_SRCS|$MD_FLAGS|$GLIB_LIBS"
  "gdb_mi|$SRC/debugger/src/gdb_mi.c|-I$SRC/debugger/src $GLIB_CFLAGS|$GLIB_LIBS"
  "pretty_printer|$SRC/pretty-printer/src/PrettyPrinter.c|-DHAVE_GLIB -I$SRC/pretty-printer/src $GLIB_CFLAGS $XML_CFLAGS|$GLIB_LIBS $XML_LIBS"
  "readtags|$SRC/geanyctags/src/readtags.c|-I$SRC/geanyctags/src|"
  "jsonrpc|$JS_SRCS|$JS_FLAGS|$GIO_LIBS"
  "geanylua|$SRC/geanylua/glspi_doc.c|$GL_CFLAGS|$GL_LIBS"
  "xmlsnippets|$SRC/xmlsnippets/src/xmlsnippets.c $SRC/xmlsnippets/src/test-stubs.c|-DTEST -I$SRC/xmlsnippets/src $GLIB_CFLAGS|$GLIB_LIBS"
)

$CXX $SANITIZER_FLAGS $DEBUG_FLAGS -c "$SRC/mayhem/lsan_off.cc" -o "$B/lsan_off.o"
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o "$B/standalone_main.o"

build_target() {
  local name="$1" srcs="$2" cflags="$3" libs="$4" od="$B/obj/$1" objs="" s o
  mkdir -p "$od"
  for s in $srcs "$H/fuzz_$name.c"; do
    o="$od/$(basename "$s" .c).o"
    # shellcheck disable=SC2086
    $CC $SANITIZER_FLAGS $DEBUG_FLAGS -fsanitize=fuzzer-no-link $cflags -c "$s" -o "$o"
    objs="$objs $o"
  done
  # shellcheck disable=SC2086
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS $LIB_FUZZING_ENGINE $objs "$B/lsan_off.o" $libs -o "$SRC/fuzz_$name"
  # shellcheck disable=SC2086
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS $objs "$B/standalone_main.o" "$B/lsan_off.o" $libs -o "$SRC/fuzz_$name-standalone"
}

pids=()
for t in "${targets[@]}"; do
  IFS='|' read -r name srcs cflags libs <<<"$t"
  build_target "$name" "$srcs" "$cflags" "$libs" &
  pids+=($!)
done
for p in "${pids[@]}"; do wait "$p"; done

# --- oracle programs, NORMAL flags (no sanitizers): upstream's own unit tests ---
# debugger: gdb_mi_test (gdb_mi.c -DTEST, as debugger/src/Makefile.am builds it)
# shellcheck disable=SC2086
$CC -O1 $COVERAGE_FLAGS -DTEST $GLIB_CFLAGS "$SRC/debugger/src/gdb_mi.c" $GLIB_LIBS -o "$B/test/gdb_mi_test"
# xmlsnippets: xmlsnippets_check (tests.c + test-stubs.c + xmlsnippets.c -DTEST)
# shellcheck disable=SC2086
$CC -O1 $COVERAGE_FLAGS -DTEST -I"$SRC/xmlsnippets/src" $GLIB_CFLAGS "$SRC/xmlsnippets/src/tests.c" \
  "$SRC/xmlsnippets/src/test-stubs.c" "$SRC/xmlsnippets/src/xmlsnippets.c" $GLIB_LIBS -o "$B/test/xmlsnippets_check"
# markdown / pretty-printer known-answer drivers (mayhem/tests/*.c), linked against the real sources
# shellcheck disable=SC2086
$CC -O1 $COVERAGE_FLAGS $MD_FLAGS "$SRC/mayhem/tests/md_convert.c" $MD_SRCS $GLIB_LIBS -o "$B/test/md_convert"
# shellcheck disable=SC2086
$CC -O1 $COVERAGE_FLAGS -DHAVE_GLIB -I"$SRC/pretty-printer/src" $GLIB_CFLAGS "$SRC/mayhem/tests/pp_convert.c" \
  "$SRC/pretty-printer/src/PrettyPrinter.c" $GLIB_LIBS -o "$B/test/pp_convert"
# shellcheck disable=SC2086
$CC -O1 $COVERAGE_FLAGS -I"$SRC/geanyctags/src" "$SRC/mayhem/tests/tags_dump.c" "$SRC/geanyctags/src/readtags.c" -o "$B/test/tags_dump"
echo "build.sh: done"
