# NCCL (Nate's Custom Coding Language) - an NCCL → ARM64 compiler toolchain
#
# Layout:
#   src/stages/N_name/   one folder per compiler stage, in pipeline order (1_scan … 7_run)
#   src/shared/          code used by more than one stage (tokens, DFA, parse tree,
#                        ARM64 instruction table, object files, errors)
#   src/pipeline.cc      runs the stages in order and keeps every stage's output
#   src/main.cc          the `nccl` command  →  bin/nccl
#
# Targets:
#   make            build bin/nccl
#   make test       build, then run every suite under tests/
#   make examples   compile and run the programs in examples/
#   make clean      remove build/ and bin/

CXX      ?= g++
CXXFLAGS ?= -std=c++20 -O2 -Wall -Wextra -pedantic-errors -Wno-unused-parameter
CPPFLAGS += -Isrc -MMD -MP

SRCS := src/main.cc src/pipeline.cc $(wildcard src/shared/*.cc) $(wildcard src/stages/*/*.cc)
OBJS := $(patsubst src/%.cc,build/%.o,$(SRCS))

.PHONY: all test examples clean
all: bin/nccl

bin/nccl: $(OBJS)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -o $@ $^

build/%.o: src/%.cc
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(CPPFLAGS) -c -o $@ $<

test: all
	@tests/run.sh

examples: all
	@examples/run.sh

clean:
	rm -rf build bin

-include $(OBJS:.o=.d)
