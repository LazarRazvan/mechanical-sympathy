# Store/load reordering experiment.
# Copyright (C) 2026 Lazar Razvan.
#
# Variables (set on the command line, e.g. `make run OPT=-O2 BARRIER=cpu`):
#   OPT       : optimization level                     (default -O0)
#   BARRIER   : none | compiler | cpu                  (default none)
#   DELAY     : 1 adds a random delay before the store (default 0)
#   DELAY_MOD : average delay length, if DELAY=1       (default 8)
#   DURATION  : seconds each `make run` lasts          (default 10)
#
# Targets:
#   all    : build the binary for the selected variables
#   run    : run it for DURATION seconds and count the reorderings
#   asm    : show the generated code of thread1_main
#   matrix : `run` for every BARRIER x OPT combination
#   clean  : remove build/

CC        = gcc
CFLAGS    = -Wall -Wextra -g -pthread

OPT       ?= -O0
BARRIER   ?= none
DELAY     ?= 0
DELAY_MOD ?= 8
DURATION  ?= 10

PROG      = store_load_reordering
BUILD     = build


#------------------------------------------------------------------------------

ifeq ($(filter $(BARRIER),none compiler cpu),)
$(error BARRIER must be none, compiler or cpu (got '$(BARRIER)'))
endif

DEFS_none     =
DEFS_compiler = -DCOMPILER_BARRIER
DEFS_cpu      = -DCPU_BARRIER

DEFS      = $(DEFS_$(BARRIER))
TAG       = $(BARRIER)$(OPT)

ifeq ($(DELAY),1)
DEFS     += -DRANDOM_DELAY -DDELAY_MOD=$(DELAY_MOD)
TAG      := $(TAG)-delay$(DELAY_MOD)
endif

# one binary per configuration, e.g. build/store_load_reordering-cpu-O2
BIN       = $(BUILD)/$(PROG)-$(TAG)


#------------------------------------------------------------------------------

all: $(BIN)

$(BIN): $(PROG).c Makefile | $(BUILD)
	$(CC) $(CFLAGS) $(OPT) $(DEFS) $< -o $@

$(BUILD):
	mkdir -p $@

# stdbuf -oL: line-buffer stdout, so lines are not lost when timeout stops it
run: $(BIN)
	@printf '%-34s ' "$(TAG):"
	@timeout $(DURATION) stdbuf -oL ./$(BIN) | wc -l | \
		xargs printf '%s reorderings in $(DURATION) s\n'

asm: $(BIN)
	@objdump -d --no-show-raw-insn $(BIN) | awk '/<thread1_main>:/,/^$$/'

matrix:
	@for barrier in none compiler cpu; do \
		for opt in -O0 -O2; do \
			$(MAKE) --no-print-directory -s run BARRIER=$$barrier OPT=$$opt; \
		done; \
	done

clean:
	rm -rf $(BUILD)

.PHONY: all run asm matrix clean
