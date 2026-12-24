/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#include "hammond_voice.h"
#include "hammond_sermon_data.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <random>

// Verbatim Bristol click tables (bristol/click.h): sermon
// pulse waves under _THE_SERMON, short key-click table else.
#define _THE_SERMON
#include "hammond_click.h"
#undef _THE_SERMON
#include "hammond_click.h"

namespace {
using namespace hammondsermon;
constexpr float kPi = 3.14159265358979323846f;
// Panel value -> engine value: brightonRoutines sends
// (int)(value * 16383) for to=1 devices, engine divides by
// CONTROLLER_RANGE 16384 (audioEngine.c).
float eng(float knob)
{
    return (float) (int) (knob * 16383.0f) / 16384.0f;
}
int stepped(float v, int lo, int hi)
{
    return std::clamp((int) std::lround(v), lo, hi);
}
bool on(float v)
{
    return v > 0.5f;
}
// hammond.c
const int kSweeps[9] = {2, 6, 4, 8, 12, 16, 20, 24, 32};
// thesermon.c busOffsets
const int kBusOffsets[9] = {-12, 7, 0, 12, 19, 24, 28, 31, 36};
// hammondchorus.c tap tables
const int kAtap[32] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 7, 6, 5, 4, 3, 2, 1, 0, 1, 2, 3, 4, 5, 6, 7, 8, 7, 6, 5, 4, 3, 2, 1};
const int kBtap[32] = {1, 2, 3, 4, 5, 6, 7, 8, 7, 6, 5, 4, 3, 2, 1, 0, 1, 2, 3, 4, 5, 6, 7, 8, 7, 6, 5, 4, 3, 2, 1, 0};
const float kTapgain[9] = {1.0f, 1.01f, 1.02f, 1.03f, 1.04f, 1.05f, 1.06f, 1.07f, 1.08f};
// rotary.c
const int kRevTaps[4] = {3573, 3467, 4015, 4089};
// reverb.c primes
const int kPrimes[6] = {2999, 2331, 1893, 1097, 1051, 337};
} // namespace

void HammondVoice::setSampleRate(double sr)
{
    sampleRate_ = sr > 0 ? sr : 44100.0;
    scanrate_ = std::max(1, (int) sampleRate_ * 60 / 416 / 32);
    upgain_.assign(2048, 0.0f);
    downgain_.assign(2048, 0.0f);
    // hammondchorus.c fillGainTable()
    for (int i = 0; i < scanrate_ && i < 2048; ++i)
    {
        upgain_[i] = std::sin((float) i * 0.5f * kPi / (float) scanrate_);
        downgain_[i] = std::cos((float) i * 0.5f * kPi / (float) scanrate_);
    }
    if (revHist_.empty())
    {
        revHist_.assign(6 * kRevDmax, 0.0f);
    }
    bufL_.assign(kChunk, 0.0f);
    bufR_.assign(kChunk, 0.0f);
    bufMain_.assign(kChunk, 0.0f);
    bufPerc_.assign(kChunk, 0.0f);
    bufEnv_.assign(kChunk, 0.0f);
    if (!leslieTableBuilt_)
    {
        // rotary.c buildSineTable()
        for (int i = 130; i < 360 + 130; ++i)
        {
            leslieTable_[i - 130] = (float) std::sin(2.0 * 3.141592653589793 * (double) i / 360.0);
        }
        leslieTableBuilt_ = true;
    }
    if (!wavesBuilt_)
    {
        // hammond.c filltriwave() reaches; type 0 falls
        // through to type 1.
        const float reach[8] = {1.05f, 1.05f, 1.10f, 1.30f, 1.60f, 2.0f, 3.0f, 5.0f};
        for (int t = 0; t < 8; ++t)
        {
            double r = reach[t];
            double j = -1.0, delta = r / 512.0;
            for (int i = 0; i < 1024; ++i)
            {
                wave_[t][i] = (float) (std::sin(j * kPi) * 8.0);
                if (i < 512)
                {
                    j += delta;
                }
                else
                {
                    j -= delta;
                }
            }
        }
        wavesBuilt_ = true;
    }
}

HammondVoice::Derived HammondVoice::derive() const
{
    const float* d = params_.d;
    Derived r;
    // doSlider: slidervalue = cont * 8 + value;
    // buildHammondSound: controller = parm / 9,
    // wavelevel[controller] = parm - controller * 9.
    for (int cont = 0; cont < 9; ++cont)
    {
        int parm = cont * 8 + stepped(d[27 + cont], 0, 7);
        int controller = parm / 9;
        if (controller <= 8)
        {
            r.wavelevel[controller] = parm - controller * 9;
        }
    }
    // doPercussion: sends 24/25 and 32/33.
    r.percussion[3] = on(d[41]) ? 1 : 0;
    r.percussion[4] = on(d[42]) ? 1 : 0;
    // doBright / doSineform.
    int form = on(d[48]) ? stepped(d[22], 0, 7) : 0;
    for (int i = 0; i < 9; ++i)
    {
        r.sineform[i] = form;
    }
    r.bright = form != 0;
    // doClick: 0,6 = opts23 or 0; hammond.c stores
    // value * value * 0.25.
    float cv = on(d[47]) ? eng(d[23]) : 0.0f;
    r.clickLev = cv * cv * 0.25f;
    // doVolume: 0,4; gain = param4 * contcontroller[4].
    r.oscGain = eng(d[50]) * params_.footPedal;
    r.preacher = on(d[20]); // doPreacher
    r.compress = on(d[21]); // doCompress
    // doGrooming: 1,0 = opts18 if Modulations 7 on.
    r.envAttack = eng(on(d[43]) ? d[18] : d[19]);
    // doPercussion decay: 4,1 = opts16/opts17.
    r.percDecay = eng(on(d[44]) ? d[17] : d[16]);
    // doVibra.
    r.vibraOn = on(d[39]);
    int sel = stepped(d[38], 0, 2);
    if (sel == 0)
    {
        r.vibraDelay = r.vibraFilter = 1.0f - eng(d[13]);
    }
    else if (sel == 1)
    {
        r.vibraDelay = r.vibraFilter = 1.0f - eng(d[14]);
    }
    else
    {
        r.vibraDelay = 1.0f - eng(d[15]);
        r.vibraFilter = 1.0f - eng(d[14]);
    }
    r.chorusEngage = on(d[40]);
    // doLeslieSpeed / hammondOption / hammondGlobalController.
    int type = 0;
    for (int i = 0; i < 3; ++i)
    {
        if (on(d[i]))
        {
            type = i + 1;
        }
    }
    r.leslieFlag = on(d[36]) ? type : 0;
    r.leslieBrake = on(d[3]) ? 1 : 0;
    bool fast = on(d[37]);
    float speed = eng(fast ? d[6] : d[10]);
    float depth = eng(fast ? d[7] : d[11]);
    float phase = eng(fast ? d[8] : d[12]);
    r.leslieSpeedInt = (int) (515.0f - speed * 512.0f);
    r.leslieInertia = eng(d[5]) / 10.0f + 0.01f;
    r.leslieDelayInt = (int) (phase * 20.0f + 1.0f);
    r.leslieDepth = depth;
    r.leslieCrossover = eng(d[4]) == 0.0f ? 1.0f / 16384.0f : eng(d[4]) * 0.1f;
    // doReverb -> 100,4 feedback = value * 0.5.
    int revLevel = (on(d[45]) ? 1 : 0) + (on(d[46]) ? 2 : 0);
    float revKnob = revLevel == 0 ? 0.0f : revLevel == 1 ? eng(d[24]) : revLevel == 2 ? eng(d[25]) : eng(d[26]);
    r.leslieFeedback = revKnob * 0.5f;
    // doOverdrive -> 100,5 valve = 1 - value * 0.8.
    r.leslieValve = on(d[49]) ? 1.0f - eng(d[9]) * 0.8f : 1.0f;
    return r;
}

void HammondVoice::rebuildOscTables(const Derived& d)
{
    bool same = true;
    for (int i = 0; i < 9; ++i)
    {
        if (cachedLevel_[i] != d.wavelevel[i] || cachedPerc_[i] != d.percussion[i] || cachedSine_[i] != d.sineform[i])
        {
            same = false;
        }
    }
    if (same)
    {
        return;
    }
    // hammond.c buildHammondSound()
    std::memset(wave1_, 0, sizeof(wave1_));
    std::memset(wave2_, 0, sizeof(wave2_));
    for (int i = 0; i < 9; ++i)
    {
        cachedLevel_[i] = d.wavelevel[i];
        cachedPerc_[i] = d.percussion[i];
        cachedSine_[i] = d.sineform[i];
        if (d.wavelevel[i] == 0)
        {
            continue;
        }
        float* dest = d.percussion[i] == 1 ? wave2_ : wave1_;
        const float* source = wave_[d.sineform[i]];
        float gain = (float) d.wavelevel[i] / 8.0f;
        float oscindex = 0.0f; // waveindex[] never sent
        for (int j = 0; j < 1024; ++j)
        {
            dest[j] += source[(int) oscindex] * gain;
            if ((oscindex += (float) kSweeps[i]) >= 1024.0f)
            {
                oscindex -= 1024.0f;
            }
        }
    }
}

void HammondVoice::update(const Params& p)
{
    params_ = p;
    derived_ = derive();
    rebuildOscTables(derived_);
    // hammondchorus.c param(): 6,2 case 1 engages taps;
    // case 0 does nothing (taps/depth stay).
    if (derived_.vibraOn && derived_.chorusEngage && !chorusTapsSet_)
    {
        chorusTapsSet_ = true;
        chorusReDelay_ = true;
        // param 0 re-evaluated under depth case 1 below.
        lastVibraDelay_ = -1.0f;
    }
    if (derived_.vibraDelay != lastVibraDelay_)
    {
        lastVibraDelay_ = derived_.vibraDelay;
        chorusDelayFloat_ = derived_.vibraDelay * 6.0f + 1.0f;
        if (chorusTapsSet_)
        {
            chorusDelayInt_ = (int) (chorusDelayFloat_ * 0.5f);
            if (chorusDelayInt_ < 2)
            {
                chorusDelayInt_ = 2;
            }
        }
        chorusReDelay_ = true;
    }
    if (derived_.vibraFilter != lastVibraFilter_)
    {
        lastVibraFilter_ = derived_.vibraFilter;
        tapfilt_[0] = derived_.vibraFilter;
        for (int i = 1; i < 10; ++i)
        {
            tapfilt_[i] = tapfilt_[i - 1] * derived_.vibraFilter;
        }
    }
    // doCompress -> initthesermon() rebuild.
    if (!sermonReady_ || derived_.compress != sermonCompress_ || sermonSr_ != sampleRate_)
    {
        initSermon(derived_.compress);
    }
}

void HammondVoice::noteOn(int note, float velocity)
{
    bool anyGated = false;
    for (auto& v : voices_)
    {
        if (v.active && v.gate)
        {
            anyGated = true;
        }
    }
    Voice* slot = nullptr;
    for (auto& v : voices_)
    {
        if (v.active && v.note == note)
        {
            slot = &v;
        }
    }
    if (!slot)
    {
        for (auto& v : voices_)
        {
            if (!v.active)
            {
                slot = &v;
                break;
            }
        }
    }
    if (!slot)
    {
        slot = &voices_[0];
        for (auto& v : voices_)
        {
            if (v.age < slot->age)
            {
                slot = &v;
            }
        }
    }
    slot->active = true;
    slot->gate = true;
    slot->keyOn = true;
    slot->keyOff = false;
    slot->note = note;
    slot->velocity = velocity;
    slot->age = ++ageCounter_;
    slot->wtp = 0.0;
    // Percussion triggers on first key only (postops flags).
    if (!anyGated)
    {
        percKeyOn_ = true;
        percKeyOff_ = false;
    }
    tailLeft_ = 0;
}

void HammondVoice::noteOff(int note)
{
    for (auto& v : voices_)
    {
        if (v.active && v.note == note && v.gate)
        {
            v.gate = false;
            v.keyOff = true;
        }
    }
    bool anyGated = false;
    for (auto& v : voices_)
    {
        if (v.active && v.gate)
        {
            anyGated = true;
        }
    }
    if (!anyGated)
    {
        percKeyOff_ = true;
        tailLeft_ = (int) (sampleRate_ * 3.0);
    }
}

void HammondVoice::allNotesOff(bool soundOff)
{
    if (soundOff)
    {
        for (auto& v : voices_)
        {
            v.active = false;
            v.gate = false;
            v.keyOn = v.keyOff = false;
            v.env.state = 4;
        }
        percEnv_.state = 4;
        percKeyOn_ = percKeyOff_ = false;
        tailLeft_ = 0;
        std::fill(revHist_.begin(), revHist_.end(), 0.0f);
        std::memset(leslieHist_, 0, sizeof(leslieHist_));
        std::memset(chorusHist_, 0, sizeof(chorusHist_));
        // Panic also clears effect filter/rotation state so
        // the crossover does not ring into the next note.
        for (auto& loc : leslie_)
        {
            loc = LeslieLocal{};
        }
        leslieNSpeed_ = 0;
        leslieTinc_ = 0.0f;
        leslieInertiaCount_ = 0;
        valvifyLpf_ = 0.0f;
        std::memset(chorusPhaseOut_, 0, sizeof(chorusPhaseOut_));
        percEnv_.egain = 0.0f;
        percEnv_.cgain = 1.0f;
        std::memset(clickset_, 0, sizeof(clickset_));
        pbHLast_ = 0.0f;
    }
    else
    {
        for (auto& v : voices_)
        {
            if (v.active && v.gate)
            {
                v.gate = false;
                v.keyOff = true;
            }
        }
        percKeyOff_ = true;
        tailLeft_ = (int) (sampleRate_ * 3.0);
    }
}

bool HammondVoice::isActive() const
{
    for (const auto& v : voices_)
    {
        if (v.active)
        {
            return true;
        }
    }
    return tailLeft_ > 0;
}

// envelope.c operate(): exponential attack, decay/release
// multipliers, (cgain - 1) * egain output, egain slew 0.01.
void HammondVoice::envRender(Env& e, float attack, float decay, float sustain, float release, float gain, bool keyOn,
                             bool keyOff, float* out, int count)
{
    if (keyOn)
    {
        e.state = 0;
        e.cgain = 1.0f;
    }
    if (keyOff && e.state != 4)
    {
        e.state = 3;
    }
    int idx = (int) (16383.0f * attack * attack);
    if (idx < 1)
    {
        idx = 1;
    }
    // gainTable[idx].rate = 12^(16383 / (idx * 10 * sr)),
    // BRISTOL_RAMP_RATE 10 (configure default).
    float attackRate = (float) std::pow(12.0, 16383.0 / ((double) idx * 10.0 * sampleRate_));
    auto decRate = [this](float v) {
        return (float) (1.0 / std::pow(13.0, 1.0 / (2.0 + (double) v * v * v * sampleRate_ * 10.0)));
    };
    float decayRate = decRate(decay);
    float releaseRate = decRate(release);
    float sustainLevel = 1.0f + sustain * 12.0f;
    for (int i = 0; i < count; ++i)
    {
        switch (e.state)
        {
            case 0: // attack
                e.cgain *= attackRate;
                out[i] = (e.cgain - 1.0f) * e.egain;
                if (e.cgain >= 12.0f)
                {
                    e.state = 1;
                }
                break;
            case 1: // decay
                e.cgain *= decayRate;
                out[i] = (e.cgain - 1.0f) * e.egain;
                if (e.cgain <= sustainLevel)
                {
                    e.state = 2;
                }
                break;
            case 2: // sustain
                e.cgain = sustainLevel;
                out[i] = (e.cgain - 1.0f) * e.egain;
                break;
            case 3: // release
                e.cgain *= releaseRate;
                out[i] = (e.cgain - 1.0f) * e.egain;
                if (e.cgain <= 1.0f)
                {
                    e.state = 4;
                }
                break;
            default:
                out[i] = 0.0f;
                break;
        }
        if (e.state != 4)
        {
            if (e.egain < gain)
            {
                e.egain += 0.01f;
                if (e.egain > gain)
                {
                    e.egain = gain;
                }
            }
            else if (e.egain > gain)
            {
                e.egain -= 0.01f;
                if (e.egain < gain)
                {
                    e.egain = gain;
                }
            }
        }
    }
}

// thesermon.c initthesermon(): wave templates, gearbox,
// crosstalk. Profile maps in hammond_sermon_data.h.
void HammondVoice::initSermon(bool compress)
{
    sermonReady_ = true;
    sermonCompress_ = compress;
    sermonSr_ = sampleRate_;
    templates_.assign(2 * kWheels * 1024, 0.0f);
    auto tmpl = [this](int bright, int wheel) -> float* { return &templates_[((bright * kWheels) + wheel) * 1024]; };
    // fillsquarewave / filltriwave with compress transform
    // x = x*x*x*sign*0.5 + x*0.5.
    auto fillSquare = [](float* wave, float value, int comp) {
        float delta = 2.0f / 512.0f, j = 0.0f;
        for (int i = 0; i < 1024; ++i)
        {
            wave[i] = std::sin(j * kPi);
            if (i < 256)
            {
                j += delta * value;
            }
            else if (i < 768)
            {
                j -= delta * value;
            }
            else
            {
                j += delta * value;
            }
            if (comp)
            {
                float x = wave[i];
                wave[i] = x < 0 ? x * x * x * -0.5f + x * 0.5f : x * x * x * 0.5f + x * 0.5f;
            }
        }
    };
    auto fillTri = [](float* wave, float value, int comp) {
        double delta = (double) value / 512.0, j = -1.0;
        for (int i = 0; i < 1024; ++i)
        {
            wave[i] = (float) std::sin(j * kPi);
            if (i < 512)
            {
                j += delta;
            }
            else
            {
                j -= delta;
            }
            if (comp)
            {
                float x = wave[i];
                wave[i] = x < 0 ? x * x * x * -0.5f + x * 0.5f : x * x * x * 0.5f + x * 0.5f;
            }
        }
    };
    for (int i = 0; i < kWheels; ++i)
    {
        float wp = kWavepointsNormal[i];
        if (wp > 0.9f)
        {
            fillSquare(tmpl(0, i), wp, compress ? 1 : 0);
        }
        else
        {
            fillTri(tmpl(0, i), wp, compress ? 1 : 0);
        }
        wp = kWavepointsBright[i];
        if (wp > 0.9f)
        {
            fillSquare(tmpl(1, i), wp, wp > 0.55f ? 1 : 2);
        }
        else
        {
            fillTri(tmpl(1, i), wp, 0);
        }
    }
    // initGearbox(): wheel frequencies from wheel 21 = 220.
    const float base[12] = {220.0f,     233.08188f, 246.94165f, 261.62557f, 277.18262f, 293.66476f,
                            311.12698f, 329.62756f, 349.22824f, 369.99442f, 391.99544f, 415.3047f};
    for (int i = 0; i < 12; ++i)
    {
        gearboxFreq_[21 + i] = base[i];
        gearboxFreq_[21 + i + 12] = base[i] * 2.0f;
        gearboxFreq_[21 + i + 24] = base[i] * 4.0f;
        gearboxFreq_[21 + i + 36] = base[i] * 8.0f;
        gearboxFreq_[21 + i + 48] = base[i] * 16.0f;
        gearboxFreq_[9 + i] = base[i] / 2.0f;
    }
    for (int i = 0; i < 9; ++i)
    {
        gearboxFreq_[i] = gearboxFreq_[21 + i] / 4.0f;
    }
    gearboxFreq_[81] = gearboxFreq_[69] * 2.0f;
    gearboxFreq_[82] = gearboxFreq_[70] * 2.0f;
    gearboxFreq_[83] = gearboxFreq_[71] * 2.0f;
    gearboxFreq_[84] = gearboxFreq_[72] * 2.0f;
    gearboxFreq_[85] = gearboxFreq_[73] * 2.0f;
    gearboxFreq_[86] = gearboxFreq_[74] * 2.0f;
    gearboxFreq_[87] = gearboxFreq_[75] * 2.0f;
    gearboxFreq_[88] = gearboxFreq_[76] * 2.0f;
    gearboxFreq_[89] = gearboxFreq_[77] * 2.0f;
    gearboxFreq_[90] = gearboxFreq_[78] * 2.0f;
    // Profile wheel: overrides (flattened 192-tooth wheels).
    for (int i = 0; i < 7; ++i)
    {
        gearboxFreq_[84 + i] = kWheelFreqOverride[i];
    }
    // initGearbox crosstalk: compartments + defct values,
    // including its overwrite order. XT indices: 0 compartment
    // low, 1 compartment high, 2 filter, 3 far-2, 4 drawbar,
    // 5 low-2, 6 high-2, 7 low, 8 high.
    for (int b = 0; b < 2; ++b)
    {
        const float* defct = b ? kCrosstalkBright : kCrosstalkNormal;
        for (int i = 0; i < kWheels; ++i)
        {
            for (int j = 0; j < 9; ++j)
            {
                xtWheel_[b][i][j] = -1;
                xtGain_[b][i][j] = 0.0f;
            }
        }
        for (int i = 0; i < 24; ++i)
        {
            int first = kCompartments[i][0];
            int last = kCompartments[i][1];
            for (int w = first; w <= last; ++w)
            {
                xtWheel_[b][w][0] = first;
                xtGain_[b][w][0] = defct[0];
                xtWheel_[b][w][1] = last;
                xtGain_[b][w][1] = defct[1];
            }
        }
        for (int i = 0; i < kWheels; ++i)
        {
            if (i >= 13)
            {
                xtWheel_[b][i][3] = i - 13;
                xtGain_[b][i][3] = defct[3];
                xtWheel_[b][i][5] = i - 13;
                xtGain_[b][i][5] = defct[5];
                xtWheel_[b][i][7] = i - 13;
                xtGain_[b][i][7] = defct[7];
            }
            if (i < 78)
            {
                xtWheel_[b][i][6] = i + 13;
                xtGain_[b][i][6] = defct[6];
                xtWheel_[b][i][8] = i + 13;
                xtGain_[b][i][8] = defct[8];
            }
            if (i >= 12)
            {
                xtWheel_[b][i][2] = i - 12;
                xtGain_[b][i][2] = defct[2];
            }
            if (i < 79)
            {
                xtWheel_[b][i][4] = i + 12;
                xtGain_[b][i][4] = defct[4];
            }
        }
    }
    // finishGearings(): steps, random phase (Bristol uses
    // rand()). Brisbane G20: std::rand() is process-wide state that
    // the host, other plugins and earlier instances advance, so
    // renders differed run to run. A local generator with a fixed
    // seed keeps the random-looking phases and makes every instance
    // start the same.
    std::minstd_rand phaseRng(1);
    for (int i = 0; i < kWheels; ++i)
    {
        gearboxStep_[i] = gearboxFreq_[i] * 1024.0f / (float) sampleRate_;
        toneindeces_[i] = (float) (phaseRng() % 1024);
        drawOffset_[i] = 0;
    }
    std::memset(drawTdelay_, 0, sizeof(drawTdelay_));
}

// thesermon(): fill tonewheel buffers, reset tonegains.
void HammondVoice::sermonChunk(int count, bool bright)
{
    int b = bright ? 1 : 0;
    const float* eq = b ? kToneEQBright : kToneEQNormal;
    for (int wheel = 0; wheel < kWheels; ++wheel)
    {
        const float* source = &templates_[((b * kWheels) + wheel) * 1024];
        float index = toneindeces_[wheel];
        float freq = gearboxStep_[wheel];
        for (int i = 0; i < count; ++i)
        {
            // Guard: original can read source[1024].
            int idx = (int) index;
            if (idx > 1023)
            {
                idx = 1023;
            }
            if (idx < 0)
            {
                idx = 0;
            }
            tonewheel_[wheel][i] = source[idx];
            if ((index += freq) > 1024.0f)
            {
                index -= 1024.0f;
            }
        }
        toneindeces_[wheel] = index;
        tonegains_[wheel] = eq[wheel];
    }
}

// preach(): tonewheel taps into main/percussive buffers.
// note here is the sermon note (key - 36 folded to 0..60).
void HammondVoice::preach(float* buf, float* pbuf, int note, const Derived& d, int count, bool keyOn, float velocity)
{
    const int* wheelnumbers = kWheelNumbers + 36;
    int b = d.bright ? 1 : 0;
    const float* busEQ = b ? kBusEQBright : kBusEQNormal;
    const float* damping = b ? kDampingBright : kDampingNormal;
    const float* delayMap = b ? kBusDelayBright : kBusDelayNormal;
    const float* clickGainMap = b ? kClickGainBright : kClickGainNormal;
    const float* invertMap = b ? kClickInvertBright : kClickInvertNormal;
    const float* pulseMap = b ? kClickPulseBright : kClickPulseNormal;
    float gn = d.oscGain;
    float cg = d.clickLev * 0.125f;
    float damp = 0.0f; // hammond.c param 1, never sent
    if (keyOn)
    {
        drawOffset_[note] = 0;
        float vf = (1.0f - velocity) * (1.0f - velocity);
        for (int bus = 0; bus < 9; ++bus)
        {
            drawTdelay_[btDelay_][note] = (int) ((float) (int) delayMap[bus] * (float) sampleRate_ / 1024.0f * vf);
            if (++btDelay_ == 9)
            {
                btDelay_ = 0;
            }
        }
    }
    else
    {
        drawOffset_[note] += count;
    }
    int offset = drawOffset_[note];
    for (int bus = 0; bus < 9; ++bus)
    {
        int index = wheelnumbers[note + kBusOffsets[bus]];
        if (index < 0 || index >= kWheels)
        {
            continue;
        }
        float gain = gn * busEQ[bus] * kStops[d.wavelevel[bus]] * tonegains_[index] * kTapers[note][d.wavelevel[bus]];
        tonegains_[index] *= damp * damping[index];
        float* dest = d.percussion[bus] == 1 ? pbuf : buf;
        const float* source = tonewheel_[index];
        if (gain <= 0.0f)
        {
            continue;
        }
        int tdelay = drawTdelay_[bus][note];
        // Bus contact delay / click (NEW_CLICK branch).
        if (offset > tdelay + CLICK_SIZE)
        {
            for (int j = 0; j < count; ++j)
            {
                dest[j] += source[j] * gain;
            }
        }
        else if (offset + count < tdelay)
        {
            continue;
        }
        else
        {
            float clickg = cg * clickGainMap[bus];
            if (invertMap[bus] >= 0.9f)
            {
                clickg = -clickg;
            }
            int pulse = (int) pulseMap[bus];
            if (pulse >= C_PULSE_LIMIT)
            {
                pulse = C_PULSE_LIMIT - 1;
            }
            if (pulse < 0)
            {
                pulse = 0;
            }
            const float* clickp = waves[pulse];
            if (offset + count > tdelay + CLICK_SIZE)
            {
                // Verbatim loop bound bug: j > halfway never
                // runs, so the full count is added from dest.
                for (int j = 0; j < count; ++j)
                {
                    dest[j] += source[j] * gain;
                }
            }
            else if (offset < tdelay)
            {
                int start = tdelay - offset;
                for (int j = start; j < count; ++j)
                {
                    int ci = j - start;
                    if (ci > CLICK_SIZE - 1)
                    {
                        ci = CLICK_SIZE - 1;
                    }
                    dest[j] += source[j] * gain + clickp[ci] * clickg;
                }
            }
            else
            {
                for (int j = 0; j < count; ++j)
                {
                    int ci = offset - tdelay + j;
                    if (ci > CLICK_SIZE - 1)
                    {
                        ci = CLICK_SIZE - 1;
                    }
                    if (ci < 0)
                    {
                        ci = 0;
                    }
                    dest[j] += source[j] * gain + clickp[ci] * clickg;
                }
            }
        }
        // Crosstalk, skipping drawbar and far-2 entries.
        if (d.wavelevel[bus] == 0 || offset < tdelay)
        {
            continue;
        }
        for (int i = 0; i < 9; ++i)
        {
            if (i == 4 || i == 3)
            {
                continue;
            }
            int wheel = xtWheel_[b][index][i];
            if (wheel < 0)
            {
                continue;
            }
            float g = xtGain_[b][index][i];
            for (int j = 0; j < count; ++j)
            {
                dest[j] += tonewheel_[wheel][j] * g;
            }
        }
        // Adjacent drawbar leakage.
        const float* defct = b ? kCrosstalkBright : kCrosstalkNormal;
        auto leak = [&](int busOff) {
            int wheel = wheelnumbers[note + busOff];
            if (wheel < 0 || wheel >= kWheels)
            {
                return;
            }
            for (int j = 0; j < count; ++j)
            {
                dest[j] += tonewheel_[wheel][j] * defct[4];
            }
        };
        if (bus == 0)
        {
            leak(kBusOffsets[1]);
        }
        else if (bus == 8)
        {
            leak(kBusOffsets[7]);
        }
        else
        {
            leak(kBusOffsets[bus + 1]);
            leak(kBusOffsets[bus - 1]);
        }
    }
    if (++btNote_ >= 61)
    {
        btNote_ = 0;
    }
}

// hammondchorus.c operate() in vibrato mode (param 4 VC is
// never sent, stays 0). Depth mode 1: atap/btap/ztap,
// depth 0.10, gain 0.8. tapfilt[9] guard: original array
// has 9 entries but the phase loop reads tapfilt[9]; ours
// holds the continued geometric sequence.
void HammondVoice::chorusOperate(float* buf, int count)
{
    if (chorusReDelay_)
    {
        chorusReDelay_ = false;
        int rate = chorusDelayInt_;
        for (int i = 0; i < 9; ++i)
        {
            chorusMcur_[i] = chorusMstart_[i] = (i + 1) * rate;
            chorusMend_[i] = chorusMstart_[i] + rate;
        }
        chorusMcur_[9] = 0;
        chorusPh_ = buf[0];
    }
    if (!chorusTapsSet_)
    {
        return; // tap1 == NULL: dest unchanged
    }
    const float depth = 0.10f; // DEPTH case 1
    for (int n = 0; n < count; ++n)
    {
        float src = buf[n];
        for (int j = 0; j <= 9; ++j)
        {
            if (--chorusMcur_[j] < 0)
            {
                chorusMcur_[j] = kChorusMem - 1;
            }
            int idx = chorusMcur_[j];
            if (idx >= kChorusMem)
            {
                idx = kChorusMem - 1;
            }
            chorusPhaseOut_[j] += (chorusHist_[idx] - chorusPhaseOut_[j]) * tapfilt_[j] * depth;
        }
        chorusHist_[chorusMcur_[9]] = src;
        if (++chorusTcount_ >= scanrate_)
        {
            chorusTcount_ = 0;
            if (++chorusTap_ >= 32)
            {
                chorusTap_ = 0;
            }
            chorusG_[0] = kTapgain[kAtap[chorusTap_]];
            chorusG_[1] = kTapgain[kBtap[chorusTap_]];
        }
        int t = std::min(chorusTcount_, 2047);
        buf[n] = (chorusPhaseOut_[kAtap[chorusTap_]] * downgain_[t] * chorusG_[0] +
                  chorusPhaseOut_[kBtap[chorusTap_]] * upgain_[t] * chorusG_[1]) *
                 0.7f;
        chorusPh_ = src;
    }
}

// reverb.c operate(), stereo flag set (audioEngine.c):
// source left, dest right, dest2 left. Reset defaults:
// delay 0.3, feedback 0.6, crossover 0.5, wet 0.5,
// gains 1.0. Panel never sends 101, so defaults stand.
void HammondVoice::reverbOperate(float* left, float* right, int count)
{
    if (revInit_)
    {
        revInit_ = false;
        const int mult[6] = {11, 13, 7, 19, 23, 29};
        for (int j = 0; j < 6; ++j)
        {
            revStart_[j] = revLptr_[j] = j * kRevDmax;
            revEnd_[j] = revStart_[j] + kPrimes[j] * (int) (mult[j] * 0.3f);
        }
    }
    const float feedback = 0.6f * 0.5f;
    const float crossover = 0.5f * 0.5f;
    const float wetdry = 0.5f;
    for (int i = 0; i < count; ++i)
    {
        float src = left[i];
        float wet = (revHist_[revLptr_[4]] + revHist_[revLptr_[5]]) * 0.5f;
        float linedata = 0.0f;
        for (int j = 0; j < 4; ++j)
        {
            linedata += revHist_[revLptr_[j]];
            revHist_[revLptr_[j]] = src * wetdry + (wet + revHist_[revLptr_[j]]) * feedback;
            if (++revLptr_[j] >= revEnd_[j])
            {
                revLptr_[j] = revStart_[j];
            }
        }
        float oldL = left[i], oldR = right[i];
        left[i] = oldL * 0.5f + (revHist_[revLptr_[5]] - linedata * 0.25f);
        right[i] = oldR * 0.5f + (revHist_[revLptr_[4]] - linedata * 0.25f);
        revHist_[revLptr_[5]] = linedata * 0.25f - wet * crossover;
        if (++revLptr_[5] >= revEnd_[5])
        {
            revLptr_[5] = revStart_[5];
        }
        revHist_[revLptr_[4]] = linedata * 0.25f - wet * crossover;
        if (++revLptr_[4] >= revEnd_[4])
        {
            revLptr_[4] = revStart_[4];
        }
    }
}

namespace {
// rotary.c newValvify(): div >= 2 returns unchanged.
void newValvify(float* buf, int count, float valve, float& lpf)
{
    int div = (int) (valve * 3.0f);
    if (div >= 2)
    {
        return;
    }
    for (int i = 0; i < count; ++i)
    {
        float s;
        if (div == 1)
        {
            s = buf[i] * 0.00390625f + 8.0f;
            buf[i] = (s * s * 0.0625f - 8.0f) * 256.0f;
        }
        else
        {
            s = buf[i] * -0.00390625f + 8.0f;
            buf[i] = (s * s * s * 0.00390625f - 8.0f) * 256.0f;
        }
        buf[i] -= (lpf += (buf[i] - lpf) * 0.0001f);
    }
}
// filter.c butter_filter()
void butterFilter(const float* in, float* out, float* a, float gain, int count)
{
    for (int i = 0; i < count; ++i)
    {
        float t = in[i] - a[4] * a[6] - a[5] * a[7];
        float y = t * a[1] + a[2] * a[6] + a[3] * a[7];
        a[7] = a[6];
        a[6] = t;
        out[i] += y * gain;
    }
}
} // namespace

// rotary.c operate() + rotate(), verbatim structure.
// Flag 0 stopped (very slow rotation), 1 bass+horn,
// 2 bass synced to horn, 3 bass unrotated. dest1 (left)
// is zeroed, dest2 (right) accumulates, as in Bristol.
void HammondVoice::leslieOperate(float* left, float* right, int count, const Derived& d)
{
    leslie_[0].toff = -25;
    leslie_[1].toff = 10;
    int speed;
    if (d.leslieFlag == 0)
    {
        speed = 16383;
        leslieStopped_ = true;
    }
    else
    {
        if (leslieStopped_)
        {
            leslieNSpeed_ = 168;
            leslieStopped_ = false;
        }
        if (d.leslieSpeedInt == 532)
        {
            speed = (int) (532.0f - params_.modwheel * 512.0f);
        }
        else
        {
            speed = (int) (d.leslieSpeedInt + (127.0f - params_.modwheel * 127.0f));
        }
    }
    float feedback = d.leslieFeedback;
    float reverb = d.leslieDepth;
    int delay = d.leslieDelayInt;
    if (leslieNSpeed_ != speed)
    {
        if (leslieNSpeed_ == 0)
        {
            leslieTinc_ = 0.0f;
            leslieNSpeed_ = 138;
        }
        if (leslieNSpeed_ < speed)
        {
            if (d.leslieBrake || ++leslieInertiaCount_ >= leslieTinc_)
            {
                leslieInertiaCount_ = 0;
                if ((leslieTinc_ -= d.leslieInertia) < 0.0f)
                {
                    leslieTinc_ = 0.0f;
                }
                if (++leslieNSpeed_ >= speed)
                {
                    leslieNSpeed_ = speed;
                    leslieTinc_ = 0.0f;
                }
            }
        }
        else
        {
            if (++leslieInertiaCount_ >= leslieTinc_)
            {
                leslieInertiaCount_ = 0;
                leslieTinc_ += d.leslieInertia;
                if (--leslieNSpeed_ <= speed)
                {
                    leslieNSpeed_ = speed;
                }
            }
        }
    }
    std::vector<float> in(left, left + count);
    newValvify(in.data(), count, d.leslieValve, valvifyLpf_);
    if (leslie_[0].crossover != d.leslieCrossover)
    {
        const float root2 = 1.4142135623730950488f;
        float pidsr = kPi / std::sqrt(2.718281828459045f);
        leslie_[0].crossover = d.leslieCrossover;
        float c = 1.0f / std::tan(pidsr * d.leslieCrossover);
        leslie_[0].a[1] = 1.0f / (1.0f + root2 * c + c * c);
        leslie_[0].a[2] = 2.0f * leslie_[0].a[1];
        leslie_[0].a[3] = leslie_[0].a[1];
        leslie_[0].a[4] = 2.0f * (1.0f - c * c) * leslie_[0].a[1];
        leslie_[0].a[5] = (1.0f - root2 * c + c * c) * leslie_[0].a[1];
        leslie_[0].a[6] = 0.0f;
        leslie_[0].a[7] = 0.0f;
        c = std::tan(pidsr * d.leslieCrossover);
        leslie_[1].a[1] = 1.0f / (1.0f + root2 * c + c * c);
        leslie_[1].a[2] = -(leslie_[1].a[1] + leslie_[1].a[1]);
        leslie_[1].a[3] = leslie_[1].a[1];
        leslie_[1].a[4] = 2.0f * (c * c - leslie_[1].a[1]);
        leslie_[1].a[5] = (1.0f - root2 * c + c * c) * leslie_[1].a[1];
    }
    std::vector<float> low(count, 0.0f), high(count, 0.0f);
    for (int i = 0; i < count; ++i)
    {
        in[i] += 1.0f;
    }
    butterFilter(in.data(), low.data(), leslie_[0].a, 2.0f, count);
    butterFilter(in.data(), high.data(), leslie_[1].a, 2.0f, count);
    std::memset(left, 0, sizeof(float) * count);

    auto rotate = [&](int localIdx, float* ib, float* obl, float* obr, float scan) {
        LeslieLocal& loc = leslie_[localIdx];
        float* history = leslieHist_[localIdx];
        float volleft = loc.vol1, volright = loc.vol2;
        float freq1 = loc.freq1, histout = loc.histout;
        float scanp = loc.scanp, scanr = loc.scanr;
        int histin = loc.histin;
        int revout, revout1, revout2, revout3;
        if ((revout = histin - kRevTaps[0]) < 0)
        {
            revout = histin - kRevTaps[0] + 8192;
        }
        if ((revout1 = histin - kRevTaps[1]) < 0)
        {
            revout1 = histin - kRevTaps[1] + 8192;
        }
        if ((revout2 = histin - kRevTaps[2]) < 0)
        {
            revout2 = histin - kRevTaps[2] + 8192;
        }
        if ((revout3 = histin - kRevTaps[3]) < 0)
        {
            revout3 = histin - kRevTaps[3] + 8192;
        }
        for (int i = 0; i < count; ++i)
        {
            history[histin] = ib[i];
            float frac = histout - (float) (int) histout;
            float value;
            if ((histout + 1.0f) >= 8192.0f)
            {
                value = history[0] * frac + history[(int) histout] * (1.0f - frac);
            }
            else
            {
                value = history[(int) histout + 1] * frac + history[(int) histout] * (1.0f - frac);
            }
            float rev = history[revout1] * 0.8f + history[revout2] * 0.36f + history[revout3] * 0.62f;
            obr[i] += ib[i] * volright + value * reverb + (history[revout] + rev) * volleft * feedback;
            obl[i] += ib[i] * volleft + value * reverb + (history[revout] + rev) * volright * feedback;
            history[revout] += (value + rev) * feedback;
            history[histin] += rev * feedback * 0.5f;
            if (++histin >= 8192)
            {
                histin = 0;
            }
            if ((histout += freq1) >= 8192.0f)
            {
                histout -= 8192.0f;
            }
            if (++revout >= 8192)
            {
                revout = 0;
            }
            if (++revout1 >= 8192)
            {
                revout1 = 0;
            }
            if (++revout2 >= 8192)
            {
                revout2 = 0;
            }
            if (++revout3 >= 8192)
            {
                revout3 = 0;
            }
            if (--scanr <= 0.0f)
            {
                scanr = scan;
                volleft = (1.0f - leslieTable_[(int) scanp]) * 0.5f;
                int idxR = (int) ((scanp - 80.0f) < 0 ? scanp - 80.0f + 360.0f : scanp - 80.0f);
                volright = (1.0f - leslieTable_[idxR]) * 0.5f;
                int idxD = (int) ((scanp + 50.0f) >= 360.0f ? scanp + 50.0f - 360.0f : scanp + 50.0f);
                freq1 = (float) delay - leslieTable_[idxD] * (float) delay;
                float depth = (float) histin + scan - histout < 0 ? (float) histin + scan - histout + 8192.0f
                                                                  : (float) histin + scan - histout;
                freq1 = (depth - freq1) / scan;
                if ((scan > 400.0f) && (scanp == (360 >> 1) + loc.toff))
                {
                    --scanp;
                }
                if (++scanp >= 360.0f)
                {
                    scanp = 0.0f;
                }
            }
        }
        loc.vol1 = volleft;
        loc.vol2 = volright;
        loc.freq1 = freq1;
        loc.histin = histin;
        loc.histout = histout;
        loc.revout = revout;
        loc.scanr = scanr;
        loc.scanp = scanp;
    };
    // Rotate the horn (local2, history param[1]).
    rotate(1, high.data(), left, right, (float) leslieNSpeed_);
    if (d.leslieFlag == 3)
    {
        for (int i = 0; i < count; ++i)
        {
            left[i] += low[i];
            right[i] += low[i];
        }
    }
    else
    {
        float inertia = d.leslieFlag != 2 ? leslieNSpeed_ * 1.13f : (float) leslieNSpeed_;
        rotate(0, low.data(), left, right, inertia);
    }
}

// operateOneHammondVoice + operateHammondPreops/Postops,
// then effects effect[0] reverb, effect[1] Leslie.
void HammondVoice::renderChunk(int count, float* outL, float* outR)
{
    const Derived& d = derived_;
    std::fill(bufL_.begin(), bufL_.begin() + count, 0.0f);
    std::fill(bufR_.begin(), bufR_.begin() + count, 0.0f);
    if (d.preacher)
    {
        sermonChunk(count, d.bright);
    }
    bool anyActive = false;
    for (auto& v : voices_)
    {
        if (!v.active)
        {
            continue;
        }
        anyActive = true;
        std::fill(bufMain_.begin(), bufMain_.begin() + count, 0.0f);
        std::fill(bufPerc_.begin(), bufPerc_.begin() + count, 0.0f);
        if (d.preacher)
        {
            int note = v.note - 36;
            while (note < 0)
            {
                note += 12;
            }
            while (note > 60)
            {
                note -= 12;
            }
            preach(bufMain_.data(), bufPerc_.data(), note, d, count, v.keyOn, v.velocity);
        }
        else
        {
            // hammond.c operate(): wavetable + key click.
            if (v.keyOn)
            {
                v.wtp = 0.0;
                clickset_[v.note & 127] = 0;
            }
            double freq = 440.0 * std::pow(2.0, (v.note - 69 + params_.bendSemis) / 12.0);
            double ib = 1024.0 * freq / sampleRate_;
            float gain = d.oscGain;
            for (int i = 0; i < count; ++i)
            {
                int idx = (int) v.wtp;
                float frac = (float) (v.wtp - idx);
                int idx2 = idx >= 1023 ? 0 : idx + 1;
                bufMain_[i] = (wave1_[idx] * (1.0f - frac) + wave1_[idx2] * frac) * gain;
                bufPerc_[i] = (wave2_[idx] * (1.0f - frac) + wave2_[idx2] * frac) * gain;
                v.wtp += ib * 0.25;
                if (v.wtp >= 1024.0)
                {
                    v.wtp -= 1024.0;
                }
            }
            int& cs = clickset_[v.note & 127];
            if (cs < CLICK_SIZE - count)
            {
                float cg = d.clickLev * gain;
                for (int i = 0; i < count; ++i)
                {
                    bufMain_[i] += click[cs + i] * cg;
                }
            }
            cs += count;
        }
        // Main envelope + DCA (sound[1], sound[2]).
        envRender(v.env, d.envAttack, 3.0f / 16384.0f, 16383.0f / 16384.0f, 10.0f / 16384.0f, 13000.0f / 16384.0f,
                  v.keyOn, v.keyOff, bufEnv_.data(), count);
        for (int i = 0; i < count; ++i)
        {
            bufL_[i] += bufMain_[i] * bufEnv_[i];
            // Percussive buffer to rightbuf (perc env
            // sustain param is 0; see postops).
            bufR_[i] += bufPerc_[i] * bufEnv_[i];
        }
        v.keyOn = false;
        v.keyOff = false;
        if (v.env.state == 4 && !v.gate)
        {
            v.active = false;
        }
    }
    // Postops: percussive envelope (sound[4]).
    envRender(percEnv_, 2.0f / 16384.0f, d.percDecay, 0.0f, 20.0f / 16384.0f, 13000.0f / 16384.0f, percKeyOn_,
              percKeyOff_, bufEnv_.data(), count);
    percKeyOn_ = false;
    percKeyOff_ = false;
    if (d.vibraOn)
    {
        chorusOperate(bufL_.data(), count);
    }
    // Percussive high-pass + DCA into left, left *= 4.
    for (int i = 0; i < count; ++i)
    {
        float hpf = bufR_[i];
        pbHLast_ += (hpf - pbHLast_) * 0.2f;
        hpf -= pbHLast_;
        hpf *= 0.8f;
        bufL_[i] += hpf * bufEnv_[i];
        bufL_[i] *= 4.0f;
        bufR_[i] = 0.0f;
    }
    // Effects chain (audioEngine.c): reverb then Leslie.
    reverbOperate(bufL_.data(), bufR_.data(), count);
    leslieOperate(bufL_.data(), bufR_.data(), count, d);
    const float scale = 1.0f / 8192.0f;
    for (int i = 0; i < count; ++i)
    {
        outL[i] += bufL_[i] * scale;
        outR[i] += bufR_[i] * scale;
    }
    if (!anyActive && tailLeft_ > 0)
    {
        tailLeft_ = std::max(0, tailLeft_ - count);
    }
}

void HammondVoice::render(int frames, float* outL, float* outR)
{
    int done = 0;
    while (done < frames)
    {
        int count = std::min(kChunk, frames - done);
        renderChunk(count, outL + done, outR + done);
        done += count;
    }
}
