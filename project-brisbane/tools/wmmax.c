/* wmmax.c: ask the window manager to maximise or restore a window (EWMH _NET_WM_STATE client message, as a
 * frame's maximise button does). Test helper for T-V58 (check-classic-size.sh); xdotool 3.2016 has no windowstate.
 * usage: wmmax <window id> add|remove
 * build: cc -O1 -Wall -o wmmax wmmax.c -lX11
 * Part of Brisbane (GPLv3); see ../../CREDITS. */
#include <X11/Xlib.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char** argv)
{
    if (argc != 3 || (strcmp(argv[2], "add") != 0 && strcmp(argv[2], "remove") != 0))
    {
        fprintf(stderr, "usage: wmmax <window id> add|remove\n");
        return 2;
    }
    Display* d = XOpenDisplay(NULL);
    if (d == NULL)
    {
        fprintf(stderr, "wmmax: no display\n");
        return 1;
    }
    const Window w = (Window) strtoul(argv[1], NULL, 0);
    XEvent ev;
    memset(&ev, 0, sizeof ev);
    ev.xclient.type = ClientMessage;
    ev.xclient.window = w;
    ev.xclient.message_type = XInternAtom(d, "_NET_WM_STATE", False);
    ev.xclient.format = 32;
    ev.xclient.data.l[0] = strcmp(argv[2], "add") == 0 ? 1 : 0;
    ev.xclient.data.l[1] = (long) XInternAtom(d, "_NET_WM_STATE_MAXIMIZED_HORZ", False);
    ev.xclient.data.l[2] = (long) XInternAtom(d, "_NET_WM_STATE_MAXIMIZED_VERT", False);
    ev.xclient.data.l[3] = 1;
    XSendEvent(d, DefaultRootWindow(d), False, SubstructureRedirectMask | SubstructureNotifyMask, &ev);
    XFlush(d);
    XCloseDisplay(d);
    return 0;
}
