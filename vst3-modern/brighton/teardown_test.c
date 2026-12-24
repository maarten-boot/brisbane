/*
 * Brisbane P4.4 (Plan), T-V23 (Tests), S-V10 (Spec): Brighton teardown test.
 *
 * Native, no JUCE, no host. Creates the synth's Brighton window through the
 * porter's backend (bjCreate), then destroys it with the editor's close path
 * (bjDestroy: brightonRemoveInterface + bjFreeSynth, P4.4 part B), optionally
 * several times. Each cycle's framebuffer must equal the first cycle's: a
 * reopened panel must look like a fresh one (panel static state). Build with
 * -DBRISBANE_TEARDOWN_TEST=ON (and -fsanitize=address) to get one
 * <synth>_teardown executable per synth.
 *
 * usage: <synth>_teardown <bitmap root> [cycles]
 *   bitmap root: a directory holding Bristol's bitmaps/ (the Bristol tree).
 *   cycles: create/destroy cycles, default 1.
 *   env BJ_FBDUMP=<dir>: write each cycle's framebuffer as <dir>/fb<cycle>.ppm.
 *
 * Part of Brisbane (GPLv3); see ../../CREDITS.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

void bjInitSynth(void);
void *bjCreate(const char *bitmapRoot);
void bjDestroy(void *win);
void bjPump(void *win);
const uint32_t *bjFramebuffer(int *width, int *height);

/* FNV-1a over the framebuffer */
static uint64_t
fbHash(void)
{
	int w = 0, h = 0;
	const uint32_t *fb = bjFramebuffer(&w, &h);
	uint64_t x = 1469598103934665603ULL;
	for (long i = 0; fb != NULL && i < (long) w * h; i++)
	{
		x ^= fb[i];
		x *= 1099511628211ULL;
	}
	return x;
}

static void
fbDump(const char *dir, int cycle)
{
	int w = 0, h = 0;
	const uint32_t *fb = bjFramebuffer(&w, &h);
	char path[4096];
	snprintf(path, sizeof(path), "%s/fb%d.ppm", dir, cycle);
	FILE *f = fopen(path, "wb");
	if (f == NULL || fb == NULL)
	{
		if (f)
		{
			fclose(f);
		}
		return;
	}
	fprintf(f, "P6\n%d %d\n255\n", w, h);
	for (long i = 0; i < (long) w * h; i++)
	{
		unsigned char rgb[3] = {(unsigned char) (fb[i] >> 16), (unsigned char) (fb[i] >> 8), (unsigned char) fb[i]};
		fwrite(rgb, 1, 3, f);
	}
	fclose(f);
}

int
main(int argc, char **argv)
{
	const char *root = argc > 1 ? argv[1] : getenv("BRIGHTON");
	int cycles = argc > 2 ? atoi(argv[2]) : 1;
	uint64_t first = 0;
	int differ = 0;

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
		/* the editor's timer keeps pumping; let pending renders finish */
		for (int i = 0; i < 20; i++)
		{
			bjPump(win);
		}
		uint64_t hsh = fbHash();
		if (getenv("BJ_FBDUMP") != NULL)
		{
			fbDump(getenv("BJ_FBDUMP"), c);
		}
		if (c == 0)
		{
			first = hsh;
		}
		else if (hsh != first)
		{
			differ++;
		}
		bjDestroy(win);
		fprintf(stderr, "teardown: cycle %d ok fb %016llx%s\n", c, (unsigned long long) hsh,
			c > 0 && hsh != first ? " DIFFERS from cycle 0" : "");
	}
	if (differ)
	{
		fprintf(stderr, "teardown: FAIL %d of %d reopened framebuffers differ\n", differ, cycles - 1);
		return 3;
	}
	fprintf(stderr, "teardown: PASS %d cycles\n", cycles);
	return 0;
}
