# Atomicity of unaligned 64-bit accesses.
# Copyright (C) 2026 Lazar Razvan.
#
# Variables (set on the command line, e.g. `make run OFFSET=60 WRITER_CPU=0 READER_CPU=2`):
#   OFFSET      : byte offset of the value in a 64-byte line  (default 0)
#                 one of $(OFFSETS)
#   OPT         : optimization level                           (default -O2)
#   WRITER_CPU  : logical CPU for the writer thread            (default: not pinned)
#   READER_CPU  : logical CPU for the reader thread            (default: not pinned)
#   DURATION    : seconds each run lasts                       (default 10)
#   PERF_EVENTS : events for `make perf`                       (default: P-core events)
#
# Offsets, for an 8-byte value in a 64-byte line:
#   0  : aligned
#   4  : unaligned, inside one line (bytes 4-11)
#   56 : aligned, last 8 bytes of the line (bytes 56-63)
#   60 : unaligned, crosses into the next line (bytes 60-67)
#
# Targets:
#   all    : build the binary for the selected variables
#   run    : run it for DURATION seconds and report torn reads
#   asm    : show the generated code of writer and reader (Intel syntax)
#   perf   : `run` under `perf stat` with PERF_EVENTS
#   matrix : `run` for every OFFSET x CPU pair in PAIRS
#   clean  : remove build/

CC        = gcc
CFLAGS    = -Wall -Wextra -g -pthread

# -O2, not -O0: the value accesses are the same single 8-byte mov at both
# levels (check with `make asm`), but -O0 keeps the loop counters on the
# stack, so the reads per second would partly measure stack traffic.
OPT       ?= -O2
OFFSET    ?= 0
DURATION  ?= 10
WRITER_CPU ?=
READER_CPU ?=

# CPU pairs (writer:reader) for `matrix`, chosen from `lscpu -e` on the
# i7-1355U: 0:1 hyperthreads of one P-core, 0:2 two P-cores, 4:5 two E-cores
# sharing an L2, 4:8 two E-cores in different clusters.
OFFSETS   = 0 4 56 60
PAIRS     = 0:1 0:2 4:5 4:8

# P-core (cpu_core) events; on E-cores, use cpu_atom/... events instead.
PERF_EVENTS ?= cpu_core/cycles/u,cpu_core/instructions/u,$\
	cpu_core/mem_inst_retired.split_loads/u,$\
	cpu_core/mem_inst_retired.split_stores/u,$\
	cpu_core/mem_load_l3_hit_retired.xsnp_fwd/u,$\
	cpu_core/machine_clears.memory_ordering/u

PROG      = unaligned_atomicity
BUILD     = build


#------------------------------------------------------------------------------

ifeq ($(filter $(OFFSET),$(OFFSETS)),)
$(error OFFSET must be one of $(OFFSETS) (got '$(OFFSET)'))
endif

DEFS      = -DOFFSET=$(OFFSET) -DDURATION=$(DURATION)
TAG       = off$(OFFSET)$(OPT)-$(DURATION)s

ifneq ($(WRITER_CPU),)
DEFS     += -DWRITER_CPU=$(WRITER_CPU)
TAG      := $(TAG)-w$(WRITER_CPU)
endif

ifneq ($(READER_CPU),)
DEFS     += -DREADER_CPU=$(READER_CPU)
TAG      := $(TAG)-r$(READER_CPU)
endif

# one binary per configuration, e.g. build/unaligned_atomicity-off60-O2-10s-w0-r2
# (DURATION is compiled in, so it is part of the name)
BIN       = $(BUILD)/$(PROG)-$(TAG)

# turns the program's two output lines into one summary line
SUMMARY   = awk '/^Writer on CPU/ { w = $$4; sub(",", "", w); r = $$8 } \
	/^Found/ { printf "%11d torn / %11d reads = %9.1f per million (CPUs %s/%s)\n", \
		$$2, $$5, $$2 * 1e6 / $$5, w, r }'


#------------------------------------------------------------------------------

all: $(BIN)

$(BIN): $(PROG).c Makefile | $(BUILD)
	$(CC) $(CFLAGS) $(OPT) $(DEFS) $< -o $@

$(BUILD):
	mkdir -p $@

run: $(BIN)
	@printf '%-22s ' "$(TAG):"
	@./$(BIN) | $(SUMMARY)

asm: $(BIN)
	@objdump -d --no-show-raw-insn -M intel $(BIN) | \
		awk '/<writer>:/,/^$$/; /<reader>:/,/^$$/'

perf: $(BIN)
	perf stat -e $(PERF_EVENTS) ./$(BIN)

matrix:
	@for pair in $(PAIRS); do \
		for offset in $(OFFSETS); do \
			$(MAKE) --no-print-directory -s run OFFSET=$$offset \
				WRITER_CPU=$${pair%:*} READER_CPU=$${pair#*:}; \
		done; \
	done

clean:
	rm -rf $(BUILD)

.PHONY: all run asm perf matrix clean
