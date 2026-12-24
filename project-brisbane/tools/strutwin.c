/* strutwin.c — Brisbane test helper (T-V49, Spec S-V21): a dock window that reserves a strip at the bottom of the
 * screen, like an XFCE panel / task bar, so the window manager's _NET_WORKAREA leaves it out.
 * usage: strutwin <height>      (runs until killed; DISPLAY from the environment)
 * build: cc -O1 -Wall -o strutwin strutwin.c -lX11
 * Part of Brisbane (GPLv3); see ../../CREDITS. */
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

int main(int argc, char** argv)
{
    const int h = argc > 1 ? atoi(argv[1]) : 40;
    Display* d = XOpenDisplay(NULL);
    if (d == NULL || h <= 0)
    {
        fprintf(stderr, "strutwin: no display or bad height\n");
        return 1;
    }
    const int scr = DefaultScreen(d);
    const int sw = DisplayWidth(d, scr), sh = DisplayHeight(d, scr);
    Window w = XCreateSimpleWindow(d, RootWindow(d, scr), 0, sh - h, (unsigned) sw, (unsigned) h, 0,
                                   BlackPixel(d, scr), WhitePixel(d, scr));
    Atom type = XInternAtom(d, "_NET_WM_WINDOW_TYPE", False);
    Atom dock = XInternAtom(d, "_NET_WM_WINDOW_TYPE_DOCK", False);
    XChangeProperty(d, w, type, XA_ATOM, 32, PropModeReplace, (unsigned char*) &dock, 1);
    /* left, right, top, bottom, left_start_y, left_end_y, right_start_y, right_end_y, top_start_x, top_end_x,
       bottom_start_x, bottom_end_x */
    long partial[12] = {0, 0, 0, h, 0, 0, 0, 0, 0, 0, 0, sw - 1};
    XChangeProperty(d, w, XInternAtom(d, "_NET_WM_STRUT_PARTIAL", False), XA_CARDINAL, 32, PropModeReplace,
                    (unsigned char*) partial, 12);
    XChangeProperty(d, w, XInternAtom(d, "_NET_WM_STRUT", False), XA_CARDINAL, 32, PropModeReplace,
                    (unsigned char*) partial, 4);
    XMapWindow(d, w);
    XFlush(d);
    for (;;)
        pause();
}
