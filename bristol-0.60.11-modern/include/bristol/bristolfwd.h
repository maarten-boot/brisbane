/*
 *  Forward declarations of the main Bristol types, so that headers can carry
 *  full function prototypes (required by C23 / gcc >= 15) without depending
 *  on the include order. C11 allows repeating an identical typedef.
 *
 *  Copyright (c) 2026 Brisbane contributors (modernisation of Bristol 0.60.11
 *  by Nick Copeland).
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 3 of the License, or
 *  (at your option) any later version.
 */
#ifndef BRISTOL_FWD_H
#define BRISTOL_FWD_H

typedef struct BristolOPParams bristolOPParams;
typedef struct BristolVoice bristolVoice;
typedef struct BristolSound bristolSound;
typedef struct BristolOP bristolOP;
typedef struct BAudio Baudio;
typedef struct AudioMain audioMain;
typedef struct BristolMidiMsg bristolMidiMsg;
typedef struct DuplexDev duplexDev;

#endif /* BRISTOL_FWD_H */
