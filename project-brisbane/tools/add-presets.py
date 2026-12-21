#!/usr/bin/env python3
"""add-presets.py <synth>... : P4.7 presets (Spec S-V19) for synths whose editor has a kDeviceSync table and whose
shim keeps Bristol memory slots. Edits, once per synth (skips a synth already done):
  BrightonBridge.h   declares bjMemoryEnsureSeeded(), bjMemoryLoadViaPanel()
  BrightonShim.c     defines them (seed the factory memories; Brighton's own loadMemory with the panel open)
  PluginEditor.cpp   brisbanePresetMap() from kDeviceSync (MAIN_PANEL env: main panel index, default 0)
  PluginProcessor.h  bj::Presets presets (after uiKeys)
  PluginProcessor.cpp createEditor passes &presets to bj::EditorHost
Run from the repo top. Brisbane project, GPLv3+."""
import os
import re
import sys

TOP = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))


def edit(path, fn):
    s = open(path).read()
    t = fn(s)
    if t != s:
        open(path, 'w').write(t)


def one(synth, panel):
    src = os.path.join(TOP, 'vst3-modern', 'synths', synth, 'Source')
    shim = open(os.path.join(src, 'BrightonShim.c')).read()
    if 'bjMemoryEnsureSeeded' in shim:
        print(synth, 'already done')
        return
    m = re.search(r'^static guiSynth (\w+);', shim, re.M)
    if not m:
        sys.exit(f'{synth}: no static guiSynth in BrightonShim.c')
    g = m.group(1)
    # OberheimObxa's shim has bjMemorySeed(void)
    seedarg = '' if re.search(r'static void bjMemorySeed\(void\)', shim) else '&' + g

    def bridge(s):
        a = 'void bjMemorySeedFromCurrent(void);\n'
        assert s.count(a) == 1, synth + ' bridge'
        return s.replace(a, a + '''/* P4.7 presets (BjPresets.h): seed the factory memories without a panel; load a slot through Brighton's own
 * loadMemory (the panel's callbacks fire, as its Load button does); -1 without a panel or for an empty slot. */
void bjMemoryEnsureSeeded(void);
int bjMemoryLoadViaPanel(int slot);
''')
    edit(os.path.join(src, 'BrightonBridge.h'), bridge)

    def shimfn(s):
        return s.rstrip('\n') + f'''

/* P4.7 presets (Brisbane, BjPresets.h) */
void bjMemoryEnsureSeeded(void)
{{
	bjMemorySeed({seedarg});
}}

int bjMemoryLoadViaPanel(int slot)
{{
	if ({g}.win == 0 || {g}.mem.param == 0)
		return -1;
	return loadMemory(&{g}, {g}.name, 0, slot - {g}.mbi, {g}.mem.active, 0, 0);
}}
'''
    edit(os.path.join(src, 'BrightonShim.c'), shimfn)

    def editor(s):
        assert 'kDeviceSync' in s, synth + ' kDeviceSync'
        s = re.sub(r'(#include "PluginEditor.h"\n)', r'\1#include "BjPresets.h"\n', s, count=1)
        assert 'BjPresets.h' in s, synth + ' editor include'
        arg = f', {panel}' if panel else ''
        return s.rstrip('\n') + f'''

// P4.7 presets: the memories' device values back to host parameters (BjPresets.h)
std::vector<bj::PresetMapEntry> brisbanePresetMap()
{{
    return bj::presetMap(kDeviceSync{arg});
}}
'''
    edit(os.path.join(src, 'PluginEditor.cpp'), editor)

    def proch(s):
        s = s.replace('#include "BjUiKeys.h"\n', '#include "BjPresets.h"\n#include "BjUiKeys.h"\n', 1)
        lines = s.split('\n')
        i = [k for k, l in enumerate(lines) if 'bj::UiKeys uiKeys' in l][0]
        lines.insert(i + 1, '    bj::Presets presets{apvts, {bjMemoryEnsureSeeded, bjMemoryExport, bjMemoryLoadViaPanel, '
                            'BJ_MEMORY_SLOTS, BJ_MEMORY_ACTIVE, brisbanePresetMap}}; // P4.7 presets (Simple view)')
        s = '\n'.join(lines)
        # declaration before the class
        m = re.search(r'\nclass \w+\s*:\s*public juce::AudioProcessor', s)
        assert m, synth + ' class'
        return s[:m.start()] + '\nstd::vector<bj::PresetMapEntry> brisbanePresetMap(); // PluginEditor.cpp (P4.7)\n' + s[m.start():]
    edit(os.path.join(src, 'PluginProcessor.h'), proch)

    def procc(s):
        a = ', true, &uiKeys);'
        assert s.count(a) == 1, synth + ' createEditor'
        return s.replace(a, ', true, &uiKeys, &presets);')
    edit(os.path.join(src, 'PluginProcessor.cpp'), procc)
    print(synth, 'ok', g)


if __name__ == '__main__':
    panel = int(os.environ.get('MAIN_PANEL', '0'))
    for s in sys.argv[1:]:
        one(s, panel)
