/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// lfo_engine.cpp — LFO engine.
// Port of bristol-0.60.11/bristol/lfo.c (GPL v3).
// See lfo_engine.h for the map of Bristol functions to this code.

#include "lfo_engine.h"

namespace lfo {

Lfo::Lfo()
{
    buildTables();
    recomputeStep();
}

void Lfo::setSampleRate(double sampleRate)
{
    if (sampleRate > 0.0)
    {
        sampleRate_ = sampleRate;
        recomputeStep();
    }
}

void Lfo::setRate(float value)
{
    if (value < 0.0f)
    {
        value = 0.0f;
    }
    if (value > 1.0f)
    {
        value = 1.0f;
    }
    rate_ = value;
    recomputeStep();
}

void Lfo::setWaveform(int wave)
{
    if (wave < 0)
    {
        wave = 0;
    }
    if (wave > 5)
    {
        wave = 5;
    }
    waveform_ = wave;
}

void Lfo::setMinHz(float hz)
{
    if (hz < 0.0f)
    {
        hz = 0.0f;
    }
    minHz_ = hz;
    recomputeStep();
}

void Lfo::setMaxHz(float hz)
{
    if (hz < 0.0f)
    {
        hz = 0.0f;
    }
    maxHz_ = hz;
    recomputeStep();
}

void Lfo::reset()
{
    phase_ = 0.0f;
    sandh_ = 0.0f;
    prevTrigger_ = false;
}

// lfo.c param() case 0:
//   step = (minHz + rate^3 * maxHz) * LFO_WAVE_SZE / samplerate.
void Lfo::recomputeStep()
{
    step_ = (minHz_ + rate_ * rate_ * rate_ * maxHz_) * static_cast<float>(kWaveSize) / static_cast<float>(sampleRate_);
}

// fillWave (lfo.c), BRISTOL_LFO = 1. Only the tables Bristol actually
// outputs are built (sine 0, square 1, ramp 3, tri 4, dramp 7);
// pulse (2), jagged (5) and tan (6) are built by Bristol but never
// output, so they are not built here.
void Lfo::buildTables()
{
    const int count = kWaveSize;
    for (int i = 0; i < count; ++i)
    {
        // case 0: sine.
        sine_[i] = static_cast<float>(std::sin(2.0 * M_PI * i / count));
        // case 1: square, +-2/3.
        square_[i] = (i < count / 2) ? 2.0f / 3.0f : -2.0f / 3.0f;
        // case 3: ramp, -1..+1 rising.
        ramp_[i] = (static_cast<float>(i) / count - 0.5f) * 2.0f;
        // case 7: down ramp, +1..-1 falling.
        dramp_[i] = (0.5f - static_cast<float>(i) / count) * 2.0f;
    }
    // case 4: triangle, -1..+1..-1.
    for (int i = 0; i < count / 2; ++i)
    {
        tri_[i] = -1.0f + (static_cast<float>(i) * 2.0f / (count / 2));
    }
    for (int i = count / 2; i < count; ++i)
    {
        tri_[i] = 1.0f - (static_cast<float>(i - count / 2) * 2.0f / (count / 2));
    }
}

// operate() — lfo.c, rewritten per-sample (Bristol works on whole blocks
// with KEYON flags; here the Trigger pin carries the sync edge, and the
// S&H input is read per-sample at the wrap, same as Bristol's ib[obp]).
void Lfo::render(const float* shIn, const float* trigger, float* out, int frames)
{
    for (int n = 0; n < frames; ++n)
    {
        // Sync (lfo.c): KEYON/REON + sync flag resets the phase to 0.
        const bool tr = trigger && trigger[n] > 0.5f;
        if (sync_ && tr && !prevTrigger_)
        {
            phase_ = 0.0f;
        }
        prevTrigger_ = tr;

        int idx = static_cast<int>(phase_);
        if (idx < 0)
        {
            idx = 0;
        }
        if (idx >= kWaveSize)
        {
            idx = kWaveSize - 1;
        }

        switch (waveform_)
        {
            case kTri:
                out[n] = tri_[idx];
                break;
            case kSquare:
                out[n] = square_[idx];
                break;
            case kSandH:
                out[n] = sandh_;
                break;
            case kSine:
                out[n] = sine_[idx];
                break;
            case kRamp:
                out[n] = ramp_[idx];
                break;
            case kDownRamp:
                out[n] = dramp_[idx];
                break;
            default:
                out[n] = tri_[idx];
                break;
        }

        // Advance the phase (lfo.c): wtp += freq, wrap at LFO_WAVE_SZE.
        // On wrap, sample & hold takes the input value at this sample.
        phase_ += step_;
        if (phase_ >= kWaveSize)
        {
            phase_ -= kWaveSize;
            if (shIn)
            {
                sandh_ = shIn[n];
            }
        }
        if (phase_ < 0.0f)
        {
            phase_ += kWaveSize;
        }
    }
}

} // namespace lfo

// Added for the Pro-One port: Bristol lfo.c operate() writes all
// waveform tables from the same phase each sample.
namespace lfo {
void Lfo::renderMulti(const float* trigger, float* tri, float* square, float* sine, float* ramp, int frames)
{
    for (int n = 0; n < frames; ++n)
    {
        const bool tr = trigger && trigger[n] > 0.5f;
        if (sync_ && tr && !prevTrigger_)
        {
            phase_ = 0.0f;
        }
        prevTrigger_ = tr;
        int idx = static_cast<int>(phase_);
        if (idx < 0)
        {
            idx = 0;
        }
        if (idx >= kWaveSize)
        {
            idx = kWaveSize - 1;
        }
        if (tri)
        {
            tri[n] = tri_[idx];
        }
        if (square)
        {
            square[n] = square_[idx];
        }
        if (sine)
        {
            sine[n] = sine_[idx];
        }
        if (ramp)
        {
            ramp[n] = ramp_[idx];
        }
        phase_ += step_;
        if (phase_ >= kWaveSize)
        {
            phase_ -= kWaveSize;
        }
        if (phase_ < 0.0f)
        {
            phase_ += kWaveSize;
        }
    }
}
} // namespace lfo

// Added for the OB-X port: operateOBXPreops merges sine, square
// and S&H (sampled from the noise buffer) from one LFO phase.
namespace lfo {
void Lfo::renderMultiSH(const float* shIn, float* sine, float* square, float* sh, int frames)
{
    for (int n = 0; n < frames; ++n)
    {
        int idx = static_cast<int>(phase_);
        if (idx < 0)
        {
            idx = 0;
        }
        if (idx >= kWaveSize)
        {
            idx = kWaveSize - 1;
        }
        if (sine)
        {
            sine[n] = sine_[idx];
        }
        if (square)
        {
            square[n] = square_[idx];
        }
        if (sh)
        {
            sh[n] = sandh_;
        }
        phase_ += step_;
        if (phase_ >= kWaveSize)
        {
            phase_ -= kWaveSize;
            if (shIn)
            {
                sandh_ = shIn[n];
            }
        }
        if (phase_ < 0.0f)
        {
            phase_ += kWaveSize;
        }
    }
}
} // namespace lfo

// Added for the ARP 2600 port (see header).
namespace lfo {
void Lfo::renderClockSH(const float* shIn, const float* trigger, float* clock, float* sh, int frames)
{
    for (int n = 0; n < frames; ++n)
    {
        const bool tr = trigger && trigger[n] > 0.5f;
        if (sync_ && tr && !prevTrigger_)
        {
            phase_ = 0.0f;
        }
        prevTrigger_ = tr;
        int idx = static_cast<int>(phase_);
        if (idx < 0)
        {
            idx = 0;
        }
        if (idx >= kWaveSize)
        {
            idx = kWaveSize - 1;
        }
        if (clock)
        {
            clock[n] = tri_[idx];
        }
        if (sh)
        {
            sh[n] = sandh_;
        }
        phase_ += step_;
        if (phase_ >= kWaveSize)
        {
            phase_ -= kWaveSize;
            if (shIn)
            {
                sandh_ = shIn[n];
            }
        }
        if (phase_ < 0.0f)
        {
            phase_ += kWaveSize;
        }
    }
}
} // namespace lfo

// Added for the Explorer/Voyager port (see header).
namespace lfo {
void Lfo::renderTriDrampSH(const float* shIn, const float* trigger, float* tri, float* dramp, float* sh, int frames)
{
    for (int n = 0; n < frames; ++n)
    {
        const bool tr = trigger && trigger[n] > 0.5f;
        if (sync_ && tr && !prevTrigger_)
        {
            phase_ = 0.0f;
        }
        prevTrigger_ = tr;
        int idx = static_cast<int>(phase_);
        if (idx < 0)
        {
            idx = 0;
        }
        if (idx >= kWaveSize)
        {
            idx = kWaveSize - 1;
        }
        if (tri)
        {
            tri[n] = tri_[idx];
        }
        if (dramp)
        {
            dramp[n] = dramp_[idx];
        }
        if (sh)
        {
            sh[n] = sandh_;
        }
        phase_ += step_;
        if (phase_ >= kWaveSize)
        {
            phase_ -= kWaveSize;
            if (shIn)
            {
                sandh_ = shIn[n];
            }
        }
        if (phase_ < 0.0f)
        {
            phase_ += kWaveSize;
        }
    }
}
} // namespace lfo

// Added for the Realistic MG-1 port: mg1Preops wires lfo.c
// io[1] tri, io[2] square and io[3] S&H (sampled from io[0]
// noise at wrap) from one phase; sync param 1 resets on
// trigger edge.
namespace lfo {
void Lfo::renderTriSquareSH(const float* shIn, const float* trigger, float* tri, float* square, float* sh, int frames)
{
    for (int n = 0; n < frames; ++n)
    {
        const bool tr = trigger && trigger[n] > 0.5f;
        if (sync_ && tr && !prevTrigger_)
        {
            phase_ = 0.0f;
        }
        prevTrigger_ = tr;
        int idx = static_cast<int>(phase_);
        if (idx < 0)
        {
            idx = 0;
        }
        if (idx >= kWaveSize)
        {
            idx = kWaveSize - 1;
        }
        if (tri)
        {
            tri[n] = tri_[idx];
        }
        if (square)
        {
            square[n] = square_[idx];
        }
        if (sh)
        {
            sh[n] = sandh_;
        }
        phase_ += step_;
        if (phase_ >= kWaveSize)
        {
            phase_ -= kWaveSize;
            if (shIn)
            {
                sandh_ = shIn[n];
            }
        }
        if (phase_ < 0.0f)
        {
            phase_ += kWaveSize;
        }
    }
}
} // namespace lfo
