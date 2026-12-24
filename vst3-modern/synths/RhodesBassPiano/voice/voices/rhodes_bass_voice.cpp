/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#include "rhodes_bass_voice.h"
#include <algorithm>
#include <cmath>
#include <cstring>

int RhodesBassVoice::programme() const
{
    return params_.engineProgramme;
}

void RhodesBassVoice::setSampleRate(double sr)
{
    sampleRate_ = sr > 0 ? sr : 44100.0;
    for (auto& v : voices_)
    {
        for (auto& op : v.op)
        {
            op.setSampleRate(sampleRate_);
        }
    }
}

void RhodesBassVoice::applyProgramme(Voice& v, int prog) const
{
    const float* mem = kRhodesProgrammes[prog];
    for (int o = 0; o < 6; ++o)
    {
        const float* m = mem + o * 20;
        auto& op = v.op[o];
        op.setTune(m[1]);
        op.setTranspose((int) m[2]);
        op.setGain(m[3]);
        op.setKeyTracking(m[4] == 0.0f); // DX_KEY set when mem+4 == 0
        op.setAttack(m[5]);
        op.setDecay(m[6]);
        op.setSustain(m[7]);
        op.setRelease(m[8]);
        op.setVelocityTracking(m[9]);
        op.setL1(m[12]);
        op.setAttack2(m[13]);
        op.setL2(m[14]);
        // m[15] -> dxop param 12: no case in dxop.c, ignored.
    }
}

void RhodesBassVoice::noteOn(int note, float velocity)
{
    Voice* slot = nullptr;
    for (auto& v : voices_)
    {
        if (v.active && v.note == note)
        {
            slot = &v;
        }
    }
    if (slot == nullptr)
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
    if (slot == nullptr)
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
    slot->note = note;
    slot->velocity = velocity;
    slot->age = ++ageCounter_;
    applyProgramme(*slot, programme());
    for (auto& op : slot->op)
    {
        op.setSampleRate(sampleRate_);
        op.setVelocity(velocity);
        op.noteOn();
    }
}

void RhodesBassVoice::noteOff(int note)
{
    for (auto& v : voices_)
    {
        if (v.active && v.note == note && v.gate)
        {
            v.gate = false;
            for (auto& op : v.op)
            {
                op.noteOff(); // pitch kept through release
            }
        }
    }
}

void RhodesBassVoice::allNotesOff(bool soundOff)
{
    for (auto& v : voices_)
    {
        if (soundOff)
        {
            v.active = false;
            v.gate = false;
            for (auto& op : v.op)
            {
                op.reset();
            }
        }
        else if (v.active && v.gate)
        {
            v.gate = false;
            for (auto& op : v.op)
            {
                op.noteOff();
            }
        }
    }
}

bool RhodesBassVoice::isActive() const
{
    for (const auto& v : voices_)
    {
        if (v.active)
        {
            return true;
        }
    }
    return false;
}

// DXalgoN case 3 (all Rhodes programmes):
//   op0 -> bufB, op1 -> bufB (accumulates), op2 in bufB -> bufD,
//   out pan mix[2]; op3 -> bufC, op4 -> bufC, op5 in bufC -> bufE
//   (bufA reused), out pan mix[5].
// dxOpOne: ib = baseStep + modulatorSum * igain (Bristol units);
// ported operator output is Bristol/1152, so the step-unit mod
// input is modulatorSum * 1152 * igain.
void RhodesBassVoice::renderVoice(Voice& v, int frames, float* left, float* right)
{
    const float* mem = kRhodesProgrammes[programme()];
    const float vol = params_.engineVolume;
    const float cc1 = params_.cc1;
    const float lfoStep = 0.001f + cc1 / 2.0f;

    auto runOp = [&](int o, const float* modSum, float* out, bool accumulate) {
        float igain = mem[o * 20 + 0] * 4.0f;
        if (mem[o * 20 + 11] != 0.0f) // DX_IGC
        {
            igain *= cc1;
        }
        v.op[o].setLfoStep(lfoStep);
        v.op[o].setVelocity(v.velocity);
        if (modSum != nullptr)
        {
            for (int i = 0; i < frames; ++i)
            {
                modBuf_[(size_t) i] = modSum[i] * 1152.0f * igain;
            }
            v.op[o].render(pitchBuf_.data(), nullptr, nullptr, modBuf_.data(), bufA_.data(), frames);
        }
        else
        {
            v.op[o].render(pitchBuf_.data(), nullptr, nullptr, nullptr, bufA_.data(), frames);
        }
        if (accumulate)
        {
            for (int i = 0; i < frames; ++i)
            {
                out[i] += bufA_[(size_t) i];
            }
        }
        else
        {
            std::copy(bufA_.begin(), bufA_.begin() + frames, out);
        }
    };

    // bufB = op0 + op1, bufD = op2(bufB)
    runOp(0, nullptr, bufB_.data(), false);
    runOp(1, nullptr, bufB_.data(), true);
    runOp(2, bufB_.data(), bufD_.data(), false);
    const float pan2 = mem[2 * 20 + 10];
    for (int i = 0; i < frames; ++i)
    {
        right[i] += bufD_[(size_t) i] * vol * pan2;
        left[i] += bufD_[(size_t) i] * vol * (1.0f - pan2);
    }
    // bufC = op3 + op4, bufD = op5(bufC)
    runOp(3, nullptr, bufC_.data(), false);
    runOp(4, nullptr, bufC_.data(), true);
    runOp(5, bufC_.data(), bufD_.data(), false);
    const float pan5 = mem[5 * 20 + 10];
    for (int i = 0; i < frames; ++i)
    {
        right[i] += bufD_[(size_t) i] * vol * pan5;
        left[i] += bufD_[(size_t) i] * vol * (1.0f - pan5);
    }
}

void RhodesBassVoice::render(int frames, float* outL, float* outR)
{
    if (frames <= 0)
    {
        return;
    }
    auto ensure = [frames](std::vector<float>& b) {
        if ((int) b.size() < frames)
        {
            b.assign((size_t) frames, 0.0f);
        }
    };
    ensure(pitchBuf_);
    ensure(trigBuf_);
    ensure(gateBuf_);
    ensure(bufA_);
    ensure(bufB_);
    ensure(bufC_);
    ensure(bufD_);
    ensure(modBuf_);
    ensure(mixL_);
    ensure(mixR_);
    std::fill(mixL_.begin(), mixL_.begin() + frames, 0.0f);
    std::fill(mixR_.begin(), mixR_.begin() + frames, 0.0f);

    const int prog = programme();
    if (prog != appliedProgramme_)
    {
        // Programme change re-dispatches operator params to the
        // engine (all voices), as rBassProgramme does.
        for (auto& v : voices_)
        {
            if (v.active)
            {
                applyProgramme(v, prog);
            }
        }
        appliedProgramme_ = prog;
    }

    for (auto& v : voices_)
    {
        if (!v.active)
        {
            continue;
        }
        const float pitch = 0.5f + ((float) v.note - 69.0f + params_.bendSemis) / 120.0f;
        std::fill(pitchBuf_.begin(), pitchBuf_.begin() + frames, pitch);
        renderVoice(v, frames, mixL_.data(), mixR_.data());
        bool done = true;
        for (auto& op : v.op)
        {
            if (!op.isDone())
            {
                done = false;
            }
        }
        if (done && !v.gate)
        {
            v.active = false;
        }
    }

    // DXalgoNpostops: left/right * 8, no chorus effect on the
    // DX engine (bristolDXInit). Platform normalisation /8
    // cancels postops; measured single-note peak in audit.
    for (int i = 0; i < frames; ++i)
    {
        outL[i] = mixL_[(size_t) i] * 8.0f / 8.0f;
        outR[i] = mixR_[(size_t) i] * 8.0f / 8.0f;
    }
}
