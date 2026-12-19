/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
/* Native (Linux) harness: proves the verbatim Brighton code renders the
 * Juno panel through the JUCE backend framebuffer and that mouse input
 * on a real Brighton slider reaches bristolMidiSendMsg. Not shipped in
 * the plugin. (The voice core has its own test, voice_render_test.cpp.)
 *
 * Brisbane G17: built as BristolJunoHarnessTests (BJ_BUILD_TESTS), run by
 * run-audit-tests.sh (T-V12) with argv[1] = bitmap root. Framebuffer dumps
 * go to the current directory, not fixed /tmp paths; each step is now a
 * WORKS/BROKEN check and the exit code tells the result. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "BrightonBridge.h"

static int msgCount = 0;
static int lastC = -1, lastO = -1, lastV = -1;
static void onMidi(int c, int o, int v)
{
    msgCount++;
    lastC = c; lastO = o; lastV = v;
    printf("midiMsg c=%d o=%d v=%d\n", c, o, v);
}

static void writePPM(const char *path)
{
    int w, h, i;
    const uint32_t *fb = bjFramebuffer(&w, &h);
    FILE *f = fopen(path, "wb");
    if (f == NULL) {
        printf("cannot write %s\n", path);
        return;
    }
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (i = 0; i < w * h; i++) {
        unsigned char rgb[3] = {
            (unsigned char) (fb[i] >> 16),
            (unsigned char) (fb[i] >> 8),
            (unsigned char) fb[i]
        };
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
}

int main(int argc, char **argv)
{
    const char *root = argc > 1 ? argv[1] : ".";
    void *win;
    int w, h, i, nonzero = 0;
    const uint32_t *fb;
    int ok, bad = 0;

    bjSetMidiCallback(onMidi);
    bjInitSynth();
    win = bjCreate(root);
    if (!win) { printf("BROKEN bjCreate\nAUDIT RESULT 0/3 checks passed\n"); return 1; }
    bjPump(win);

    fb = bjFramebuffer(&w, &h);
    for (i = 0; i < w * h; i++)
        if (fb[i] & 0x00ffffff) nonzero++;
    printf("framebuffer %dx%d nonzero=%d (%.1f%%)\n", w, h, nonzero,
        100.0 * nonzero / (w * h));
    writePPM("juno-brighton.ppm");
    /* The panel fills the window: nearly every pixel is drawn. */
    ok = w == 820 && h == 250 && nonzero >= w * h * 9 / 10;
    bad += !ok;
    printf("%s panel rendered\n", ok ? "WORKS" : "BROKEN");

    /* Drag the real Brighton Filter Freq slider (device 20; Juno panel
     * occupies y 5..143 of the 250px window, slider track y ~43..110,
     * x ~468): press low, drag up, release. */
    msgCount = 0;
    bjMouse(win, 2, 470, 100, 0);
    bjMouse(win, 0, 470, 100, 1);
    bjMouse(win, 2, 470, 85, 1);
    bjMouse(win, 2, 470, 65, 1);
    bjMouse(win, 2, 470, 50, 1);
    bjMouse(win, 1, 470, 50, 1);
    printf("after slider drag: msgs=%d last c=%d o=%d v=%d\n",
        msgCount, lastC, lastO, lastV);
    writePPM("juno-brighton-drag.ppm");
    /* Filter Freq: bristolMidiSendMsg c=3, rising to full scale. */
    ok = msgCount >= 2 && lastC == 3 && lastV == 16383;
    bad += !ok;
    printf("%s slider drag reaches the MIDI callback\n", ok ? "WORKS" : "BROKEN");

    /* Click a keyboard key (keyboard panel starts ~y=140 in 250px
     * window; white keys across x 95..820). */
    msgCount = 0;
    bjMouse(win, 0, 300, 230, 1);
    bjMouse(win, 1, 300, 230, 1);
    printf("after key click: msgs=%d last c=%d o=%d v=%d\n",
        msgCount, lastC, lastO, lastV);
    ok = msgCount >= 1;
    bad += !ok;
    printf("%s key click reaches the MIDI callback\n", ok ? "WORKS" : "BROKEN");

    bjDestroy(win);
    printf("AUDIT RESULT %d/3 checks passed\n", 3 - bad);
    return bad ? 1 : 0;
}
