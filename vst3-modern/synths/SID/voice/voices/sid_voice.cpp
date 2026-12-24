/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// sid_voice.cpp - see sid_voice.h. Transcription of Bristol
// 0.60.11 bristol/bristolsid1.c over the verbatim chip
// emulator in ../chip/sid.c. Function/flag names follow the
// original (bristolsid1.h) so the two can be diffed by eye.
#include "sid_voice.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

extern "C"
{
#include "../chip/bristolsid.h"
    // bristolmalloc/bristolfree: Bristol's allocator seam used by
    // the verbatim chip code; plain malloc/free in the plugin.
    // Brisbane P3.2: int, as Bristol's own bristolmalloc() and the prototype in
    // the modernised sid.c (was size_t: mismatched C linkage signature).
    void* bristolmalloc(int size)
    {
        return std::malloc(static_cast<size_t>(size));
    }
    void bristolfree(void* p)
    {
        std::free(p);
    }
}

namespace {
constexpr int AUD_SID = 0;
constexpr int MOD_SID = 1;
constexpr int kAttack = 0, kDecay = 1, kSustain = 2, kRelease = 3;
constexpr int kVoiceOffset[3] = {0, 7, 14};
constexpr int kKeyMono = 0, kKeyPoly1 = 1, kKeyPoly2 = 2;
constexpr int kKeyPoly3 = 3, kKeyPoly4 = 4;
constexpr unsigned int S_MOD_LFO_V1_PW = 0x00000001;
constexpr unsigned int S_MOD_LFO_V2_PW = 0x00000002;
constexpr unsigned int S_MOD_LFO_V3_PW = 0x00000004;
constexpr unsigned int S_MOD_LFO_V1_FREQ = 0x00000008;
constexpr unsigned int S_MOD_LFO_V2_FREQ = 0x00000010;
constexpr unsigned int S_MOD_LFO_V3_FREQ = 0x00000020;
constexpr unsigned int S_MOD_LFO_FILTER = 0x00000040;
constexpr unsigned int S_MOD_ENV_V1_PW = 0x00010000;
constexpr unsigned int S_MOD_ENV_V2_PW = 0x00020000;
constexpr unsigned int S_MOD_ENV_V3_PW = 0x00040000;
constexpr unsigned int S_MOD_ENV_V1_FREQ = 0x00080000;
constexpr unsigned int S_MOD_ENV_V2_FREQ = 0x00100000;
constexpr unsigned int S_MOD_ENV_V3_FREQ = 0x00200000;
constexpr unsigned int S_MOD_ENV_FILTER = 0x00400000;
constexpr unsigned int S_MOD_T_LFO_RATE = 0x02000000;
constexpr unsigned int S_MOD_T_LFO_DEPTH = 0x04000000;
constexpr unsigned int S_MOD_T_ENV_DEPTH = 0x08000000;
constexpr unsigned int S_MOD_NOISE = 0x10000000;
constexpr unsigned int S_MOD_PITCH = 0x20000000;
constexpr unsigned int S_MOD_LFO_DEPTH = 0x40000000;
constexpr unsigned int S_MOD_ENV_DEPTH = 0x80000000;
constexpr unsigned int B_SID_E_GATE_V1 = 0x00000001;
constexpr unsigned int B_SID_E_GATE_V2 = 0x00000002;
constexpr unsigned int B_SID_E_GATE_V3 = 0x00000004;
constexpr unsigned int B_SID_ARPEG_TRIG = 0x01000000;
constexpr unsigned int B_SID_ARPEG_WAVE = 0x02000000;
constexpr int B_SID_NEW = 0x01, B_SID_TRIG = 0x02;
constexpr int B_SID_REL = 0x04, B_SID_RENEW = 0x08;
const double kNoteDiff = std::pow(2.0, 1.0 / 12.0); // baudio->note_diff

// Device -> sidController operator (brightonSID.c dispatch
// table); -1 = dummy/shadow device, no engine message.
// Mode buttons 69..73 and LFO wave 76..79 are handled in
// update() (sidMode/sidLFOWave send derived values).
int deviceOperator(int dev)
{
    if (dev >= 0 && dev < 16)
    {
        return 10 + dev;
    }
    if (dev >= 20 && dev < 36)
    {
        return 30 + (dev - 20);
    }
    if (dev >= 40 && dev < 56)
    {
        return 50 + (dev - 40);
    }
    if (dev >= 60 && dev < 67)
    {
        return 70 + (dev - 60);
    }
    if (dev == 67)
    {
        return 2; // VCF-Multi
    }
    if (dev == 68)
    {
        return 3; // MasterVolume
    }
    if (dev == 74)
    {
        return 77; // LFO-Rate
    }
    if (dev == 75)
    {
        return 78; // LFO-Depth
    }
    if (dev >= 80 && dev < 87)
    {
        return 79 + (dev - 80);
    }
    if (dev == 87)
    {
        return 101;
    }
    if (dev == 88)
    {
        return 102;
    }
    if (dev >= 95 && dev < 99)
    {
        return 89 + (dev - 95);
    }
    if (dev >= 99 && dev < 102)
    {
        return 86 + (dev - 99);
    }
    if (dev >= 102 && dev < 107)
    {
        return 93 + (dev - 102);
    }
    if (dev == 107)
    {
        return 103;
    }
    if (dev == 111)
    {
        return 100; // mods pitch select
    }
    if (dev == 112)
    {
        return 98; // mods LFO select
    }
    if (dev == 113)
    {
        return 99; // mods ENV select
    }
    if (dev == 115)
    {
        return 6; // Arpeg-Rate
    }
    if (dev == 116)
    {
        return 7; // Arpeg-Trig
    }
    if (dev == 117)
    {
        return 8; // Arpeg-Scan
    }
    return -1;
}
// Brighton locations to=1 devices send value*16383; stepped
// devices (to 15/24) send the raw integer. Engine value is
// that /16384, ivalue = value*16384 (sidController).
bool deviceStepped(int dev)
{
    const int m = dev % 20;
    if (dev < 60 && (m == 6 || m >= 12))
    {
        return true; // transpose, ADSR
    }
    if (dev == 64 || dev == 68)
    {
        return true; // res, volume
    }
    if (dev >= 102 && dev < 106)
    {
        return true; // mod env ADSR
    }
    return false;
}
} // namespace

SidVoice::Params::Params()
{
    // sidney11.mem verbatim (new-format memory, device
    // 109 = 1: mode button 72 = Arpeg1, as shipped).
    d = {
        0.0f,
        1.0f,
        0.0f,
        1.0f,
        0.26356860995292664f,
        0.5f,
        0.0f,
        0.0f,
        0.0f,
        0.0f,
        0.0f,
        1.0f,
        0.0f,
        10.0f,
        12.0f,
        10.0f,
        0.0f,
        0.0f,
        0.0f,
        0.0f,
        0.0f,
        0.0f,
        1.0f,
        0.0f,
        0.26356860995292664f,
        0.5f,
        12.0f,
        0.0f,
        0.0f,
        0.0f,
        0.0f,
        1.0f,
        1.0f,
        10.0f,
        12.0f,
        2.0f,
        0.0f,
        0.0f,
        0.0f,
        0.0f,
        0.0f,
        0.0f,
        0.0f,
        1.0f,
        0.26356860995292664f,
        0.5f,
        0.0f,
        0.0f,
        0.0f,
        0.0f,
        0.0f,
        1.0f,
        0.0f,
        10.0f,
        12.0f,
        10.0f,
        0.0f,
        0.0f,
        0.0f,
        0.0f,
        1.0f,
        0.0f,
        1.0f,
        0.09155616164207458f,
        1.0f,
        0.5786512494087219f,
        1.0f,
        1.0f,
        9.0f,
        0.0f,
        0.0f,
        0.0f,
        1.0f,
        0.0f,
        0.46409544348716736f,
        0.20419101417064667f,
        0.0f,
        1.0f,
        0.0f,
        0.0f,
        1.0f,
        0.0f,
        0.0f,
        0.0f,
        0.0f,
        0.0f,
        0.0f,
        0.0f,
        0.0f,
        0.0f,
        0.0f,
        0.0f,
        0.0f,
        0.0f,
        0.0f,
        0.0f,
        0.0f,
        0.0f,
        1.0f,
        0.0f,
        0.0f,
        0.0f,
        10.0f,
        3.0f,
        2.0f,
        2.0f,
        1.0f,
        0.0f,
        0.0f,
        1.0f,
        0.5049999952316284f,
        0.0f,
        1.0f,
        0.0f,
        0.0f,
        0.5f,
        1.0f,
        0.0f,
    };
}

SidVoice::SidVoice()
{
    initChips();
}
SidVoice::~SidVoice()
{
    destroyChips();
}

void SidVoice::destroyChips()
{
    // bristolSidDestroy()
    if (sidid_[MOD_SID] >= 0)
    {
        sid_IO(sidid_[MOD_SID], B_SID_DESTROY, 0);
    }
    if (sidid_[AUD_SID] >= 0)
    {
        sid_IO(sidid_[AUD_SID], B_SID_DESTROY, 0);
    }
    sidid_[MOD_SID] = sidid_[AUD_SID] = -1;
}

void SidVoice::initChips()
{
    // bristolSidInit() chip setup, verbatim values.
    sidid_[AUD_SID] = (int) sid_IO(-1, B_SID_INIT, (float) sampleRate_);
    sidid_[MOD_SID] = (int) sid_IO(-1, B_SID_INIT, (float) sampleRate_);
    std::memset(sidreg_, 0, sizeof(sidreg_));
    sidreg_[AUD_SID][B_SID_FILT_M_VOL] = 0x0f;

    sid_register(sidid_[MOD_SID], B_SID_V2_CONTROL, B_SID_V_TEST);
    sid_register(sidid_[MOD_SID], B_SID_V3_CONTROL, B_SID_V_GATE | B_SID_V_SQUARE);
    sid_register(sidid_[MOD_SID], B_SID_V1_ATT_DEC, 0x07);
    sid_register(sidid_[MOD_SID], B_SID_V1_SUS_REL, 0xff);
    sid_register(sidid_[MOD_SID], B_SID_V1_CONTROL, B_SID_V_GATE | B_SID_V_NOISE);
    sid_register(sidid_[MOD_SID], B_SID_FILT_RES_F, 0);
    sidreg_[MOD_SID][B_SID_FILT_M_VOL] = B_SID_F_3_OFF | 0x0f;
    sid_register(sidid_[MOD_SID], B_SID_FILT_M_VOL, B_SID_F_3_OFF | 0x0e);

    sid_IO(sidid_[AUD_SID], B_SID_SN_LEAKAGE, 0.1f);
    sid_IO(sidid_[AUD_SID], B_SID_SN_RATIO, 0.06f);
    sid_IO(sidid_[AUD_SID], B_SID_DETUNE, 40); // cents
    sid_IO(sidid_[AUD_SID], B_SID_DC_BIAS, 0.3f);
    sid_IO(sidid_[AUD_SID], B_SID_OBERHEIM, 0.3f);
    sid_IO(sidid_[AUD_SID], B_SID_DETUNE, 0); // baudio->detune (0)

    sid_IO(sidid_[MOD_SID], B_SID_SN_LEAKAGE, 0.0f);
    sid_IO(sidid_[MOD_SID], B_SID_SN_RATIO, 0.9f);
    sid_IO(sidid_[MOD_SID], B_SID_DETUNE, 0);
    sid_IO(sidid_[MOD_SID], B_SID_DC_BIAS, 0.5f);
    sid_IO(sidid_[MOD_SID], B_SID_OBERHEIM, 0.0f);
    sid_IO(sidid_[MOD_SID], B_SID_GAIN, 5.0f);

    paramsValid_ = false; // force full dispatch on next update
}

void SidVoice::setSampleRate(double sr)
{
    if (sr > 0.0 && std::abs(sr - sampleRate_) > 0.5)
    {
        sampleRate_ = sr;
        destroyChips();
        initChips();
    }
    else if (sr > 0.0)
    {
        sampleRate_ = sr;
    }
}

// ---- sidController helpers (sidadsr/sidcutoff/sidres/
// sidvolume/sidpw/sidflag), transcribed ----
namespace {
struct Chip
{
    int* sidid;
    unsigned char (*sidreg)[32];
    int* pw;
    void adsr(int id, int reg, int off, int v)
    {
        switch (reg)
        {
            case kAttack:
                sidreg[id][off + B_SID_V1_ATT_DEC] = (sidreg[id][off + B_SID_V1_ATT_DEC] & 0x0f) | ((v << 4) & 0x0f0);
                sid_register(sidid[id], off + B_SID_V1_ATT_DEC, sidreg[id][off + B_SID_V1_ATT_DEC]);
                break;
            case kDecay:
                sidreg[id][off + B_SID_V1_ATT_DEC] = (sidreg[id][off + B_SID_V1_ATT_DEC] & 0xf0) | (v & 0x0f);
                sid_register(sidid[id], off + B_SID_V1_ATT_DEC, sidreg[id][off + B_SID_V1_ATT_DEC]);
                break;
            case kSustain:
                sidreg[id][off + B_SID_V1_SUS_REL] = (sidreg[id][off + B_SID_V1_SUS_REL] & 0x0f) | ((v << 4) & 0x0f0);
                sid_register(sidid[id], off + B_SID_V1_SUS_REL, sidreg[id][off + B_SID_V1_SUS_REL]);
                break;
            case kRelease:
                sidreg[id][off + B_SID_V1_SUS_REL] = (sidreg[id][off + B_SID_V1_SUS_REL] & 0xf0) | (v & 0x0f);
                sid_register(sidid[id], off + B_SID_V1_SUS_REL, sidreg[id][off + B_SID_V1_SUS_REL]);
                break;
        }
    }
    void cutoff(int id, int v)
    {
        sidreg[id][B_SID_FILT_LO] = v & 0x07;
        sidreg[id][B_SID_FILT_HI] = v >> 3;
        sid_register(sidid[id], B_SID_FILT_LO, sidreg[id][B_SID_FILT_LO]);
        sid_register(sidid[id], B_SID_FILT_HI, sidreg[id][B_SID_FILT_HI]);
    }
    void res(int id, int v)
    {
        sidreg[id][B_SID_FILT_RES_F] = ((v << 4) & 0x0f0) | (sidreg[id][B_SID_FILT_RES_F] & 0x0f);
        sid_register(sidid[id], B_SID_FILT_RES_F, sidreg[id][B_SID_FILT_RES_F]);
    }
    void volume(int id, int v)
    {
        sidreg[id][B_SID_FILT_M_VOL] = (v & 0x0f) | (sidreg[id][B_SID_FILT_M_VOL] & 0xf0);
        sid_register(sidid[id], B_SID_FILT_M_VOL, sidreg[id][B_SID_FILT_M_VOL]);
    }
    void pwReg(int id, int reg, int v)
    {
        sidreg[id][reg] = v & 0xff;
        sidreg[id][reg + 1] = (v >> 8) & 0x0f;
        sid_register(sidid[id], (unsigned char) reg, sidreg[id][reg]);
        sid_register(sidid[id], (unsigned char) (reg + 1), sidreg[id][reg + 1]);
        pw[id] = v & 0x0fff; // Bristol indexes pw by chip id
    }
    void flag(int id, int reg, int bit, int v)
    {
        if (v == 0)
        {
            sidreg[id][reg] &= ~bit;
        }
        else
        {
            sidreg[id][reg] |= bit;
        }
        sid_register(sidid[id], (unsigned char) reg, sidreg[id][reg]);
    }
};
} // namespace

void SidVoice::clearVoices()
{
    Chip c{sidid_, sidreg_, pw_};
    flags_ &= ~(B_SID_E_GATE_V1 | B_SID_E_GATE_V2 | B_SID_E_GATE_V3);
    c.flag(AUD_SID, B_SID_V1_CONTROL, B_SID_V_GATE, 0);
    c.flag(AUD_SID, B_SID_V2_CONTROL, B_SID_V_GATE, 0);
    c.flag(AUD_SID, B_SID_V3_CONTROL, B_SID_V_GATE, 0);
    c.flag(MOD_SID, B_SID_V3_CONTROL, B_SID_V_GATE, 0);
    ckey_[0] = ckey_[1] = ckey_[2] = 0;
    ccount_ = 0;
}

// sidController(), operator 126 only. value/ivalue as Bristol.
void SidVoice::controller(int oper, float value, int ivalue)
{
    Chip c{sidid_, sidreg_, pw_};
    switch (oper)
    {
        case 2:
            c.flag(AUD_SID, B_SID_CONTROL, B_SID_C_MULTI_V, ivalue);
            break;
        case 3:
            c.volume(AUD_SID, ivalue);
            break;
        case 5: // key assignment mode
            keymode_ = ivalue;
            clearVoices();
            break;
        case 6: // arpeggiator speed (samples between steps)
            arpegspeed_ = 800 + (int) (value * value * sampleRate_ / 4);
            break;
        case 7:
            if (ivalue == 0)
            {
                flags_ &= ~B_SID_ARPEG_TRIG;
            }
            else
            {
                flags_ |= B_SID_ARPEG_TRIG;
            }
            break;
        case 8:
            if (ivalue == 0)
            {
                flags_ &= ~B_SID_ARPEG_WAVE;
            }
            else
            {
                flags_ |= B_SID_ARPEG_WAVE;
            }
            break;
        default:
            break;
    }
    // Voices: operators 10..25 / 30..45 / 50..65.
    for (int v = 0; v < 3; ++v)
    {
        const int base = 10 + v * 20;
        if (oper < base || oper > base + 15)
        {
            continue;
        }
        const int off = kVoiceOffset[v];
        const int ctrl = off + B_SID_V1_CONTROL;
        switch (oper - base)
        {
            case 0:
                c.flag(AUD_SID, ctrl, B_SID_V_NOISE, ivalue);
                break;
            case 1:
                c.flag(AUD_SID, ctrl, B_SID_V_TRI, ivalue);
                break;
            case 2:
                c.flag(AUD_SID, ctrl, B_SID_V_RAMP, ivalue);
                break;
            case 3:
                c.flag(AUD_SID, ctrl, B_SID_V_SQUARE, ivalue);
                break;
            case 4:
                c.pwReg(AUD_SID, off + B_SID_V1_PW_LO, ivalue >> 2);
                break;
            case 5: // tune, +-1 semitone
                tune_[v] = 1.0f + (float) (kNoteDiff - 1) * (value * 2 - 1);
                if (ckey_[v] != 0)
                {
                    assignVoice(v, 0);
                }
                break;
            case 6: // transpose, semitones
                transpose_[v] = std::pow((float) kNoteDiff, (float) ivalue);
                if (ckey_[v] != 0)
                {
                    assignVoice(v, 0);
                }
                break;
            case 7: // glide
                glide_[v] = (int) (value * value * value * 5 * sampleRate_ / 16);
                break;
            case 8:
                c.flag(AUD_SID, ctrl, B_SID_V_RINGMOD, ivalue);
                break;
            case 9:
                c.flag(AUD_SID, ctrl, B_SID_V_SYNC, ivalue);
                break;
            case 10: // mute: TEST for V1/V2, 3-OFF for V3
                if (v < 2)
                {
                    c.flag(AUD_SID, ctrl, B_SID_V_TEST, ivalue);
                }
                else
                {
                    c.flag(AUD_SID, B_SID_FILT_M_VOL, B_SID_F_3_OFF, ivalue);
                }
                break;
            case 11:
                c.flag(AUD_SID, B_SID_FILT_RES_F,
                       v == 0   ? B_SID_F_MIX_V_1
                       : v == 1 ? B_SID_F_MIX_V_2
                                : B_SID_F_MIX_V_3,
                       ivalue);
                break;
            case 12:
                c.adsr(AUD_SID, kAttack, off, ivalue);
                break;
            case 13:
                c.adsr(AUD_SID, kDecay, off, ivalue);
                break;
            case 14:
                c.adsr(AUD_SID, kSustain, off, ivalue);
                break;
            case 15:
                c.adsr(AUD_SID, kRelease, off, ivalue);
                break;
        }
        return;
    }
    switch (oper)
    {
        // Mod waveform (mod SID voice 3)
        case 66:
            c.flag(MOD_SID, B_SID_V3_CONTROL, B_SID_V_SQUARE, ivalue);
            if (value == 0)
            {
                modrouting_ &= ~S_MOD_NOISE;
            }
            else
            {
                modrouting_ |= S_MOD_NOISE;
            }
            break;
        case 67:
            c.flag(MOD_SID, B_SID_V3_CONTROL, B_SID_V_TRI, ivalue);
            if (value != 0)
            {
                modrouting_ &= ~S_MOD_NOISE;
            }
            break;
        case 68:
            c.flag(MOD_SID, B_SID_V3_CONTROL, B_SID_V_RAMP, ivalue);
            if (value != 0)
            {
                modrouting_ &= ~S_MOD_NOISE;
            }
            break;
        case 69:
            c.flag(MOD_SID, B_SID_V3_CONTROL, B_SID_V_SQUARE, ivalue);
            if (value != 0)
            {
                modrouting_ &= ~S_MOD_NOISE;
            }
            break;
        // Filter
        case 70:
            c.flag(AUD_SID, B_SID_FILT_M_VOL, B_SID_F_HP, ivalue);
            break;
        case 71:
            c.flag(AUD_SID, B_SID_FILT_M_VOL, B_SID_F_BP, ivalue);
            break;
        case 72:
            c.flag(AUD_SID, B_SID_FILT_M_VOL, B_SID_F_LP, ivalue);
            break;
        case 73:
            c.cutoff(AUD_SID, (ivalue >> 3) > 2047 ? 2047 : ivalue >> 3);
            break;
        case 74:
            c.res(AUD_SID, ivalue > 15 ? 15 : ivalue);
            break;
        case 75: // VCF-Mix: Oberheim feedforward
            sid_IO(sidid_[AUD_SID], B_SID_OBERHEIM, value);
            break;
        case 76:
            c.flag(AUD_SID, B_SID_CONTROL, B_SID_C_LPF, ivalue);
            break;
        // LFO rate/depth
        case 77:
        {
            const int f = (int) (1.6777216 + value * value * 167.77216);
            sidreg_[MOD_SID][B_SID_V3_FREQ_HI] = f >> 8;
            sidreg_[MOD_SID][B_SID_V3_FREQ_LO] = f & 0xff;
            sid_register(sidid_[MOD_SID], B_SID_V3_FREQ_HI, sidreg_[MOD_SID][B_SID_V3_FREQ_HI]);
            sid_register(sidid_[MOD_SID], B_SID_V3_FREQ_LO, sidreg_[MOD_SID][B_SID_V3_FREQ_LO]);
            break;
        }
        case 78:
            lfogain_ = value;
            break;
        // Mod routing
        case 79:
        case 80:
        case 81:
        case 82:
        case 83:
        case 84:
        case 85:
        case 86:
        case 87:
        case 88:
        case 89:
        case 90:
        case 91:
        case 92:
        {
            static const unsigned int kRoute[14] = {
                S_MOD_LFO_V1_PW,   S_MOD_LFO_V2_PW,   S_MOD_LFO_V3_PW,   S_MOD_LFO_V1_FREQ, S_MOD_LFO_V2_FREQ,
                S_MOD_LFO_V3_FREQ, S_MOD_LFO_FILTER,  S_MOD_ENV_V1_PW,   S_MOD_ENV_V2_PW,   S_MOD_ENV_V3_PW,
                S_MOD_ENV_V1_FREQ, S_MOD_ENV_V2_FREQ, S_MOD_ENV_V3_FREQ, S_MOD_ENV_FILTER};
            if (value == 0)
            {
                modrouting_ &= ~kRoute[oper - 79];
                // Mods write PW/freq/cutoff registers directly
                // (Bristol verbatim); when a route is switched
                // off, restore the panel shadow register so the
                // voice is not stuck at the last modulated
                // value (platform seam; Bristol only recovers
                // when the knob is touched again).
                static const unsigned int kPw[3] = {S_MOD_LFO_V1_PW | S_MOD_ENV_V1_PW,
                                                    S_MOD_LFO_V2_PW | S_MOD_ENV_V2_PW,
                                                    S_MOD_LFO_V3_PW | S_MOD_ENV_V3_PW};
                static const unsigned int kFr[3] = {S_MOD_LFO_V1_FREQ | S_MOD_ENV_V1_FREQ,
                                                    S_MOD_LFO_V2_FREQ | S_MOD_ENV_V2_FREQ,
                                                    S_MOD_LFO_V3_FREQ | S_MOD_ENV_V3_FREQ};
                for (int v = 0; v < 3; ++v)
                {
                    const int off = kVoiceOffset[v];
                    if ((kRoute[oper - 79] & kPw[v]) && !(modrouting_ & kPw[v]))
                    {
                        sid_register(sidid_[AUD_SID], off + B_SID_V1_PW_LO, sidreg_[AUD_SID][off + B_SID_V1_PW_LO]);
                        sid_register(sidid_[AUD_SID], off + B_SID_V1_PW_HI, sidreg_[AUD_SID][off + B_SID_V1_PW_HI]);
                    }
                    if ((kRoute[oper - 79] & kFr[v]) && !(modrouting_ & kFr[v]) && ckey_[v] != 0)
                    {
                        assignVoice(v, 0);
                    }
                }
                if ((kRoute[oper - 79] & (S_MOD_LFO_FILTER | S_MOD_ENV_FILTER)) &&
                    !(modrouting_ & (S_MOD_LFO_FILTER | S_MOD_ENV_FILTER)))
                {
                    sid_register(sidid_[AUD_SID], B_SID_FILT_LO, sidreg_[AUD_SID][B_SID_FILT_LO]);
                    sid_register(sidid_[AUD_SID], B_SID_FILT_HI, sidreg_[AUD_SID][B_SID_FILT_HI]);
                }
            }
            else
            {
                modrouting_ |= kRoute[oper - 79];
            }
            break;
        }
        // Mod env ADSR on mod SID voice 3. Panel order is
        // Attack/Sustain/Decay/Release (devices 102..105 ->
        // operators 93..96), controller order A/D/S/R: the
        // Sustain and Decay sliders are swapped, as in Bristol.
        case 93:
            c.adsr(MOD_SID, kAttack, kVoiceOffset[2], ivalue);
            break;
        case 94:
            c.adsr(MOD_SID, kDecay, kVoiceOffset[2], ivalue);
            break;
        case 95:
            c.adsr(MOD_SID, kSustain, kVoiceOffset[2], ivalue);
            break;
        case 96:
            c.adsr(MOD_SID, kRelease, kVoiceOffset[2], ivalue);
            break;
        case 97:
            envgain_ = value;
            break;
        case 98:
            if (value == 0)
            {
                modrouting_ &= ~S_MOD_LFO_DEPTH;
            }
            else
            {
                modrouting_ |= S_MOD_LFO_DEPTH;
            }
            break;
        case 99:
            if (value == 0)
            {
                modrouting_ &= ~S_MOD_ENV_DEPTH;
            }
            else
            {
                modrouting_ |= S_MOD_ENV_DEPTH;
            }
            break;
        case 100:
            if (value == 0)
            {
                modrouting_ &= ~S_MOD_PITCH;
            }
            else
            {
                modrouting_ |= S_MOD_PITCH;
            }
            break;
        case 101:
            if (value == 0)
            {
                modrouting_ &= ~S_MOD_T_LFO_RATE;
            }
            else
            {
                modrouting_ |= S_MOD_T_LFO_RATE;
            }
            break;
        case 102:
            if (value == 0)
            {
                modrouting_ &= ~S_MOD_T_LFO_DEPTH;
            }
            else
            {
                modrouting_ |= S_MOD_T_LFO_DEPTH;
            }
            break;
        case 103:
            if (value == 0)
            {
                modrouting_ &= ~S_MOD_T_ENV_DEPTH;
            }
            else
            {
                modrouting_ |= S_MOD_T_ENV_DEPTH;
            }
            break;
        default:
            break;
    }
}

void SidVoice::update(const Params& p)
{
    const bool full = !paramsValid_;
    // Mode first (sidMode): first lit button wins; clearing
    // voices on mode change is Bristol behaviour. Only
    // dispatched when the lit button changes, so holding a
    // mode does not retrigger clearVoices every block.
    int mode = 0;
    for (int i = 0; i < 5; ++i)
    {
        if (p.d[69 + i] > 0.5f)
        {
            mode = i;
            break;
        }
    }
    if (full || mode != keymode_)
    {
        controller(5, mode / 16384.0f, mode);
    }
    for (int dev = 0; dev < kDevices; ++dev)
    {
        if (dev >= 69 && dev <= 73)
        {
            continue; // mode, above
        }
        if (!full && p.d[dev] == params_.d[dev])
        {
            continue;
        }
        const float raw = p.d[dev];
        if (dev >= 76 && dev <= 79)
        {
            // sidLFOWave: exclusive; dispatch on/off per button
            // (loadMemoryShim sends all four, then forces noise).
            controller(66 + (dev - 76), raw > 0.5f ? 1.0f / 16384 : 0.0f, raw > 0.5f ? 1 : 0);
            continue;
        }
        const int oper = deviceOperator(dev);
        if (oper < 0)
        {
            continue;
        }
        if (deviceStepped(dev))
        {
            controller(oper, raw / 16384.0f, (int) raw);
        }
        else
        {
            controller(oper, raw * 16383.0f / 16384.0f, (int) (raw * 16383.0f));
        }
    }
    if (full && p.d[76] > 0.5f)
    {
        controller(66, 1.0f / 16384, 1); // loadMemoryShim force
    }
    params_ = p;
    paramsValid_ = true;
}

// ---- note logic (sidAssignVoice / sidPoly*NoteLogic /
// sidCheckModTrigger), transcribed ----
void SidVoice::assignVoice(int voice, int flags)
{
    Chip c{sidid_, sidreg_, pw_};
    const int offset = kVoiceOffset[voice];
    if (flags & B_SID_TRIG)
    {
        flags_ |= (voice == 0 ? B_SID_E_GATE_V1 : voice == 1 ? B_SID_E_GATE_V2 : B_SID_E_GATE_V3);
    }
    if (flags & B_SID_REL)
    {
        c.flag(AUD_SID, offset + B_SID_V1_CONTROL, B_SID_V_GATE, 0);
        return;
    }
    c.flag(AUD_SID, offset + B_SID_V1_CONTROL, B_SID_V_GATE, 1);
    const unsigned int nf = freqmap[ckey_[voice] & 127];
    unsigned int modf = (unsigned int) (nf * (tune_[voice] * transpose_[voice]));
    while (modf > 65535)
    {
        modf >>= 1;
    }
    if (glide_[voice] == 0 || (flags & B_SID_RENEW))
    {
        sid_register(sidid_[AUD_SID], offset + B_SID_V1_FREQ_LO, modf & 0x0ff);
        sid_register(sidid_[AUD_SID], offset + B_SID_V1_FREQ_HI, modf >> 8);
        sidreg_[AUD_SID][offset + B_SID_V1_FREQ_LO] = modf & 0x0ff;
        sidreg_[AUD_SID][offset + B_SID_V1_FREQ_HI] = (modf >> 8) & 0x0ff;
        dfreq_[voice] = cfreq_[voice] = (float) modf;
        gliderate_[voice] = 1.0f;
    }
    else
    {
        dfreq_[voice] = (float) modf;
        if (cfreq_[voice] == 0)
        {
            cfreq_[voice] = dfreq_[voice];
        }
        gliderate_[voice] = std::pow((float) M_E, std::log(dfreq_[voice] / cfreq_[voice]) / glide_[voice]);
    }
}

void SidVoice::poly1NoteLogic()
{
    int low = 0, middle = 1, high = 2, i;
    if (ckey_[low] > ckey_[middle])
    {
        std::swap(low, middle);
    }
    if (ckey_[middle] > ckey_[high])
    {
        std::swap(middle, high);
    }
    if (ckey_[low] > ckey_[middle])
    {
        std::swap(low, middle);
    }
    if (ckey_[low] == 0)
    {
        i = middle;
        middle = low;
        low = i; // Bristol: low=middle(old)
    }
    for (i = 1; i < 128; ++i)
    {
        if (key_[i] && localmap_[i] != i)
        {
            if (ccount_ < 3)
            {
                for (int v = 0; v < 3; ++v)
                {
                    if (ckey_[v] == 0)
                    {
                        ckey_[v] = i;
                        lvel_ = velocity_[v] = keyVel_[i];
                        assignVoice(v, B_SID_TRIG);
                        break;
                    }
                }
                ++ccount_;
            }
            else
            {
                ckey_[middle] = i;
                lvel_ = velocity_[middle] = keyVel_[i];
                assignVoice(middle, B_SID_TRIG);
            }
            localmap_[i] = (unsigned char) i;
        }
        else if (!key_[i] && localmap_[i] == i)
        {
            int fv = -1;
            for (int v = 0; v < 3; ++v)
            {
                if (ckey_[v] == i)
                {
                    fv = v;
                    assignVoice(v, B_SID_REL);
                    ckey_[v] = 0;
                    --ccount_;
                    break;
                }
            }
            localmap_[i] = 0;
            if (ccount_ < 0)
            {
                ccount_ = 0;
            }
            if (fv >= 0)
            {
                for (int j = 127; j > 0; --j)
                {
                    if (localmap_[j] > 0 && ckey_[0] != j && ckey_[1] != j && ckey_[2] != j)
                    {
                        ckey_[fv] = j;
                        velocity_[middle] = keyVel_[j];
                        assignVoice(fv, B_SID_RENEW);
                        localmap_[j] = (unsigned char) j;
                        ++ccount_;
                    }
                }
            }
        }
    }
}

// Arpeg1 (high split) / Arpeg2 (low split): voices 1+3 play
// one half duophonically, voice 2 arpeggiates the other half.
void SidVoice::poly3NoteLogic()
{
    int ac = 0;
    std::memset(arpegtable_, 0, sizeof(arpegtable_));
    for (int i = 127; i >= 52; --i)
    {
        if (key_[i] && ac < 16)
        {
            arpegtable_[ac++] = (unsigned short) i;
        }
        localmap_[i] = key_[i] ? (unsigned char) i : 0;
    }
    for (int i = 1; i < 52; ++i)
    {
        if (key_[i])
        {
            if (localmap_[i] != i)
            {
                int voice = 2;
                if (ckey_[0] == 0 || (ckey_[2] != 0 && ckey_[0] > ckey_[2]))
                {
                    voice = 0;
                }
                ckey_[voice] = i;
                lvel_ = velocity_[voice] = keyVel_[i];
                assignVoice(voice, B_SID_TRIG);
                ++ccount_;
                localmap_[i] = (unsigned char) i;
            }
            localmap_[i] = (unsigned char) i;
        }
        else if (localmap_[i] == i)
        {
            if (ckey_[0] == i)
            {
                assignVoice(0, B_SID_REL);
                ckey_[0] = 0;
                --ccount_;
            }
            else if (ckey_[2] == i)
            {
                assignVoice(2, B_SID_REL);
                ckey_[2] = 0;
                --ccount_;
            }
            localmap_[i] = 0;
            if (ccount_ < 0)
            {
                ccount_ = 0;
            }
        }
    }
}

void SidVoice::poly4NoteLogic()
{
    int ac = 0;
    std::memset(arpegtable_, 0, sizeof(arpegtable_));
    for (int i = 1; i < 52; ++i)
    {
        if (key_[i] && ac < 16)
        {
            arpegtable_[ac++] = (unsigned short) i;
        }
        localmap_[i] = key_[i] ? (unsigned char) i : 0;
    }
    for (int i = 127; i >= 52; --i)
    {
        if (key_[i])
        {
            if (localmap_[i] != i)
            {
                int voice = 2;
                if (ckey_[0] == 0 || (ckey_[2] != 0 && ckey_[0] < ckey_[2]))
                {
                    voice = 0;
                }
                ckey_[voice] = i;
                lvel_ = velocity_[voice] = keyVel_[i];
                assignVoice(voice, B_SID_TRIG);
                ++ccount_;
                localmap_[i] = (unsigned char) i;
            }
            localmap_[i] = (unsigned char) i;
        }
        else if (localmap_[i] == i)
        {
            if (ckey_[0] == i)
            {
                assignVoice(0, B_SID_REL);
                ckey_[0] = 0;
                --ccount_;
            }
            else if (ckey_[2] == i)
            {
                assignVoice(2, B_SID_REL);
                ckey_[2] = 0;
                --ccount_;
            }
            localmap_[i] = 0;
            if (ccount_ < 0)
            {
                ccount_ = 0;
            }
        }
    }
}

int SidVoice::checkModTrigger() const
{
    if ((flags_ & (B_SID_E_GATE_V1 | B_SID_E_GATE_V2 | B_SID_E_GATE_V3)) == 0)
    {
        return 0;
    }
    auto voiceHit = [&](int v, unsigned int gate, int mixBit, unsigned int envPw, unsigned int envFreq) {
        return (flags_ & gate) &&
               (((sidreg_[AUD_SID][B_SID_FILT_RES_F] & mixBit) && (modrouting_ & S_MOD_ENV_FILTER)) ||
                (modrouting_ & (envPw | envFreq)));
    };
    switch (keymode_)
    {
        default:
        case kKeyMono:
        case kKeyPoly1:
            return 1;
        case kKeyPoly2:
            if (voiceHit(0, B_SID_E_GATE_V1, B_SID_F_MIX_V_1, S_MOD_ENV_V1_PW, S_MOD_ENV_V1_FREQ))
            {
                return 1;
            }
            if (voiceHit(1, B_SID_E_GATE_V2, B_SID_F_MIX_V_2, S_MOD_ENV_V2_PW, S_MOD_ENV_V2_FREQ))
            {
                return 1;
            }
            if (voiceHit(2, B_SID_E_GATE_V3, B_SID_F_MIX_V_3, S_MOD_ENV_V3_PW, S_MOD_ENV_V3_FREQ))
            {
                return 1;
            }
            break;
        case kKeyPoly3:
        case kKeyPoly4:
            if (voiceHit(0, B_SID_E_GATE_V1, B_SID_F_MIX_V_1, S_MOD_ENV_V1_PW, S_MOD_ENV_V1_FREQ))
            {
                return 1;
            }
            if (voiceHit(2, B_SID_E_GATE_V3, B_SID_F_MIX_V_3, S_MOD_ENV_V3_PW, S_MOD_ENV_V3_FREQ))
            {
                return 1;
            }
            break;
    }
    return 0;
}

// ---- operateOneSid(), transcribed. out[] receives the chip
// analogue output (Bristol leftbuf = this * 32767, then the
// DCA/normalisation stage; render() scales to plugin level).
void SidVoice::operate(int numSamples, float* out)
{
    Chip c{sidid_, sidreg_, pw_};
    int vcount = 0;
    for (int i = 0; i < 127; ++i)
    {
        if (key_[i])
        {
            ++vcount;
        }
    }

    if (keymode_ == kKeyMono)
    {
        if (vcount == 0)
        {
            if (ckey_[0] > 0)
            {
                c.flag(AUD_SID, B_SID_V1_CONTROL, B_SID_V_GATE, 0);
                c.flag(AUD_SID, B_SID_V2_CONTROL, B_SID_V_GATE, 0);
                c.flag(AUD_SID, B_SID_V3_CONTROL, B_SID_V_GATE, 0);
                c.flag(MOD_SID, B_SID_V3_CONTROL, B_SID_V_GATE, 0);
            }
            ckey_[0] = ckey_[1] = ckey_[2] = 0;
            lvel_ = velocity_[0] = velocity_[1] = velocity_[2] = keyVel_[lastKey_ & 127];
        }
        else if (lastKey_ != ckey_[0])
        {
            ckey_[0] = ckey_[1] = ckey_[2] = lastKey_;
            localmap_[lastKey_ & 127] = (unsigned char) lastKey_;
            assignVoice(0, B_SID_NEW | B_SID_TRIG);
            assignVoice(1, B_SID_NEW | B_SID_TRIG);
            assignVoice(2, B_SID_NEW | B_SID_TRIG);
            lvel_ = velocity_[0] = velocity_[1] = velocity_[2] = keyVel_[lastKey_ & 127];
        }
    }
    else if (keymode_ == kKeyPoly1 || keymode_ == kKeyPoly2)
    {
        poly1NoteLogic();
    }
    else if (keymode_ == kKeyPoly3)
    {
        poly3NoteLogic();
    }
    else
    {
        poly4NoteLogic();
    }

    if (modrouting_ & S_MOD_T_LFO_RATE)
    {
        const int tmp3 =
            (int) (((sidreg_[MOD_SID][B_SID_V3_FREQ_HI] << 8) + sidreg_[MOD_SID][B_SID_V3_FREQ_LO]) * lvel_);
        sid_register(sidid_[MOD_SID], B_SID_V3_FREQ_HI, tmp3 >> 8);
        sid_register(sidid_[MOD_SID], B_SID_V3_FREQ_LO, tmp3 & 0x0ff);
    }

    const float cc1 = params_.cc1;
    for (int i = 0; i < numSamples; i += 16)
    {
        const int chunk = std::min(16, numSamples - i);
        if (checkModTrigger())
        {
            c.flag(MOD_SID, B_SID_V3_CONTROL, B_SID_V_GATE, 0);
            modout_ = sid_IO(sidid_[MOD_SID], B_SID_ANALOGUE_IO, 0.0f);
            c.flag(MOD_SID, B_SID_V3_CONTROL, B_SID_V_GATE, 1);
        }
        else
        {
            modout_ = sid_IO(sidid_[MOD_SID], B_SID_ANALOGUE_IO, 0.0f);
        }

        float osc3 = sidreg_[MOD_SID][B_SID_OSC_3_OUT] =
            (unsigned char) sid_register(sidid_[MOD_SID], B_SID_OSC_3_OUT, 0);
        const float env3 = sidreg_[MOD_SID][B_SID_ENV_3_OUT] =
            (unsigned char) sid_register(sidid_[MOD_SID], B_SID_ENV_3_OUT, 0);

        if (modrouting_ & S_MOD_NOISE)
        {
            if (((noisegate_ == 0) && (osc3 > 0)) || ((noisegate_ != 0) && (osc3 == 0)))
            {
                if ((noisesample_ = modout_ * 255) > 255)
                {
                    noisesample_ = 255;
                }
            }
            noisegate_ = osc3;
            osc3 = noisesample_;
        }

        // PW mods
        static const unsigned int kLfoPw[3] = {S_MOD_LFO_V1_PW, S_MOD_LFO_V2_PW, S_MOD_LFO_V3_PW};
        static const unsigned int kEnvPw[3] = {S_MOD_ENV_V1_PW, S_MOD_ENV_V2_PW, S_MOD_ENV_V3_PW};
        static const unsigned int kLfoFreq[3] = {S_MOD_LFO_V1_FREQ, S_MOD_LFO_V2_FREQ, S_MOD_LFO_V3_FREQ};
        static const unsigned int kEnvFreq[3] = {S_MOD_ENV_V1_FREQ, S_MOD_ENV_V2_FREQ, S_MOD_ENV_V3_FREQ};
        for (int v = 0; v < 3; ++v)
        {
            const int off = kVoiceOffset[v];
            if (modrouting_ & (kLfoPw[v] | kEnvPw[v]))
            {
                int tmp3 =
                    sidreg_[AUD_SID][off + B_SID_V1_PW_LO] + ((sidreg_[AUD_SID][off + B_SID_V1_PW_HI] & 0x0f) << 8);
                if (modrouting_ & kLfoPw[v])
                {
                    tmp3 += (int) (osc3 * lfogain_ * 15.0f * (modrouting_ & S_MOD_LFO_DEPTH ? cc1 : 1) *
                                   (modrouting_ & S_MOD_T_LFO_DEPTH ? velocity_[v] : 1));
                }
                if (modrouting_ & kEnvPw[v])
                {
                    tmp3 += (int) (env3 * envgain_ * 15.0f * (modrouting_ & S_MOD_ENV_DEPTH ? cc1 : 1) *
                                   (modrouting_ & S_MOD_T_ENV_DEPTH ? velocity_[v] : 1));
                }
                if (tmp3 > 4095)
                {
                    tmp3 = 4095;
                }
                sid_register(sidid_[AUD_SID], off + B_SID_V1_PW_LO, tmp3 & 0x0ff);
                sid_register(sidid_[AUD_SID], off + B_SID_V1_PW_HI, (tmp3 >> 8) & 0x0f);
            }
        }

        // Pitch: only with mods Pitch select (Bristol verbatim);
        // mod wheel then also bends.
        float pitch = params_.pitchWheel;
        if (modrouting_ & S_MOD_PITCH)
        {
            if ((pitch += (cc1 - 0.5f) * 2) != 0)
            {
                pitch = std::pow((float) kNoteDiff, pitch * 2);
                for (int v = 0; v < 3; ++v)
                {
                    const int off = kVoiceOffset[v];
                    int tmp3 = (int) cfreq_[v];
                    if ((tmp3 = (int) (tmp3 * pitch)) > 65535)
                    {
                        tmp3 = 65535;
                    }
                    sid_register(sidid_[AUD_SID], off + B_SID_V1_FREQ_LO,
                                 sidreg_[AUD_SID][off + B_SID_V1_FREQ_LO] = tmp3 & 0x0ff);
                    sid_register(sidid_[AUD_SID], off + B_SID_V1_FREQ_HI,
                                 sidreg_[AUD_SID][off + B_SID_V1_FREQ_HI] = tmp3 >> 8);
                }
            }
        }

        // Freq mods
        for (int v = 0; v < 3; ++v)
        {
            const int off = kVoiceOffset[v];
            if (modrouting_ & (kLfoFreq[v] | kEnvFreq[v]))
            {
                int tmp3 = sidreg_[AUD_SID][off + B_SID_V1_FREQ_LO] + (sidreg_[AUD_SID][off + B_SID_V1_FREQ_HI] << 8);
                if (modrouting_ & kLfoFreq[v])
                {
                    tmp3 = (int) (tmp3 * (1.0f + osc3 * lfogain_ * lfogain_ * 0.015625f *
                                                     (modrouting_ & S_MOD_LFO_DEPTH ? cc1 : 1) *
                                                     (modrouting_ & S_MOD_T_LFO_DEPTH ? velocity_[v] : 1)));
                }
                if (modrouting_ & kEnvFreq[v])
                {
                    tmp3 = (int) (tmp3 * (1.0f + env3 * envgain_ * envgain_ * 0.015625f *
                                                     (modrouting_ & S_MOD_ENV_DEPTH ? cc1 : 1) *
                                                     (modrouting_ & S_MOD_T_ENV_DEPTH ? velocity_[v] : 1)));
                }
                if (tmp3 > 65535)
                {
                    tmp3 = 65535;
                }
                sid_register(sidid_[AUD_SID], off + B_SID_V1_FREQ_LO, tmp3 & 0x0ff);
                sid_register(sidid_[AUD_SID], off + B_SID_V1_FREQ_HI, (tmp3 >> 8) & 0x0ff);
            }
        }

        // Filter mods
        if (modrouting_ & (S_MOD_LFO_FILTER | S_MOD_ENV_FILTER))
        {
            int tmp3 = (sidreg_[AUD_SID][B_SID_FILT_LO] & 0x07) + (sidreg_[AUD_SID][B_SID_FILT_HI] << 3);
            if (modrouting_ & S_MOD_LFO_FILTER)
            {
                tmp3 += (int) (osc3 * lfogain_ * lfogain_ * 8.0f * (modrouting_ & S_MOD_LFO_DEPTH ? cc1 : 1) *
                               (modrouting_ & S_MOD_T_LFO_DEPTH ? lvel_ : 1));
            }
            if (modrouting_ & S_MOD_ENV_FILTER)
            {
                tmp3 += (int) (env3 * envgain_ * envgain_ * 8.0f * (modrouting_ & S_MOD_ENV_DEPTH ? cc1 : 1) *
                               (modrouting_ & S_MOD_T_ENV_DEPTH ? lvel_ : 1));
            }
            if (tmp3 > 2047)
            {
                tmp3 = 2047;
            }
            sid_register(sidid_[AUD_SID], B_SID_FILT_LO, tmp3 & 0x07);
            sid_register(sidid_[AUD_SID], B_SID_FILT_HI, (tmp3 >> 3) & 0xff);
        }

        // Gate flap for retrigger, then generate the chunk.
        if (flags_ & B_SID_E_GATE_V1)
        {
            c.flag(AUD_SID, B_SID_V1_CONTROL, B_SID_V_GATE, 0);
        }
        if (flags_ & B_SID_E_GATE_V2)
        {
            c.flag(AUD_SID, B_SID_V2_CONTROL, B_SID_V_GATE, 0);
        }
        if (flags_ & B_SID_E_GATE_V3)
        {
            c.flag(AUD_SID, B_SID_V3_CONTROL, B_SID_V_GATE, 0);
        }

        out[i] = sid_IO(sidid_[AUD_SID], B_SID_ANALOGUE_IO, 0.0f);

        if (vcount > 0)
        {
            if (flags_ & B_SID_E_GATE_V1)
            {
                c.flag(AUD_SID, B_SID_V1_CONTROL, B_SID_V_GATE, 1);
            }
            flags_ &= ~B_SID_E_GATE_V1;
            if (flags_ & B_SID_E_GATE_V2)
            {
                c.flag(AUD_SID, B_SID_V2_CONTROL, B_SID_V_GATE, 1);
            }
            flags_ &= ~B_SID_E_GATE_V2;
            if (flags_ & B_SID_E_GATE_V3)
            {
                c.flag(AUD_SID, B_SID_V3_CONTROL, B_SID_V_GATE, 1);
            }
            flags_ &= ~B_SID_E_GATE_V3;
        }
        else
        {
            flags_ &= ~(B_SID_E_GATE_V1 | B_SID_E_GATE_V2 | B_SID_E_GATE_V3);
        }

        for (int s = 1; s < chunk; ++s)
        {
            out[i + s] = sid_IO(sidid_[AUD_SID], B_SID_ANALOGUE_IO, 0.0f);
        }
        // Clock the mod SID (Bristol: 15 more calls per 16)
        for (int s = 1; s < chunk; ++s)
        {
            sid_IO(sidid_[MOD_SID], B_SID_ANALOGUE_IO, 0.0f);
        }

        // Glide
        for (int v = 0; v < 3; ++v)
        {
            if (cfreq_[v] == dfreq_[v])
            {
                continue;
            }
            const int off = kVoiceOffset[v];
            if (gliderate_[v] == 0)
            {
                cfreq_[v] = dfreq_[v];
            }
            else if ((gliderate_[v] > 1.0f) && ((cfreq_[v] *= gliderate_[v]) > dfreq_[v]))
            {
                cfreq_[v] = dfreq_[v];
            }
            else if ((gliderate_[v] < 1.0f) && ((cfreq_[v] *= gliderate_[v]) < dfreq_[v]))
            {
                cfreq_[v] = dfreq_[v];
            }
            const int ifreq = (int) cfreq_[v];
            sid_register(sidid_[AUD_SID], off + B_SID_V1_FREQ_LO, ifreq & 0x0ff);
            sid_register(sidid_[AUD_SID], off + B_SID_V1_FREQ_HI, ifreq >> 8);
            sidreg_[AUD_SID][off + B_SID_V1_FREQ_LO] = ifreq & 0x0ff;
            sidreg_[AUD_SID][off + B_SID_V1_FREQ_HI] = (ifreq >> 8) & 0x0ff;
        }

        // Arpeggiation
        if (keymode_ < kKeyPoly3)
        {
            continue;
        }
        if ((arpegcount_ -= 16) < 0)
        {
            arpegcount_ = arpegspeed_;
            if ((++arpegcurrent_ >= 16) || (arpegtable_[arpegcurrent_] == 0))
            {
                if (arpegtable_[arpegcurrent_ = 0] == 0)
                {
                    c.flag(AUD_SID, B_SID_V2_CONTROL, B_SID_V_GATE, 0);
                    continue;
                }
            }
            if (flags_ & B_SID_ARPEG_TRIG)
            {
                flags_ |= B_SID_E_GATE_V2;
            }
            if (flags_ & B_SID_ARPEG_WAVE)
            {
                if (arpegwave_ == 0)
                {
                    arpegwave_ = B_SID_V_TRI;
                }
                c.flag(AUD_SID, B_SID_V2_CONTROL, arpegwave_, 0);
                if ((arpegwave_ <<= 1) > B_SID_V_SQUARE)
                {
                    arpegwave_ = B_SID_V_TRI;
                }
                c.flag(AUD_SID, B_SID_V2_CONTROL, arpegwave_, 1);
            }
            ckey_[1] = arpegtable_[arpegcurrent_];
            assignVoice(1, B_SID_NEW);
        }
    }
}

void SidVoice::noteOn(int note, float velocity)
{
    note = std::clamp(note, 0, 127);
    if (!key_[note])
    {
        ++heldCount_;
    }
    key_[note] = true;
    keyVel_[note] = velocity;
    lastKey_ = note;
    tailSamples_ = (int) (sampleRate_ * 10.0);
}

void SidVoice::noteOff(int note)
{
    note = std::clamp(note, 0, 127);
    if (key_[note])
    {
        --heldCount_;
    }
    key_[note] = false;
    if (heldCount_ > 0)
    {
        // Mono preference falls back to a still-held key
        // (Bristol voice->key.key from its note logic).
        for (int i = 127; i >= 0; --i)
        {
            if (key_[i])
            {
                lastKey_ = i;
                break;
            }
        }
    }
    tailSamples_ = (int) (sampleRate_ * 10.0);
}

void SidVoice::allNotesOff(bool soundOff)
{
    std::memset(key_, 0, sizeof(key_));
    heldCount_ = 0;
    if (soundOff)
    {
        clearVoices();
        std::memset(localmap_, 0, sizeof(localmap_));
        Chip c{sidid_, sidreg_, pw_};
        c.flag(MOD_SID, B_SID_V3_CONTROL, B_SID_V_GATE, 0);
        tailSamples_ = 0;
    }
    else
    {
        tailSamples_ = (int) (sampleRate_ * 10.0);
    }
}

bool SidVoice::isActive() const
{
    return heldCount_ > 0 || tailSamples_ > 0;
}

void SidVoice::render(int numSamples, float* outL, float* outR)
{
    if (numSamples <= 0)
    {
        return;
    }
    operate(numSamples, outL);
    // Chip output is out*volume*gn+dcbias (dcbias -0.2 at the
    // Bristol DC_BIAS 0.3 setting); Bristol multiplies by
    // 32767 into its +-32767 internal buffers and the DCA
    // normalises. Plugin level: remove the DC bias term and
    // scale so full volume (15) peaks near full scale.
    const float dc = -0.5f + 0.3f;
    // The chip voices are unipolar (mix accumulates up from
    // zero; Bristol comment: "normalisation around zero is
    // not trivial"), so the raw output carries a large DC
    // offset that would thump and eat headroom. One-pole
    // DC blocker at ~10 Hz (platform normalisation only;
    // chip behaviour untouched).
    const float k = (float) (2.0 * 3.14159265358979 * 10.0 / sampleRate_);
    for (int i = 0; i < numSamples; ++i)
    {
        const float x = outL[i] - dc;
        dcLp_ += k * (x - dcLp_);
        outL[i] = (x - dcLp_) * 2.0f;
    }
    std::memcpy(outR, outL, (size_t) numSamples * sizeof(float));
    if (heldCount_ == 0 && tailSamples_ > 0)
    {
        tailSamples_ = std::max(0, tailSamples_ - numSamples);
    }
}
