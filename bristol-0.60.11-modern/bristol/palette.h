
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

/*
 * Palette consists of three sections. We have a set of global operators which
 * will affect any given audio stream, and we have a set of algorithms, which
 * will sequence the operators according to any desired method, and produce a
 * synthesiser.
 * Finally we have a set of effects processors for a final output stage. These
 * can potentially be mixed into any given voice, but would then need to be 
 * define in the palette as well as the FX lists.
 */

#ifndef PALETTE_H
#define PALETTE_H

/*
 * Effects operators.
 */
extern bristolOP *leslieinit (bristolOP **operator, int index, int samplerate, int samplecount);

/*
 * Synth operators
 */
/* bristolinit(): declared but never defined, removed */
extern bristolOP *noiseinit (bristolOP **operator, int index, int samplerate, int samplecount);
extern bristolOP *dcoinit (bristolOP **operator, int index, int samplerate, int samplecount);
extern bristolOP *envinit (bristolOP **operator, int index, int samplerate, int samplecount);
extern bristolOP *dcainit (bristolOP **operator, int index, int samplerate, int samplecount);
extern bristolOP *filterinit (bristolOP **operator, int index, int samplerate, int samplecount);
extern bristolOP *hammondinit (bristolOP **operator, int index, int samplerate, int samplecount);
extern bristolOP *resinit (bristolOP **operator, int index, int samplerate, int samplecount);
extern bristolOP *prophetdcoinit (bristolOP **operator, int index, int samplerate, int samplecount);
extern bristolOP *dxopinit (bristolOP **operator, int index, int samplerate, int samplecount);
extern bristolOP *hpfinit (bristolOP **operator, int index, int samplerate, int samplecount);
extern bristolOP *junodcoinit (bristolOP **operator, int index, int samplerate, int samplecount);
extern bristolOP *chorusinit (bristolOP **operator, int index, int samplerate, int samplecount);
extern bristolOP *vchorusinit (bristolOP **operator, int index, int samplerate, int samplecount);
extern bristolOP *filter2init (bristolOP **operator, int index, int samplerate, int samplecount);
extern bristolOP *expdcoinit (bristolOP **operator, int index, int samplerate, int samplecount);
extern bristolOP *lfoinit (bristolOP **operator, int index, int samplerate, int samplecount);
extern bristolOP *voxdcoinit (bristolOP **operator, int index, int samplerate, int samplecount);
extern bristolOP *sdcoinit (bristolOP **operator, int index, int samplerate, int samplecount);
extern bristolOP *arpdcoinit (bristolOP **operator, int index, int samplerate, int samplecount);
extern bristolOP *ringmodinit (bristolOP **operator, int index, int samplerate, int samplecount);
extern bristolOP *eswitchinit (bristolOP **operator, int index, int samplerate, int samplecount);
extern bristolOP *reverbinit (bristolOP **operator, int index, int samplerate, int samplecount);
extern bristolOP *followerinit (bristolOP **operator, int index, int samplerate, int samplecount);
extern bristolOP *aksdcoinit (bristolOP **operator, int index, int samplerate, int samplecount);
extern bristolOP *aksenvinit (bristolOP **operator, int index, int samplerate, int samplecount);
extern bristolOP *aksreverbinit (bristolOP **operator, int index, int samplerate, int samplecount);
extern bristolOP *aksfilterinit (bristolOP **operator, int index, int samplerate, int samplecount);
extern bristolOP *hammondchorusinit (bristolOP **operator, int index, int samplerate, int samplecount);
extern bristolOP *quantuminit (bristolOP **operator, int index, int samplerate, int samplecount);
extern bristolOP *bit1oscinit (bristolOP **operator, int index, int samplerate, int samplecount);
extern bristolOP *cs80oscinit (bristolOP **operator, int index, int samplerate, int samplecount);
extern bristolOP *cs80envinit (bristolOP **operator, int index, int samplerate, int samplecount);
extern bristolOP *trilogyoscinit (bristolOP **operator, int index, int samplerate, int samplecount);
extern bristolOP *env5stageinit (bristolOP **operator, int index, int sr, int samplecount);
extern bristolOP *nroinit (bristolOP **operator, int index, int samplerate, int samplecount);

struct bristolPalette {
	bristolOP * (*initialise)(bristolOP **, int, int, int);
} bristolPalette[BRISTOL_SYNTHCOUNT] = {
	{dcoinit},
	{envinit},
	{dcainit},
	{filterinit},
	{noiseinit},
	{hammondinit},
	{resinit},
	{leslieinit},
	{prophetdcoinit}, /* 8 */
	{dxopinit},
	{hpfinit},
	{junodcoinit},
	{chorusinit},
	{vchorusinit},
	{filter2init},
	{expdcoinit},
	{lfoinit}, /* 16 */
	{voxdcoinit},
	{sdcoinit},
	{arpdcoinit},
	{ringmodinit},
	{eswitchinit},
	{reverbinit},
	{followerinit},
	{aksdcoinit}, /* 24 */
	{aksenvinit},
	{aksreverbinit},
	{aksfilterinit},
	{hammondchorusinit},
	{quantuminit}, /* This will be the "quantum" grain generator */
	{bit1oscinit},
	{cs80oscinit},
	{cs80envinit}, /* 32 - now to use the env5stage init */
	{trilogyoscinit},
	{env5stageinit},
	{nroinit},
	{NULL},
	{NULL},
	{NULL},
	{NULL},
	{NULL},
	{NULL},
	{NULL},
	{NULL},
	{NULL},
	{NULL},
	{NULL},
	{NULL},
	{NULL},
	{NULL},
	{NULL},
	{NULL},
	{NULL},
	{NULL},
	{NULL},
	{NULL},
	{NULL},
	{NULL},
	{NULL},
	{NULL},
	{NULL},
	{NULL},
	{NULL},
	{NULL}
};

/*
 * Synth algorithms
 */
extern int bristolMMInit (audioMain *audiomain, Baudio *baudio);
extern int bristolHammondInit (audioMain *audiomain, Baudio *baudio);
extern int bristolProphetInit (audioMain *audiomain, Baudio *baudio);
extern int bristolProphet52Init (audioMain *audiomain, Baudio *baudio);
extern int bristolDXInit (audioMain *audiomain, Baudio *baudio);
extern int bristolRhodesInit (audioMain *audiomain, Baudio *baudio);
extern int bristolJunoInit (audioMain *audiomain, Baudio *baudio);
extern int bristolExpInit (audioMain *audiomain, Baudio *baudio);
extern int bristolHammondB3Init (audioMain *audiomain, Baudio *baudio);
extern int bristolVoxInit (audioMain *audiomain, Baudio *baudio);
extern int bristolSamplerInit (audioMain *audiomain, Baudio *baudio);
extern int bristolMixerInit (audioMain *audiomain, Baudio *baudio);
extern int bristolOBXInit (audioMain *audiomain, Baudio *baudio);
/* bristolOBXaInit(): declared but never defined, removed */
extern int bristolPolyInit (audioMain *audiomain, Baudio *baudio);
extern int bristolPoly6Init (audioMain *audiomain, Baudio *baudio);
extern int bristolAxxeInit (audioMain *audiomain, Baudio *baudio);
extern int bristolOdysseyInit (audioMain *audiomain, Baudio *baudio);
extern int bristolMemoryMoogInit (audioMain *audiomain, Baudio *baudio);
extern int bristolArp2600Init (audioMain *audiomain, Baudio *baudio);
extern int bristolAksInit (audioMain *audiomain, Baudio *baudio);
extern int bristolSolinaInit (audioMain *audiomain, Baudio *baudio);
extern int bristolRoadrunnerInit (audioMain *audiomain, Baudio *baudio);
extern int bristolGranularInit (audioMain *audiomain, Baudio *baudio);
extern int bristolMg1Init (audioMain *audiomain, Baudio *baudio);
extern int bristolVoxM2Init (audioMain *audiomain, Baudio *baudio);
extern int bristolJupiterInit (audioMain *audiomain, Baudio *baudio);
extern int bristolBitoneInit (audioMain *audiomain, Baudio *baudio);
extern int bristolCs80Init (audioMain *audiomain, Baudio *baudio);
extern int bristolPro1Init (audioMain *audiomain, Baudio *baudio);
extern int bristolSonic6Init (audioMain *audiomain, Baudio *baudio);
extern int bristolTrilogyInit (audioMain *audiomain, Baudio *baudio);
extern int bristolTrilogyODCInit (audioMain *audiomain, Baudio *baudio);
extern int bristolPoly800Init (audioMain *audiomain, Baudio *baudio);
extern int bristolBme700Init (audioMain *audiomain, Baudio *baudio);
extern int bristolBassMakerInit (audioMain *audiomain, Baudio *baudio);
extern int bristolSidInit (audioMain *audiomain, Baudio *baudio);

struct bristolAlgos {
	int (*initialise)(audioMain *, Baudio *);
	char *name;
} bristolAlgos[BRISTOL_SYNTHCOUNT] = {
	{bristolMMInit, "mini"},
	{bristolHammondInit, "hammond"},
	{bristolProphetInit, "prophet"},
	{bristolDXInit, "dx"},
	{bristolJunoInit, "juno"},
	{bristolExpInit, "explorer"},
	{bristolHammondB3Init, "hammondB3"},
	{bristolVoxInit, "vox"},
	{bristolRhodesInit, "dx"},
	{bristolSamplerInit, NULL},
	{bristolMixerInit, NULL},
	{NULL, NULL},
	{NULL, NULL},
	{NULL, NULL},
	{bristolProphet52Init, "prophet52"}, /* Uses Prophet algorithm with added FX. */
	{bristolOBXInit, "obx"}, /* Used by OB-X and two for OB-Xa */
	{NULL, NULL}, /* THis was for the OBXA? */
	{NULL, NULL},
	{bristolPolyInit, "mono"},
	{bristolPoly6Init, "poly"},
	{bristolAxxeInit, "axxe"},
	{bristolOdysseyInit, "odyssey"},
	{bristolMemoryMoogInit, "memoryMoog"},
	{bristolArp2600Init, "arp2600"},
	{bristolAksInit, "aks"},
	{NULL, NULL}, /* Will be MS-20 */
	{bristolSolinaInit, "solina"},
	{bristolRoadrunnerInit, "roadrunner"},
	{bristolGranularInit, "granular"},
	{bristolMg1Init, "realistic"},
	{bristolVoxM2Init, "voxM2"},
	{bristolJupiterInit, "jupiter8"},
	{bristolBitoneInit, "bitone"},
	{NULL, NULL}, /* Will be Master Keyboard */
	{bristolCs80Init, "cs80"},
	{bristolPro1Init, "pro1"},
	{bristolExpInit, "explorer"},
	{bristolSonic6Init, "sonic6"},
	{bristolTrilogyInit, "trilogy"},
	{bristolTrilogyODCInit, "trilogyODC"},
	{NULL, "stratus"}, /* Is the trilogy */
	{bristolPoly800Init, "poly800"},
	{bristolBme700Init, "bme700"},
	{bristolBassMakerInit, "bassmaker"},
	{bristolSidInit, "sid"},
	{NULL, NULL},
	{NULL, NULL},
	{NULL, NULL},
	{NULL, NULL},
	{NULL, NULL},
	{NULL, NULL},
	{NULL, NULL},
	{NULL, NULL},
	{NULL, NULL},
	{NULL, NULL},
	{NULL, NULL},
	{NULL, NULL},
	{NULL, NULL},
	{NULL, NULL},
	{NULL, NULL},
	{NULL, NULL},
	{NULL, NULL},
	{NULL, NULL},
	{NULL, NULL}
};

void
newPalette(void)
{
	/*
	 * This is defined in fatboy headers, here we only have a null call
	 */
}

struct bristolEffects {
	bristolOP * (*initialise)(bristolOP **, int, int, int);
} bristolEffects[BRISTOL_SYNTHCOUNT] = {
	{leslieinit},
	{NULL},
	{NULL},
	{NULL},
	{NULL},
	{NULL},
	{NULL},
	{NULL},
	{NULL},
	{NULL},
	{NULL},
	{NULL},
	{NULL},
	{NULL},
	{NULL},
	{NULL}
};

#endif

