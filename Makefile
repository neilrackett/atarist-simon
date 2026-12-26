# Copyright (C) 2026 Neil Rackett
# SPDX-License-Identifier: GPL-3.0-or-later
# Simon: a Simon the Sorcerer engine for the Atari ST, TT and Falcon.
#
#   STCMD_NO_TTY=1 stcmd make   dist/SIMON.TOS, one program for every
#                               machine (the default; the cross compiler is
#                               in atarist-toolkit-docker's container)
#   make data                   host: tmp/Simon1's files (the DOS CD's),
#                               tmp/amiga's (the Amiga's disks) and
#                               tmp/demo's (the CD demo's zip), where they
#                               are, checked, copied and converted into
#                               dist/DATA/DOSCD, OCS and DEMO
#                               (tools/convert.py)
#   make play                   host: build.sh, then the program in a Hatari
#                               window (MACHINE=st, ste, tt or falcon)
#   make test                   host: build.sh, then the intro run headless in
#                               Hatari, with screenshots in tmp/runs
#   make host                   host: the engine built for the host, headless
#                               (build/host/simon, tests/host), with ASan
#   make hosttest               host: that build run through the game's first
#                               125 seconds, seed 1, its trace in tmp/host
#   make hostrooms              host: the first rooms played by
#                               tests/host/rooms.txt, pictures in tmp/host/rooms
#   make hostdemo               host: the CD demo played by tests/host/demo.txt,
#                               pictures in tmp/host/demo; any undefined
#                               behaviour stops it, as CI runs it
#   make libcallcheck           libgcc arithmetic in the program's objects
#   make clean
#
# dist holds only what the Atari needs, and doubles as Hatari's drive:
# SIMON.TOS and its DATA folder. The objects go in build. No game data
# is ever committed: dist, build and tmp are ignored.

CROSS   = m68k-atari-mint-
CC      = $(CROSS)gcc
STRIP   = $(CROSS)strip

# STDL runs the machine: extern/stdl, a submodule on a release tag
STDL    = extern/stdl
CMINI  ?= /freemint/libcmini

BUILD   = build
OBJDIR  = $(BUILD)/obj
GEN     = $(BUILD)/gen

# STDL's own Makefile builds its libcmini archive, but into build/ rather
# than the submodule, so the program's build never touches STDL's tree
STDLLIB = $(abspath $(BUILD)/stdl/libstdl-cmini.a)
STDLOBJ = $(abspath $(BUILD)/stdl/obj)

# -m68000 is the floor: one program for a plain ST and every machine
# after it. libcmini, not mintlib: about 100K smaller, and the program
# needs only stdio, stdlib, string and the GEMDOS bindings.
# -fno-common: a global defined in two files fails the link (agos.h
# declares them all, state.c defines them).
CFLAGS  = -O2 -fomit-frame-pointer -std=gnu99 -m68000 -Wall -Wextra \
          -Wno-unused-parameter -fno-common -MMD -MP \
          -I$(STDL)/include -I$(CMINI)/include -Isrc -I$(GEN)
LINK    = -nostdlib -L$(CMINI)/lib -Wl,--traditional-format \
          $(CMINI)/lib/crt0.o

# every engine file; sys_atari.c and sys_sound.c are the machine, main.c
# the start, and nr_logo.c the start-up logo, the same two files as in
# other games
SRCS    = $(wildcard src/*.c)
OBJS    = $(patsubst %.c,$(OBJDIR)/%.o,$(SRCS))

PROG    = dist/SIMON.TOS
ELF     = $(BUILD)/SIMON.ELF

.DEFAULT_GOAL := all
.PHONY: all data play test host hosttest hostrooms hostdemo libcallcheck clean FORCE

all: $(PROG) libcallcheck

# The 68020's own multiply and divide on a TT or a Falcon, for libgcc's
# 32-bit arithmetic; a 68000 keeps libgcc's (STDL's arith020.mk)
include $(STDL)/arith020.mk
STDLA020 = $(STDL)/libstdl-arith020.o

# The build names itself: a header rewritten only when the value changes,
# so a stale object cannot print the wrong commit
VERSION := $(shell git describe --always --dirty 2>/dev/null || echo unknown)
$(GEN)/version.h: FORCE
	@mkdir -p $(GEN)
	@echo '#define SIMON_VERSION "$(VERSION)"' > $@.tmp
	@cmp -s $@.tmp $@ || mv $@.tmp $@
	@rm -f $@.tmp

$(OBJS): $(GEN)/version.h

$(OBJDIR)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c -o $@ $<

# Rebuilt whenever anything it is made from changes, xpad's sources
# included (a submodule of the submodule)
STDLSRC = $(wildcard $(STDL)/src/*.c $(STDL)/src/*.h $(STDL)/include/stdl/*.h \
                    $(STDL)/lib/xpad/src/*.c $(STDL)/lib/xpad/src/*.h \
                    $(STDL)/Makefile)
$(STDLLIB): $(STDLSRC)
	$(MAKE) -C $(STDL) OBJDIR=$(STDLOBJ) CMINILIB=$(STDLLIB) $(STDLLIB)

$(STDLA020): $(STDL)/src/arith020.c
	$(MAKE) -C $(STDL) OBJDIR=$(STDLOBJ) libstdl-arith020.o

$(ELF): $(OBJS) $(STDLLIB) $(STDLA020)
	$(CC) $(LINK) -o $@ $(OBJS) $(STDL_ARITH020) $(STDLLIB) -lcmini -lgcc

$(PROG): $(ELF)
	@mkdir -p dist
	cp $(ELF) $@
	$(STRIP) $@

# --- host side --------------------------------------------------------

data:
	@[ -d tmp/Simon1 ] || [ -d tmp/amiga ] || [ -d tmp/demo ] || \
	  { echo "No game files in tmp/Simon1, tmp/amiga or tmp/demo (docs/building.md)" >&2; exit 1; }
	[ ! -d tmp/Simon1 ] || python3 -I tools/convert.py tmp/Simon1 dist/DATA
	[ ! -d tmp/amiga ] || python3 -I tools/convert.py tmp/amiga dist/DATA
	[ ! -d tmp/demo ] || python3 -I tools/convert.py tmp/demo dist/DATA

play:
	./build.sh
	tools/play_hatari.sh

test:
	./build.sh
	tools/test_hatari.sh intro

# The engine on the host: the same files but the machine's, and
# tests/host's machine in its place, with the sanitizers
HOSTCC     ?= cc
HOSTCFLAGS  = -std=gnu99 -g -O1 -Wall -Wextra -Wno-unused-parameter \
              -fsanitize=address,undefined -fno-omit-frame-pointer \
              -Isrc -Itests/host -I$(STDL)/include -I$(GEN)
HOSTSRCS    = $(filter-out src/main.c src/sys_atari.c src/sys_sound.c src/nr_logo.c,$(SRCS)) \
              $(wildcard tests/host/*.c)
HOSTOBJS    = $(patsubst %.c,$(BUILD)/host/%.o,$(HOSTSRCS))
HOSTPROG    = $(BUILD)/host/simon

host: $(HOSTPROG)

$(BUILD)/host/%.o: %.c $(GEN)/version.h
	@mkdir -p $(dir $@)
	$(HOSTCC) $(HOSTCFLAGS) -MMD -MP -c -o $@ $<

$(HOSTPROG): $(HOSTOBJS)
	$(HOSTCC) $(HOSTCFLAGS) -o $@ $(HOSTOBJS)

hosttest: $(HOSTPROG)
	@mkdir -p tmp/host
	$(HOSTPROG) -t -s 1 -n 125000 -o tmp/host > tmp/host/trace.txt
	@echo "hosttest: $$(wc -l < tmp/host/trace.txt) lines in tmp/host/trace.txt"

hostrooms: $(HOSTPROG)
	@mkdir -p tmp/host/rooms
	$(HOSTPROG) -s 1 -n 175000 -e tests/host/rooms.txt -o tmp/host/rooms
	@echo "hostrooms: $$(ls tmp/host/rooms | wc -l) pictures in tmp/host/rooms"

hostdemo: $(HOSTPROG)
	@mkdir -p tmp/host/demo
	UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 \
	  $(HOSTPROG) -D -s 1 -n 170000 -e tests/host/demo.txt -o tmp/host/demo
	@echo "hostdemo: $$(ls tmp/host/demo | wc -l) pictures in tmp/host/demo"

# STDL's checker reads an allowlist with no entries as a fault, so until
# libcalls.allow has one, no call at all is allowed. state.o is only
# data, which the checker cannot disassemble.
CODEOBJS = $(filter-out $(OBJDIR)/src/state.o,$(OBJS))
libcallcheck: $(OBJS)
	@if grep -q '^[^#]' libcalls.allow; then \
	    sh $(STDL)/tools/libcalls.sh -a libcalls.allow $(CODEOBJS); \
	else \
	    out=$$(sh $(STDL)/tools/libcalls.sh $(CODEOBJS)) || exit 1; \
	    [ -z "$$out" ] || { echo "$$out"; \
	        echo "*** libgcc arithmetic, and libcalls.allow allows none"; \
	        exit 1; }; \
	    echo "libcallcheck: no libgcc arithmetic"; \
	fi

clean:
	rm -rf $(BUILD) $(PROG)

-include $(OBJS:.o=.d)
-include $(HOSTOBJS:.o=.d)
