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
    return (y >= 143 && y < 320 && x >= 165 && x < 725) || (y >= 329 && x >= 199 && x < 581);
}

#endif
