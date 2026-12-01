/* Oracle driver: list a ctags file with readtags (geanyctags/src/readtags.c):
 * pseudo tags, every entry with its kind, then the result of tagsFind(argv[2]). */
#include <stdio.h>
#include "readtags.h"
int main(int argc, char **argv)
{
	tagFileInfo info;
	tagEntry e;
	tagFile *f = tagsOpen(argv[1], &info);
	if (!f) { printf("open failed\n"); return 1; }
	printf("format=%d sort=%d\n", info.file.format, info.file.sort);
	if (tagsFirstPseudoTag(f, &e) == TagSuccess)
		do printf("pseudo %s=%s\n", e.name, e.file); while (tagsNextPseudoTag(f, &e) == TagSuccess);
	if (tagsFirst(f, &e) == TagSuccess)
		do {
			const char *k = tagsField(&e, "kind");
			printf("tag %s %s %lu %s\n", e.name, e.file, e.address.lineNumber, k ? k : "-");
		} while (tagsNext(f, &e) == TagSuccess);
	if (argc > 2) {
		if (tagsFind(f, &e, argv[2], TAG_PARTIALMATCH) == TagSuccess)
			do printf("find %s %s\n", e.name, e.address.pattern ? e.address.pattern : "-");
			while (tagsFindNext(f, &e) == TagSuccess);
		else
			printf("find none\n");
	}
	tagsClose(f);
	return 0;
}
