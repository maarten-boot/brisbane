/*
 * Brisbane G43 (Plan), S-V26 (Spec): the controls of every Brighton panel as shapes.
 *
 * Brighton keeps each device's value, mouse handling and place; with bjFlat set, libbrighton no
 * longer draws the bitmaps of the device types listed below, nor any shadow, and the plugin editor
 * draws those controls itself over the panel picture (common/BjControls.h), sharp at every size.
 * Other devices (drawbars, displays, patch jacks, touch, LEDs, pictures, levers) keep their bitmaps.
 *
 * Plain C, included from C (libbrighton, bj_controls.c) and C++ (common/BjControls.h).
 *
 * Part of Brisbane (GPLv3); see ../../../CREDITS.
 */
#ifndef BJ_CONTROLS_H
#define BJ_CONTROLS_H

#ifdef __cplusplus
extern "C"
{
#endif

    enum
    {
        BJ_CTL_KNOB = 0,
        BJ_CTL_FADER = 1,
        BJ_CTL_BUTTON = 2,
        BJ_CTL_WHITE_KEY = 3,
        BJ_CTL_BLACK_KEY = 4,
        BJ_CTL_WHEEL = 5,
        BJ_CTL_LEVER = 6,
        BJ_CTL_SWITCH3 = 7
    };

    typedef struct BjFlatControl
    {
        int type;         /* BJ_CTL_... */
        float x, y, w, h; /* fractions of the window (0..1) */
        float
            value; /* knob: pointer angle, radians clockwise from up; fader/wheel 0..1 up (right); button/key 0/1; switch3 bat 0 top (left), 0.5, 1 bottom (right) */
        int horizontal;      /* fader or switch3 moving left-right */
        unsigned int colour; /* 0xAARRGGBB of Bristol's bitmap (knob cap, lit button); 0 = none */
        unsigned int body;   /* 0xAARRGGBB of a button's body (Roland/Korg jb*), 0 = light grey */
        const char* image;   /* Bristol's bitmap name, or "" */
    } BjFlatControl;

    /* 1 (default): libbrighton leaves out shadows and the bitmaps of drawn devices. */
    extern int bjFlat;

    /* The drawn controls of every visible panel of win (a brightonWindow *); returns how many. */
    int bjFlatControls(void* win, BjFlatControl* out, int max);

    /* Simple view On/Off (S-V21, user 2026-12-29): 1 when device `device` of panel `panel` in Bristol's static panel
     * table `app` (a brightonApp) is a two-state button (button/hbutton 0..1, not three/five-way, not a key). */
    int bjAppIsSwitch(const void* app, int panel, int device);

#ifndef __cplusplus
    struct BrightonDevice;
    /* BJ_CTL_... when bjFlat is set and the editor draws this device, else -1 (libbrighton draws it). */
    int bjDrawnType(const struct BrightonDevice* dev);
#endif

#ifdef __cplusplus
}
#endif

#endif
