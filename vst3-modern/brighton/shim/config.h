/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
/* Brisbane P3.2: one copy for all synths (was synths/<Folder>/shim/config.h, 40 copies). */
/* config.h — platform shim for the JUCE/MinGW build of Brighton.
 * Bristol's autotools build generates this; the Brighton GUI code only
 * needs it to exist. No BRIGHTON_HAS_X11: the JUCE backend replaces
 * libbrightonX11. */
#ifndef BRISTOL_JUCE_CONFIG_H
#define BRISTOL_JUCE_CONFIG_H
#define PACKAGE "bristol"
#define VERSION "0.60.11"
#endif
