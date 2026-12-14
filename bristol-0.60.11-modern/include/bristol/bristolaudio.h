
/*
 *  Diverse Bristol audio routines.
 *  Copyright (c) by Nick Copeland <nickycopeland@hotmail.com> 1996,2012
 *  Modified 2026 by the Brisbane project (modernisation); see git history.
 *
 *
 *   This program is free software; you can redistribute it and/or modify
 *   it under the terms of the GNU General Public License as published by
 *   the Free Software Foundation; either version 3 of the License, or
 *   (at your option) any later version.
 *
 *   This program is distributed in the hope that it will be useful,
 *   but WITHOUT ANY WARRANTY; without even the implied warranty of
 *   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *   GNU General Public License for more details.
 *
 *   You should have received a copy of the GNU General Public License
 *   along with this program; if not, see <http://www.gnu.org/licenses/>.
 *
 */

#include "bristolfwd.h"

extern int bristolAudioOpen (char *device, int rate, int count, int flags);
extern void initAudioThread (audioMain *audiomain);
extern int bristolAudioWrite (register float *buf, register int count);
extern int bristolAudioStart (void);
extern int bristolAudioRead (register float *buf, register int count);
extern int bristolAudioClose (void);
extern int doAudioOps (audioMain *audiomain, float *outbuf, float *startbuf);
extern void freeSoundAlgo (Baudio *baudio, int algo, bristolSound **sound);

extern int bristolOPprint (bristolOP *operator);

