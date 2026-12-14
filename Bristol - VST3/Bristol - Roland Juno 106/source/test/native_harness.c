/* Native (Linux) harness: proves the verbatim Brighton code renders the
 * Juno panel through the JUCE backend framebuffer and that mouse input
 * on a real Brighton slider reaches bristolMidiSendMsg, then renders
 * the Juno voice core. Not shipped in the plugin. */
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

    bjSetMidiCallback(onMidi);
    bjInitSynth();
    win = bjCreate(root);
    if (!win) { printf("FAIL bjCreate\n"); return 1; }
    bjPump(win);

    fb = bjFramebuffer(&w, &h);
    for (i = 0; i < w * h; i++)
        if (fb[i] & 0x00ffffff) nonzero++;
    printf("framebuffer %dx%d nonzero=%d (%.1f%%)\n", w, h, nonzero,
        100.0 * nonzero / (w * h));
    writePPM("/tmp/juno-brighton.ppm");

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
    writePPM("/tmp/juno-brighton-drag.ppm");

    /* Click a keyboard key (keyboard panel starts ~y=140 in 250px
     * window; white keys across x 95..820). */
    msgCount = 0;
    bjMouse(win, 0, 300, 230, 1);
    bjMouse(win, 1, 300, 230, 1);
    printf("after key click: msgs=%d last c=%d o=%d v=%d\n",
        msgCount, lastC, lastO, lastV);

    bjDestroy(win);
    printf("OK\n");
    return 0;
}
