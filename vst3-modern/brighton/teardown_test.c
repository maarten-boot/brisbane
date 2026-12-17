/*
 * Brisbane P4.4 (Plan), T-V23 (Tests), S-V10 (Spec): Brighton teardown test.
 *
 * Native, no JUCE, no host. Creates the synth's Brighton window through the
 * porter's backend (bjCreate), then destroys it with the real Brighton
 * teardown (brightonRemoveInterface), optionally several times. Build with
 * -DBRISBANE_TEARDOWN_TEST=ON (and -fsanitize=address) to get one
 * <synth>_teardown executable per synth.
 *
 * usage: <synth>_teardown <bitmap root> [cycles]
 *   bitmap root: a directory holding Bristol's bitmaps/ (the Bristol tree).
 *   cycles: create/destroy cycles, default 1. bjDestroy() is used when
 *   BJ_TEARDOWN=bj (the backend's own close path), else
 *   brightonRemoveInterface().
 *
 * Part of Brisbane (GPLv3); see ../../CREDITS.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void bjInitSynth(void);
void *bjCreate(const char *bitmapRoot);
void bjDestroy(void *win);
struct BrightonWindow;
extern int brightonRemoveInterface(struct BrightonWindow *);

int main(int argc, char **argv)
{
	const char *root = argc > 1 ? argv[1] : getenv("BRIGHTON");
	int cycles = argc > 2 ? atoi(argv[2]) : 1;
	const char *mode = getenv("BJ_TEARDOWN");
	int useBj = mode != NULL && strcmp(mode, "bj") == 0;

	if (root == NULL)
	{
		fprintf(stderr, "usage: %s <bitmap root> [cycles]\n", argv[0]);
		return 2;
	}
	for (int c = 0; c < cycles; c++)
	{
		/* same order as the editor constructor (no MIDI callback set) */
		bjInitSynth();
		void *win = bjCreate(root);
		if (win == NULL)
		{
			fprintf(stderr, "teardown: cycle %d: bjCreate failed\n", c);
			return 1;
		}
		if (useBj)
			bjDestroy(win);
		else
			brightonRemoveInterface((struct BrightonWindow *) win);
		fprintf(stderr, "teardown: cycle %d ok\n", c);
	}
	fprintf(stderr, "teardown: PASS %d cycles\n", cycles);
	return 0;
}
