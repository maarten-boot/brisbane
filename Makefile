# Brisbane: one place to build the VST3 plugins ("vst") and the standalone apps ("bin"). Run "make" for the list.
# Thin wrapper around project-brisbane/tools/*.sh. Part of Brisbane (GPLv3); see CREDITS.

JOBS   ?= 2
SYNTHS ?=
OUT    ?= $(CURDIR)/tmp

T := $(CURDIR)/project-brisbane/tools
# a subset gets its own build dirs, so the full ones keep all 40
SUB := $(if $(strip $(SYNTHS)),-part)
WIN_DIR   ?= $(OUT)/v3w$(SUB)
LINUX_DIR ?= $(OUT)/v3c$(SUB)
HOST_DIR  ?= $(OUT)/v3p3$(SUB)
DIST      ?= $(OUT)/dist$(SUB)

export JOBS

.DEFAULT_GOAL := help
.NOTPARALLEL:
.PHONY: help all bin vst windows windows-bin windows-vst linux linux-bin linux-vst host host-bin host-vst \
	dist dist-windows dist-linux list check check-full clean clean-windows clean-linux clean-host clean-dist

help:
	@echo "make windows | windows-bin | windows-vst   Windows x86_64 (cross build): both, apps, plugins"
	@echo "make linux   | linux-bin   | linux-vst     Linux for everyone (Ubuntu 24.04 container, podman)"
	@echo "make host    | host-bin    | host-vst      Linux for this machine only (its own glibc)"
	@echo "make all     | bin         | vst           windows + linux"
	@echo "make dist    | dist-windows | dist-linux   build, then pack into $(DIST)"
	@echo "make check   | check-full                 test the built apps: 5 synths | all 40 (CHECK=\"classic-size\")"
	@echo "make list                                  synth names"
	@echo "make clean | clean-windows | clean-linux | clean-host | clean-dist   remove build dirs (SYNTHS= -> *-part only)"
	@echo
	@echo "options: JOBS=2   SYNTHS=\"MoogMinimoog SID\" (subset, own build dirs *-part)"
	@echo "results: $(WIN_DIR)  $(LINUX_DIR)  $(HOST_DIR)"
	@echo "         synths/<name>/Bristol<name>_artefacts/Release/{VST3,Standalone}/"

all: windows linux
bin: windows-bin linux-bin
vst: windows-vst linux-vst

windows:     ; WHAT=all $(T)/build-vst3-win.sh $(WIN_DIR) $(SYNTHS)
windows-bin: ; WHAT=bin $(T)/build-vst3-win.sh $(WIN_DIR) $(SYNTHS)
windows-vst: ; WHAT=vst $(T)/build-vst3-win.sh $(WIN_DIR) $(SYNTHS)

linux:       ; WHAT=all $(T)/build-vst3-compat.sh $(LINUX_DIR) $(SYNTHS)
linux-bin:   ; WHAT=bin $(T)/build-vst3-compat.sh $(LINUX_DIR) $(SYNTHS)
linux-vst:   ; WHAT=vst $(T)/build-vst3-compat.sh $(LINUX_DIR) $(SYNTHS)

host:        ; WHAT=all $(T)/build-vst3.sh $(HOST_DIR) $(SYNTHS)
host-bin:    ; WHAT=bin $(T)/build-vst3.sh $(HOST_DIR) $(SYNTHS)
host-vst:    ; WHAT=vst $(T)/build-vst3.sh $(HOST_DIR) $(SYNTHS)

dist: dist-windows dist-linux
dist-windows: windows
	mkdir -p $(DIST)
	$(T)/pack-win.sh $(WIN_DIR) $(DIST)/brisbane-win64.zip
dist-linux: linux
	mkdir -p $(DIST)
	$(T)/pack-linux.sh $(LINUX_DIR) $(DIST)/brisbane-u2404.tar.gz

# CHECK="classic-size presets": only those tests; quiet, logs in tmp/check
check: ; @SYNTHS="$(SYNTHS)" $(T)/check-all.sh quick $(CHECK)
check-full: ; @SYNTHS="$(SYNTHS)" $(T)/check-all.sh full $(CHECK)

list:
	@ls vst3-modern/synths

# only the build output dirs above; tmp/juce-*, tmp/toolchains and other tmp/ files stay
clean: clean-windows clean-linux clean-host clean-dist
clean-windows: ; rm -rf $(WIN_DIR)
clean-linux:   ; rm -rf $(LINUX_DIR)
clean-host:    ; rm -rf $(HOST_DIR)
clean-dist:    ; rm -rf $(DIST)
