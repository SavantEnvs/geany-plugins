/* Fuzz the bundled readtags ctags-file reader (geanyctags/src/readtags.c), used by the geanyctags
 * plugin to read a project's "tags" file. readtags is path-based, so each input is written to a
 * fresh temp file under $TMPDIR. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "readtags.h"

static void exercise(const char *path, char *name)
{
	tagFileInfo info;
	tagEntry e;
	tagFile *f = tagsOpen(path, &info);
	if (!f)
		return;
	if (tagsFirstPseudoTag(f, &e) == TagSuccess)
		while (tagsNextPseudoTag(f, &e) == TagSuccess)
			;
	tagsFindPseudoTag(f, &e, "!_TAG_FILE_SORTED", TAG_FULLMATCH);
	if (tagsFirst(f, &e) == TagSuccess) {
		do {
			tagsField(&e, "kind");
			tagsField(&e, "line");
			tagsField(&e, "signature");
			if (!name[0] && e.name) {
				strncpy(name, e.name, 63);
				name[63] = '\0';
			}
		} while (tagsNext(f, &e) == TagSuccess);
	}
	for (int opt = 0; opt < 4; opt++) {
		if (tagsFind(f, &e, name, opt) == TagSuccess)
			while (tagsFindNext(f, &e) == TagSuccess)
				;
	}
	tagsSetSortType(f, TAG_FOLDSORTED);
	tagsFind(f, &e, name, TAG_IGNORECASE | TAG_PARTIALMATCH);
	tagsClose(f);
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	const char *tmp = getenv("TMPDIR");
	char path[4096];
	snprintf(path, sizeof path, "%s/fuzz_readtags.XXXXXX", tmp && *tmp ? tmp : "/tmp");
	int fd = mkstemp(path);
	if (fd < 0)
		abort();
	size_t off = 0;
	while (off < size) {
		ssize_t n = write(fd, data + off, size - off);
		if (n <= 0)
			abort();
		off += (size_t)n;
	}
	close(fd);
	char name[64] = "";
	exercise(path, name);
	unlink(path);
	return 0;
}
