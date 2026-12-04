# Store/load reordering with C11 atomics.
# Copyright (C) 2026 Lazar Razvan.
#
# Variables (set on the command line, e.g. `make run OPT=-O2 ORDER=seq_cst`):
#   OPT       : optimization level                     (default -O0)
#   ORDER     : relaxed | acq_rel | seq_cst            (default relaxed)
#   DELAY     : 1 adds a random delay before the store (default 0)
#   DELAY_MOD : average delay length, if DELAY=1       (default 8)
#   DURATION  : seconds each `make run` lasts          (default 10)
#
# ORDER sets both the store and the load:
#   relaxed : relaxed store, relaxed load
#   acq_rel : release store, acquire load
#   seq_cst : seq_cst store, seq_cst load
#
# Targets:
#   all    : build the binary for the selected variables
#   run    : run it for DURATION seconds and count the reorderings
#   asm    : show the generated code of thread1_main
#   matrix : `run` for every ORDER x OPT combination
#   clean  : remove build/

CC        = gcc
# -Werror=invalid-memory-model: an acquire store or a release load is
# otherwise only a warning, and GCC silently compiles it as seq_cst.
CFLAGS    = -Wall -Wextra -Werror=invalid-memory-model -g -pthread

OPT       ?= -O0
ORDER     ?= relaxed
DELAY     ?= 0
DELAY_MOD ?= 8
DURATION  ?= 10

PROG      = store_load_atomics
BUILD     = build


#------------------------------------------------------------------------------

ifeq ($(filter $(ORDER),relaxed acq_rel seq_cst),)
$(error ORDER must be relaxed, acq_rel or seq_cst (got '$(ORDER)'))
endif

DEFS_relaxed = -DSTORE_ORDER=memory_order_relaxed -DLOAD_ORDER=memory_order_relaxed
DEFS_acq_rel = -DSTORE_ORDER=memory_order_release -DLOAD_ORDER=memory_order_acquire
DEFS_seq_cst = -DSTORE_ORDER=memory_order_seq_cst -DLOAD_ORDER=memory_order_seq_cst

DEFS      = $(DEFS_$(ORDER))
TAG       = $(ORDER)$(OPT)

ifeq ($(DELAY),1)
DEFS     += -DRANDOM_DELAY -DDELAY_MOD=$(DELAY_MOD)
TAG      := $(TAG)-delay$(DELAY_MOD)
endif

# one binary per configuration, e.g. build/store_load_atomics-seq_cst-O2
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
	@for order in relaxed acq_rel seq_cst; do \
		for opt in -O0 -O2; do \
			$(MAKE) --no-print-directory -s run ORDER=$$order OPT=$$opt; \
		done; \
	done

clean:
	rm -rf $(BUILD)

.PHONY: all run asm matrix clean
