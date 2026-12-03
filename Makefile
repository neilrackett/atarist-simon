# Copyright (C) 2026 Neil Rackett
# SPDX-License-Identifier: GPL-3.0-or-later
# STregone: a Simon the Sorcerer engine for the Atari ST, TT and Falcon.
#
#   STCMD_NO_TTY=1 stcmd make   dist/STREGONE.TOS, one program for every
#                               machine (the default; the cross compiler is
#                               in atarist-toolkit-docker's container)
#   make data                   host: tmp/Simon1's files checked, copied and
#                               converted into dist/DATA (tools/convert.py)
#   make play                   host: build.sh, then the program in a Hatari
#                               window (MACHINE=st, ste, tt or falcon)
#   make test                   host: build.sh, then a headless smoke run in
#                               Hatari, with screenshots in tmp/runs
#   make libcallcheck           libgcc arithmetic in the program's objects
#   make clean
#
# dist holds only what the Atari needs, and doubles as Hatari's drive:
# STREGONE.TOS and its DATA folder. The objects go in build. No game data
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
CFLAGS  = -O2 -fomit-frame-pointer -std=gnu99 -m68000 -Wall -Wextra \
          -Wno-unused-parameter -MMD -MP \
          -I$(STDL)/include -I$(CMINI)/include -Isrc -I$(GEN)
LINK    = -nostdlib -L$(CMINI)/lib -Wl,--traditional-format \
          $(CMINI)/lib/crt0.o

SRCS    = src/main.c
OBJS    = $(patsubst %.c,$(OBJDIR)/%.o,$(SRCS))

PROG    = dist/STREGONE.TOS
ELF     = $(BUILD)/STREGONE.ELF

.DEFAULT_GOAL := all
.PHONY: all data play test libcallcheck clean FORCE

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
	@echo '#define STREGONE_VERSION "$(VERSION)"' > $@.tmp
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
	python3 tools/convert.py tmp/Simon1 dist/DATA

play:
	./build.sh
	tools/play_hatari.sh

test:
	./build.sh
	tools/test_hatari.sh smoke

# STDL's checker reads an allowlist with no entries as a fault, so until
# libcalls.allow has one, no call at all is allowed
libcallcheck: $(OBJS)
	@if grep -q '^[^#]' libcalls.allow; then \
	    sh $(STDL)/tools/libcalls.sh -a libcalls.allow $(OBJS); \
	else \
	    out=$$(sh $(STDL)/tools/libcalls.sh $(OBJS)) || exit 1; \
	    [ -z "$$out" ] || { echo "$$out"; \
	        echo "*** libgcc arithmetic, and libcalls.allow allows none"; \
	        exit 1; }; \
	    echo "libcallcheck: no libgcc arithmetic"; \
	fi

clean:
	rm -rf $(BUILD) $(PROG)

-include $(OBJS:.o=.d)
