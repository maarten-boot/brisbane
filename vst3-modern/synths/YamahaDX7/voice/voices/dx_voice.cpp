/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#include "dx_voice.h"
#include <algorithm>
#include <cmath>
#include <cstring>

void DxVoice::setSampleRate(double sr)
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

void DxVoice::update(const Params& p)
{
    params_ = p;
    // Algorithm selectors: last nonzero wins (sequential
    // dispatch order in loadMemory); none on = unchanged.
    for (int i = 0; i < 24; ++i)
    {
        if (params_.d[120 + i] > 0.5f)
        {
            algo_ = i;
        }
    }
}

void DxVoice::applyParams(Voice& v) const
{
    for (int o = 0; o < 6; ++o)
    {
        const float* m = params_.d + o * 20;
        auto& op = v.op[o];
        op.setTune(m[1]);
        op.setTranspose((int) std::lround(m[2]));
        op.setGain(m[3]);
        op.setKeyTracking(m[4] == 0.0f); // DX_KEY set when mem+4 == 0
        op.setAttack(m[5]);
        op.setDecay(m[6]);
        op.setSustain(m[7]);
        op.setRelease(m[8]);
        op.setVelocityTracking(m[9]);
        op.setOgc(m[12] != 0.0f);
        op.setL1(m[13]);
        op.setAttack2(m[14]);
        op.setL2(m[15]);
        op.setCc1(params_.cc1);
        op.setVelocity(v.velocity);
    }
}

void DxVoice::noteOn(int note, float velocity)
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
    // Glide (126/100): glide = value^2 * glidemax (5 s), from
    // the last played pitch.
    const float glide = params_.d[145];
    const double glideSeconds = (double) glide * glide * 5.0;
    slot->glideStep = 0.0f;
    slot->pitchSemis = (float) note;
    if (lastNote_ >= 0 && glideSeconds > 0.0 && lastNote_ != note)
    {
        slot->pitchSemis = (float) lastNote_;
        slot->glideStep = (float) (std::abs((float) note - slot->pitchSemis) / (glideSeconds * sampleRate_));
    }
    lastNote_ = note;
    applyParams(*slot);
    for (auto& op : slot->op)
    {
        op.setSampleRate(sampleRate_);
        op.setVelocity(velocity);
        op.noteOn();
    }
}

void DxVoice::noteOff(int note)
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

void DxVoice::allNotesOff(bool soundOff)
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

bool DxVoice::isActive() const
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

// DXalgoN routing, transcribed case by case from bristoldx.c.
// op(ind, in, out): dxOpOne(ind, kb, buf[in], buf[out]) with
// ib = baseStep + buf[in] * igain (see header). Output
// accumulates into buf[out]. merge(buf, panOp): bufmerge to
// right/left with mix[0].vol * mix[panOp].pan / (1-pan).
void DxVoice::renderVoice(Voice& v, int frames, float* left, float* right)
{
    const float vol = params_.d[146];
    const float cc1 = params_.cc1;
    const float lfoStep = 0.001f + cc1 / 2.0f;

    for (int b = 0; b < 5; ++b)
    {
        std::fill(buf_[b].begin(), buf_[b].begin() + frames, 0.0f);
    }

    auto zero = [&](int b) { std::fill(buf_[b].begin(), buf_[b].begin() + frames, 0.0f); };
    auto op = [&](int ind, int in, int out) {
        float igain = params_.d[ind * 20 + 0] * 4.0f;
        if (params_.d[ind * 20 + 11] != 0.0f) // DX_IGC
        {
            igain *= cc1;
        }
        v.op[ind].setLfoStep(lfoStep);
        v.op[ind].setCc1(cc1);
        v.op[ind].setVelocity(v.velocity);
        for (int i = 0; i < frames; ++i)
        {
            modBuf_[(size_t) i] = buf_[in][(size_t) i] * 1152.0f * igain;
        }
        v.op[ind].render(pitchBuf_.data(), nullptr, nullptr, modBuf_.data(), tmpBuf_.data(), frames);
        for (int i = 0; i < frames; ++i)
        {
            buf_[out][(size_t) i] += tmpBuf_[(size_t) i];
        }
    };
    auto merge = [&](int b, int panOp) {
        const float pan = params_.d[panOp * 20 + 10];
        for (int i = 0; i < frames; ++i)
        {
            right[i] += buf_[b][(size_t) i] * vol * pan;
            left[i] += buf_[b][(size_t) i] * vol * (1.0f - pan);
        }
    };
    // Algorithm 14 merges op4buf (stale/zero) left, carrier right.
    auto merge14 = [&](int panOp) {
        const float pan = params_.d[panOp * 20 + 10];
        for (int i = 0; i < frames; ++i)
        {
            right[i] += buf_[0][(size_t) i] * vol * pan;
            left[i] += buf_[4][(size_t) i] * vol * (1.0f - pan);
        }
    };

    switch (algo_)
    {
        case 0:
            op(0, 0, 1);
            op(3, 1, 2);
            merge(2, 3);
            zero(1);
            zero(2);
            op(1, 0, 1);
            op(4, 1, 2);
            merge(2, 4);
            zero(1);
            zero(2);
            op(2, 0, 1);
            op(5, 1, 2);
            merge(2, 5);
            break;
        case 1:
            op(0, 0, 1);
            op(1, 1, 2);
            op(2, 2, 0);
            merge(0, 2);
            zero(0);
            zero(1);
            zero(2);
            op(3, 0, 1);
            op(4, 1, 2);
            op(5, 2, 0);
            merge(0, 5);
            break;
        case 2:
        case 19:
        case 20:
            op(0, 0, 1);
            op(1, 1, 2);
            op(2, 1, 0);
            merge(2, 1);
            merge(0, 2);
            zero(0);
            zero(1);
            zero(2);
            op(3, 0, 1);
            op(4, 1, 2);
            op(5, 1, 0);
            merge(2, 4);
            merge(0, 5);
            break;
        case 3:
            zero(3);
            zero(4);
            op(0, 0, 1);
            op(1, 0, 1);
            op(2, 1, 3);
            zero(0);
            op(3, 0, 2);
            op(4, 0, 2);
            op(5, 2, 4);
            merge(3, 2);
            merge(4, 5);
            break;
        case 4:
        case 11:
            zero(3);
            op(0, 0, 1);
            op(1, 1, 2);
            op(2, 2, 3);
            merge(3, 2);
            zero(2);
            zero(3);
            op(3, 1, 2);
            op(4, 1, 2);
            op(5, 2, 3);
            merge(3, 5);
            break;
        case 5:
            zero(3);
            op(0, 0, 1);
            op(1, 1, 2);
            op(2, 2, 3);
            merge(3, 2);
            zero(2);
            zero(3);
            op(3, 1, 0);
            op(4, 0, 2);
            op(5, 0, 3);
            merge(2, 4);
            merge(3, 5);
            break;
        case 6:
            op(0, 0, 1);
            op(3, 1, 2);
            zero(3);
            op(1, 2, 3);
            merge(3, 1);
            zero(3);
            op(2, 2, 3);
            merge(3, 2);
            zero(3);
            op(4, 2, 3);
            merge(3, 4);
            zero(3);
            op(5, 2, 3);
            merge(3, 5);
            break;
        case 7:
        case 18:
            op(0, 0, 1);
            op(1, 0, 1);
            op(2, 1, 2);
            merge(2, 2);
            zero(2);
            zero(3);
            op(3, 0, 2);
            op(4, 2, 3);
            merge(3, 4);
            zero(3);
            op(5, 2, 3);
            merge(3, 5);
            break;
        case 8:
            op(0, 0, 1);
            op(1, 1, 0);
            merge(0, 1);
            zero(0);
            zero(1);
            zero(3);
            zero(4);
            op(2, 0, 1);
            op(3, 1, 2);
            op(4, 2, 3);
            op(5, 3, 4);
            merge(4, 5);
            break;
        case 9:
            zero(3);
            op(0, 0, 1);
            op(1, 0, 1);
            op(2, 0, 2);
            op(3, 2, 3);
            op(4, 3, 1);
            op(5, 1, 0);
            merge(0, 5);
            break;
        case 10:
            op(0, 1, 0);
            op(1, 0, 1);
            merge(1, 1);
            zero(3);
            zero(4);
            op(2, 3, 4);
            op(3, 2, 3);
            op(4, 3, 4);
            op(5, 4, 2);
            merge(2, 5);
            break;
        case 12:
            op(0, 0, 1);
            op(1, 1, 0);
            merge(0, 1);
            zero(3);
            zero(4);
            op(2, 3, 2);
            op(3, 3, 2);
            op(4, 2, 3);
            op(5, 3, 4);
            merge(4, 5);
            break;
        case 13:
            // Bristol merges op4buf, never written here: silent
            // from a fresh start (see header).
            zero(3);
            op(0, 3, 0);
            op(1, 3, 1);
            op(2, 1, 0);
            op(3, 3, 2);
            op(4, 2, 0);
            op(5, 0, 3);
            merge(4, 5);
            break;
        case 14:
            op(0, 0, 1);
            op(1, 1, 2);
            op(2, 2, 0);
            merge14(2);
            zero(0);
            zero(1);
            op(3, 0, 1);
            op(4, 1, 0);
            merge14(4);
            zero(0);
            zero(1);
            op(5, 1, 0);
            merge14(5);
            break;
        case 15:
            op(0, 0, 1);
            op(1, 1, 0);
            zero(2);
            op(2, 0, 2);
            merge(2, 2);
            zero(2);
            op(3, 0, 2);
            merge(2, 3);
            zero(2);
            op(4, 0, 2);
            merge(2, 4);
            zero(2);
            op(5, 0, 2);
            merge(2, 5);
            break;
        case 16:
            op(0, 0, 1);
            op(1, 1, 0);
            merge(0, 1);
            zero(3);
            op(2, 3, 2);
            op(3, 3, 2);
            op(4, 3, 2);
            op(5, 2, 3);
            merge(3, 5);
            break;
        case 17:
            op(0, 0, 1);
            op(1, 1, 0);
            merge(0, 1);
            zero(3);
            op(2, 3, 2);
            op(3, 2, 3);
            merge(3, 3);
            zero(3);
            op(4, 2, 3);
            merge(3, 4);
            zero(3);
            op(5, 2, 3);
            merge(3, 5);
            break;
        case 21:
        case 22:
            op(0, 1, 0);
            op(1, 0, 1);
            merge(1, 1);
            op(2, 0, 2);
            merge(2, 2);
            zero(2);
            op(3, 0, 2);
            merge(2, 3);
            zero(2);
            op(4, 0, 2);
            merge(2, 4);
            zero(2);
            op(5, 0, 2);
            merge(2, 5);
            break;
        case 23:
            op(0, 0, 1);
            merge(1, 0);
            op(1, 0, 2);
            merge(2, 1);
            zero(2);
            op(2, 0, 2);
            merge(2, 2);
            zero(2);
            op(3, 0, 2);
            merge(2, 3);
            zero(2);
            op(4, 0, 2);
            merge(2, 4);
            zero(2);
            op(5, 0, 2);
            merge(2, 5);
            break;
        default:
            break;
    }
}

void DxVoice::render(int frames, float* outL, float* outR)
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
    ensure(tmpBuf_);
    ensure(modBuf_);
    for (auto& b : buf_)
    {
        ensure(b);
    }

    // Re-apply operator params to sounding voices on change
    // (panel edits / memory load dispatch to the engine).
    if (!appliedValid_ || std::memcmp(applied_, params_.d, sizeof(applied_)) != 0)
    {
        for (auto& v : voices_)
        {
            if (v.active)
            {
                applyParams(v);
            }
        }
        std::memcpy(applied_, params_.d, sizeof(applied_));
        appliedValid_ = true;
    }

    std::vector<float> mixL((size_t) frames, 0.0f), mixR((size_t) frames, 0.0f);
    for (auto& v : voices_)
    {
        if (!v.active)
        {
            continue;
        }
        const float target = (float) v.note + params_.bendSemis;
        for (int i = 0; i < frames; ++i)
        {
            if (v.glideStep > 0.0f)
            {
                const float diff = target - v.pitchSemis;
                if (std::abs(diff) <= v.glideStep)
                {
                    v.pitchSemis = target;
                    v.glideStep = 0.0f;
                }
                else
                {
                    v.pitchSemis += diff > 0.0f ? v.glideStep : -v.glideStep;
                }
            }
            else
            {
                v.pitchSemis = target;
            }
            pitchBuf_[(size_t) i] = 0.5f + (v.pitchSemis - 69.0f) / 120.0f;
        }
        renderVoice(v, frames, mixL.data(), mixR.data());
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

    // DXalgoNpostops: left/right * 8, platform normalisation
    // /16 (see header: factory peak 1.30 at /8, 0.65 at /16).
    for (int i = 0; i < frames; ++i)
    {
        outL[i] = mixL[(size_t) i] * 0.5f;
        outR[i] = mixR[(size_t) i] * 0.5f;
    }
}
