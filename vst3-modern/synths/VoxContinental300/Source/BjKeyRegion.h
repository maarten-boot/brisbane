/*
 * Brisbane G27 (Tests T-V27, Spec S-V15): the panel keyboard area of this editor, in Brighton window
 * coordinates. A mouse press inside it plays the key momentarily (PluginEditor.cpp re-presses the key
 * on mouse-up). Shared with the native keys test (vst3-modern/brighton/keys_test.c).
 * Part of Brisbane (GPLv3); see ../../../../CREDITS.
 */
#ifndef BJ_KEY_REGION_H
#define BJ_KEY_REGION_H

static inline int bjKeyboardArea(int x, int y)
{
    return (x >= 116 && y >= 120 && y < 186) || (x >= 28 && x < 399 && y >= 190 && y < 256) ||
           (x >= 130 && x < 391 && y >= 264);
}

#endif
