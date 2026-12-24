#pragma once
// BitOneNames.h - Brisbane P4.7: names of the 200 Bit One data-entry addresses, for the host parameters
// ("Lower " / "Upper " + name). Taken from the data-entry list in Bristol 0.60.11's README ("CRUMAR BIT-1,
// BIT-99, BIT-100"). Addresses the engine leaves out (B1_INACTIVE in BitOneRange.h) are "Unused nnn"; the
// internal and one-shot ones (B1_NO_LOAD: extended entry, memory search, panic, reserved 193..199) start with
// "Reserved". The Simple view hides both (BjModules.h isPlaceholder); hosts and the Classic view keep them.
// Parameter ids stay "a_pN" / "b_pN" (saved states and automation are unchanged).
// Part of Brisbane (GPLv3); see ../../../../CREDITS.

static const char* const kBitOneName[200] = {
    "Reserved Extended Entry",      // 0
    "LFO-1 Triangle",               // 1
    "LFO-1 Ramp",                   // 2
    "LFO-1 Square",                 // 3
    "LFO-1 to DCO-1",               // 4
    "LFO-1 to DCO-2",               // 5
    "LFO-1 to VCF",                 // 6
    "LFO-1 to VCA",                 // 7
    "LFO-1 Delay",                  // 8
    "LFO-1 Frequency",              // 9
    "LFO-1 Velocity to Freq",       // 10
    "LFO-1 Gain",                   // 11
    "LFO-1 Wheel to Gain",          // 12
    "VCF Env Attack",               // 13
    "VCF Env Decay",                // 14
    "VCF Env Sustain",              // 15
    "VCF Env Release",              // 16
    "VCF Env Velocity to Attack",   // 17
    "VCF Key Tracking",             // 18
    "VCF Cutoff",                   // 19
    "VCF Resonance",                // 20
    "VCF Env Amount",               // 21
    "VCF Velocity to Gain",         // 22
    "VCF Env Invert",               // 23
    "DCO-1 32'",                    // 24
    "DCO-1 16'",                    // 25
    "DCO-1 8'",                     // 26
    "DCO-1 4'",                     // 27
    "DCO-1 Triangle",               // 28
    "DCO-1 Ramp",                   // 29
    "DCO-1 Pulse",                  // 30
    "DCO-1 Frequency",              // 31
    "DCO-1 Pulse Width",            // 32
    "DCO-1 Velocity PWM",           // 33
    "Noise Level",                  // 34
    "DCO-2 32'",                    // 35
    "DCO-2 16'",                    // 36
    "DCO-2 8'",                     // 37
    "DCO-2 4'",                     // 38
    "DCO-2 Triangle",               // 39
    "DCO-2 Ramp",                   // 40
    "DCO-2 Pulse",                  // 41
    "DCO-2 Frequency",              // 42
    "DCO-2 Pulse Width",            // 43
    "DCO-2 Env to PW",              // 44
    "DCO-2 Detune",                 // 45
    "VCA Env Velocity to Attack",   // 46
    "VCA Velocity to Gain",         // 47
    "VCA Env Gain",                 // 48
    "VCA Env Attack",               // 49
    "VCA Env Decay",                // 50
    "VCA Env Sustain",              // 51
    "VCA Env Release",              // 52
    "LFO-2 Triangle",               // 53
    "LFO-2 Saw",                    // 54
    "LFO-2 Square",                 // 55
    "LFO-2 to DCO-1",               // 56
    "LFO-2 to DCO-2",               // 57
    "LFO-2 to VCF",                 // 58
    "LFO-2 to VCA",                 // 59
    "LFO-2 Delay",                  // 60
    "LFO-2 Frequency",              // 61
    "LFO-2 Velocity to Freq",       // 62
    "LFO-2 Gain",                   // 63
    "Split Point",                  // 64
    "Split Upper Key Shift",        // 65
    "Split Lower Volume",           // 66
    "Split Upper Volume",           // 67
    "MIDI Wheel Depth",             // 68
    "MIDI Velocity Curve",          // 69
    "MIDI Debug",                   // 70
    "MIDI Program Change",          // 71
    "MIDI Omni",                    // 72
    "MIDI Channel",                 // 73
    "Reserved Memory Search Up",    // 74
    "Reserved Memory Search Down",  // 75
    "Reserved MIDI Panic",          // 76
    "DCO-2 FM from DCO-1",          // 77
    "DCO-2 Sync to DCO-1",          // 78
    "Glide",                        // 79
    "Unison",                       // 80
    "LFO-1 S&H",                    // 81
    "LFO-1 PWM DCO-1",              // 82
    "LFO-1 PWM DCO-2",              // 83
    "LFO-1 Wheel to Freq",          // 84
    "LFO-1 Velocity to Gain",       // 85
    "LFO-1 Per Voice",              // 86
    "LFO-2 S&H",                    // 87
    "LFO-2 PWM DCO-1",              // 88
    "LFO-2 PWM DCO-2",              // 89
    "LFO-2 Wheel to Freq",          // 90
    "LFO-2 Velocity to Gain",       // 91
    "LFO-2 Per Voice",              // 92
    "VCF Env PWM DCO-1",            // 93
    "VCF Env PWM DCO-2",            // 94
    "DCO-1 Restricted Harmonics",   // 95
    "DCO-2 Restricted Harmonics",   // 96
    "VCF Type",                     // 97
    "DCO-1 Mix",                    // 98
    "Noise Per Layer",              // 99
    "Reserved Exit Extended Entry", // 100
    "Write-Thru Scratchpad",        // 101
    "Edit Layers in Split",         // 102
    "LFO-1 Key Sync",               // 103
    "LFO-2 Key Sync",               // 104
    "VCF Env Zero Retrigger",       // 105
    "VCA Env Zero Retrigger",       // 106
    "LFO-1 Zero Retrigger",         // 107
    "LFO-2 Zero Retrigger",         // 108
    "Debug Mode",                   // 109
    "Pan Mono L Lower",             // 110
    "Pan Mono R Lower",             // 111
    "Pan Stereo L Lower",           // 112
    "Pan Stereo R Lower",           // 113
    "Pan Mono L Upper",             // 114
    "Pan Mono R Upper",             // 115
    "Pan Stereo L Upper",           // 116
    "Pan Stereo R Upper",           // 117
    "Bit-100 Flag",                 // 118
    "Temperature Sensitivity",      // 119
    "MIDI Layer 2 Channel",         // 120
    "MIDI Layer 2 Split",           // 121
    "MIDI Layer 2 Key Shift",       // 122
    "MIDI NRP Enable",              // 123
    "Unused 124",
    "Unused 125",
    "Unused 126",
    "Unused 127",
    "Unused 128",
    "Unused 129",
    "Reserved Free Memory Up",   // 130
    "Reserved Free Memory Down", // 131
    "VCF Env Conditional",       // 132
    "VCA Env Conditional",       // 133
    "LFO-1 Env Conditional",     // 134
    "LFO-2 Env Conditional",     // 135
    "Noise Pink",                // 136
    "Noise Pink Filter",         // 137
    "Glide Duration",            // 138
    "Emulation Gain",            // 139
    "DCO-1 Square Gain",         // 140
    "DCO-1 Sub Level",           // 141
    "DCO-2 Square Gain",         // 142
    "DCO-2 Sub Level",           // 143
    "Unused 144",
    "Unused 145",
    "Unused 146",
    "Unused 147",
    "Unused 148",
    "Unused 149",
    // 150..165: arpeggiator and sequencer, B1_INACTIVE in Bristol 0.60.11
    "Unused 150",
    "Unused 151",
    "Unused 152",
    "Unused 153",
    "Unused 154",
    "Unused 155",
    "Unused 156",
    "Unused 157",
    "Unused 158",
    "Unused 159",
    "Unused 160",
    "Unused 161",
    "Unused 162",
    "Unused 163",
    "Unused 164",
    "Unused 165",
    "Unused 166",
    "Unused 167",
    "Unused 168",
    "Unused 169",
    "Unused 170",
    "Unused 171",
    "Unused 172",
    "Unused 173",
    "Unused 174",
    "Unused 175",
    "Unused 176",
    "Unused 177",
    "Unused 178",
    "Unused 179",
    "Unused 180",
    "Unused 181",
    "Unused 182",
    "Unused 183",
    "Unused 184",
    "Unused 185",
    "Unused 186",
    "Unused 187",
    "Unused 188",
    "Unused 189",
    "Unused 190",
    "Unused 191",
    "Unused 192",
    "Reserved Bit-1 Format",    // 193
    "Reserved Bit-99 Format",   // 194
    "Reserved Bit-100 Format",  // 195
    "Reserved Split Join",      // 196
    "Reserved Stereo",          // 197
    "Reserved Peer Memory",     // 198
    "Reserved DCO-2 Wheel Mod", // 199
};
