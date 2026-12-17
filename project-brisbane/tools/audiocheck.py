#!/usr/bin/env python3
# Brisbane P4.3 helper for minidaw-vst3.sh (T-V8..T-V11, Spec S-V4, S-V9, S-V10).
#   audiocheck.py mkmid <out.mid>                  test take: 4 single notes, then a chord (mono and poly synths)
#   audiocheck.py stats <file.wav>...              peak/RMS in dBFS per file; rc 1 if one is silent (peak < SILENT dBFS)
#   audiocheck.py compare <a.wav> <b.wav>          envdiff: mean |difference| of the 50 ms RMS envelopes (frames above -70 dBFS);
#                                                  specdiff: same for the 2048-point spectra (bins within 60 dB of the loudest); diff = max
#   audiocheck.py tweak <project.json> <track>     halves every APVTS parameter in the track's instrument state in place
#   audiocheck.py paramscript <report> <track>     P4.4/G19: from a mini-daw `params <track>` report, print `param` script lines
#                                                  halving every non-zero, writable, visible parameter (not the "MIDI CC" proxies)
# Env: SILENT (default -60).
import base64, json, math, os, re, struct, sys, wave
import numpy as np


def mkmid(path):
    tpq, ev = 480, []  # (tick, bytes)
    t = 0
    for n in (48, 55, 60, 64):  # C3 G3 C4 E4, 1/4 note each at 120 bpm (0.5 s)
        ev += [(t, bytes([0x90, n, 100])), (t + tpq - 20, bytes([0x80, n, 0]))]
        t += tpq
    for n in (60, 64, 67):  # C major chord, 2 beats
        ev.append((t, bytes([0x90, n, 100])))
    for n in (60, 64, 67):
        ev.append((t + 2 * tpq, bytes([0x80, n, 0])))
    ev.sort(key=lambda e: (e[0], e[1][0] == 0x90))
    trk, last = b"\x00\xff\x51\x03\x07\xa1\x20", 0  # tempo 500000 us/beat

    def vlq(v):
        out = [v & 0x7F]
        v >>= 7
        while v:
            out.insert(0, (v & 0x7F) | 0x80)
            v >>= 7
        return bytes(out)

    for tick, b in ev:
        trk += vlq(tick - last) + b
        last = tick
    trk += vlq(tpq) + b"\xff\x2f\x00"
    with open(path, "wb") as f:
        f.write(b"MThd" + struct.pack(">IHHH", 6, 0, 1, tpq))
        f.write(b"MTrk" + struct.pack(">I", len(trk)) + trk)


def load(path):
    with wave.open(path, "rb") as w:
        n, ch, sw, rate = w.getnframes(), w.getnchannels(), w.getsampwidth(), w.getframerate()
        raw = w.readframes(n)
    if sw == 2:
        x = np.frombuffer(raw, "<i2").astype(np.float64) / 32768.0
    elif sw == 3:
        b = np.frombuffer(raw, np.uint8).reshape(-1, 3)
        v = (b[:, 0].astype(np.int32) | (b[:, 1].astype(np.int32) << 8) | (b[:, 2].astype(np.int32) << 16))
        v[v >= 1 << 23] -= 1 << 24
        x = v.astype(np.float64) / float(1 << 23)
    elif sw == 4:
        x = np.frombuffer(raw, "<i4").astype(np.float64) / float(1 << 31)
    else:
        raise SystemExit(f"{path}: unsupported sample width {sw}")
    return x.reshape(-1, ch), rate


def db(v):
    return 20 * math.log10(v) if v > 1e-12 else -240.0


def stats(paths):
    silent_db = float(os.environ.get("SILENT", "-60"))
    rc = 0
    for p in paths:
        x, rate = load(p)
        peak, rms = float(np.max(np.abs(x))) if x.size else 0.0, float(np.sqrt(np.mean(x**2))) if x.size else 0.0
        bad = (not np.all(np.isfinite(x))) or db(peak) < silent_db
        rc |= bad
        print(f"{'SILENT' if bad else 'SOUND'} peak={db(peak):.1f} rms={db(rms):.1f} len={len(x) / rate:.2f}s {p}")
    return rc


def env(path):
    x, rate = load(path)
    m = x.mean(axis=1)
    hop = int(rate * 0.05)
    k = len(m) // hop
    return np.array([db(float(np.sqrt(np.mean(m[i * hop:(i + 1) * hop] ** 2)))) for i in range(k)])


def spec(path):
    x, rate = load(path)
    m = x.mean(axis=1)
    n, hop = 2048, 1024
    k = max(0, (len(m) - n) // hop)
    w = np.hanning(n)
    f = np.array([np.abs(np.fft.rfft(m[i * hop:i * hop + n] * w)) for i in range(k)])
    return 20 * np.log10(np.maximum(f, 1e-9))


def compare(a, b):
    ea, eb = env(a), env(b)
    k = min(len(ea), len(eb))
    ea, eb = ea[:k], eb[:k]
    mask = (ea > -70) | (eb > -70)
    d = float(np.mean(np.abs(ea[mask] - eb[mask]))) if mask.any() else 0.0
    sa, sb = spec(a), spec(b)
    k = min(len(sa), len(sb))
    sa, sb = sa[:k], sb[:k]
    top = max(float(sa.max()) if sa.size else -180, float(sb.max()) if sb.size else -180)
    m2 = (sa > top - 60) | (sb > top - 60)  # bins within 60 dB of the loudest
    sd = float(np.mean(np.abs(sa[m2] - sb[m2]))) if m2.any() else 0.0
    print(f"envdiff={d:.2f}dB specdiff={sd:.2f}dB frames={int(mask.sum())} diff={max(d, sd):.2f}dB")
    return 0


def tweak(path, track):
    pj = json.load(open(path))
    t = next(t for t in pj["tracks"] if t["number"] == int(track))
    st = base64.b64decode(t["instrument"]["state"])
    i = st.find(b"VC2!")
    if i < 0:
        raise SystemExit("no JUCE XML state (VC2!) in instrument state")
    size = struct.unpack_from("<I", st, i + 4)[0]
    xml = st[i + 8:i + 8 + size]
    pat = rb'(<PARAM id="[^"]*" value=")([-0-9.eE+]+)(")'
    new = re.sub(pat, lambda m: m.group(1) + repr(_nv(float(m.group(2)))).encode() + m.group(3), xml)
    n = len(re.findall(pat, xml))
    st = st[:i + 4] + struct.pack("<I", len(new)) + new + st[i + 8 + size:]
    t["instrument"]["state"] = base64.b64encode(st).decode()
    json.dump(pj, open(path, "w"), indent=1)
    print(f"tweaked {n} parameters")
    return 0 if n else 1


def _nv(v):  # halve every non-zero parameter: a clear change that rarely silences the synth
    return v * 0.5


PARAM_RE = re.compile(r'^\s+param (\d+)\s+"(.*)"\s+(\S+)\s+"(.*)"(.*)$')


def paramscript(report, track):
    n = 0
    for line in open(report, errors="replace"):
        m = PARAM_RE.match(line)
        if not m:
            continue
        pid, name, val, flags = m.group(1), m.group(2), float(m.group(3)), m.group(5).split()
        if name.startswith("MIDI CC ") or "read-only" in flags or "hidden" in flags or val == 0:
            continue
        print(f"param {track} {pid} {_nv(val):.6f}")
        n += 1
    print(f"paramscript: {n} parameters", file=sys.stderr)
    return 0 if n else 1


if __name__ == "__main__":
    cmd, args = sys.argv[1], sys.argv[2:]
    sys.exit({"mkmid": lambda: mkmid(*args) or 0, "stats": lambda: stats(args), "compare": lambda: compare(*args),
              "tweak": lambda: tweak(*args), "paramscript": lambda: paramscript(*args)}[cmd]())
