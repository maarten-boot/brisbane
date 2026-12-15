/* config.h — platform shim for the JUCE/MinGW build of Brighton.
 * Bristol's autotools build generates this; the Brighton GUI code only
 * needs it to exist. No BRIGHTON_HAS_X11: the JUCE backend replaces
 * libbrightonX11. */
#ifndef BRISTOL_JUCE_CONFIG_H
#define BRISTOL_JUCE_CONFIG_H
#define PACKAGE "bristol"
#define VERSION "0.60.11"
/* Bristol configure default (configure.ac: BRISTOL_VOICECOUNT:-32);
 * brightonProphet10.c pro10Init() compares synth->voices against it. */
#define BRISTOL_VOICECOUNT 32
#endif
