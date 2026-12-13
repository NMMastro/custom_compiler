# NCCL (Nate's Custom Coding Language) - an NCCL → ARM64 compiler toolchain
#
# Layout:
#   src/stages/N_name/   one folder per compiler stage, in pipeline order (1_scan … 7_run)
#   src/shared/          code used by more than one stage (tokens, DFA, parse tree,
#                        ARM64 instruction table, object files, errors)
#   src/pipeline.cc      runs the stages in order and keeps every stage's output
#   src/tools/*.cc       one main() per executable  →  bin/<name>
#
# Targets:
#   make            build every tool into bin/
#   make test       build, then run every suite under tests/
#   make examples   compile and run the programs in examples/
#   make clean      remove build/ and bin/

CXX      ?= g++
CXXFLAGS ?= -std=c++20 -O2 -Wall -Wextra -pedantic-errors -Wno-unused-parameter
CPPFLAGS += -Isrc -MMD -MP

LIB_SRCS  := $(wildcard src/*.cc) $(wildcard src/shared/*.cc) $(wildcard src/stages/*/*.cc)
LIB_OBJS  := $(patsubst src/%.cc,build/%.o,$(LIB_SRCS))
TOOL_SRCS := $(wildcard src/tools/*.cc)
TOOLS     := $(patsubst src/tools/%.cc,bin/%,$(TOOL_SRCS))

.PHONY: all test examples clean
all: $(TOOLS)

bin/%: build/tools/%.o $(LIB_OBJS)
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

-include $(LIB_OBJS:.o=.d) $(patsubst src/tools/%.cc,build/tools/%.d,$(TOOL_SRCS))
