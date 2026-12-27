RACK_DIR ?= ../Rack-SDK

SOURCES += $(wildcard src/*.cpp)
DISTRIBUTABLES += res LICENSE

include $(RACK_DIR)/plugin.mk

TEST_BINARY := build/native-tests
QUANTIZER_TEST_BINARY := build/quantizer-tests
MOTIVE_TEST_BINARY := build/motive-tests
MOTIVE_DIAGNOSTICS_BINARY := build/motive-diagnostics
MOTIVE_EXPRESSION_DIAGNOSTICS_BINARY := build/motive-expression-diagnostics
MOTIVE_RHYTHM_DIAGNOSTICS_BINARY := build/motive-rhythm-diagnostics
MOTIVE_ENGRAVING_TEST_BINARY := build/motive-engraving-tests
MOTIVE_ENGRAVING_DIAGNOSTICS_BINARY := build/motive-engraving-diagnostics
MOTIVE_TIME_TEST_BINARY := build/motive-time-tests
MOTIVE_WRITTEN_TEST_BINARY := build/motive-written-tests
MOTIVE_R5B_TEST_BINARY := build/motive-r5b-tests
MOTIVE_R5B_DIAGNOSTICS_BINARY := build/motive-r5b-diagnostics
MOTIVE_R5C_TEST_BINARY := build/motive-r5c-tests
MOTIVE_R5C_DIAGNOSTICS_BINARY := build/motive-r5c-diagnostics
MOTIVE_R6_TEST_BINARY := build/motive-r6-tests
MOTIVE_R6_COMPARISON_BINARY := build/motive-r6-comparison
MOTIVE_R6_EXAMPLES_BINARY := build/motive-r6-examples
STRINGS_TEST_BINARY := build/strings-tests
STRINGS_NULL_BINARY := build/strings-r7-null-test
STRINGS_R8_NULL_BINARY := build/strings-r8-null-test
STRINGS_R81_NULL_BINARY := build/strings-r81-null-test
STRINGS_DIAGNOSTICS_BINARY := build/strings-diagnostics
# Strings DSP is compiled with the same optimisation flags as the plugin so that the
# diagnostics measure the code that Rack runs.
STRINGS_FLAGS := -D_USE_MATH_DEFINES -std=c++11 -O3 -funsafe-math-optimizations -Wall -Wextra
# The R7 null test uses strict IEEE arithmetic so both builds round identically.
STRINGS_NULL_FLAGS := -D_USE_MATH_DEFINES -std=c++11 -O2 -ffp-contract=off -Wall -Wextra
ifdef ARCH_X64
STRINGS_FLAGS += -march=nehalem
endif
MOTIVE_ENGINE_SOURCES := src/motive.cpp src/motive_composer.cpp src/motive_r5b.cpp src/motive_variation.cpp src/motive_hierarchy.cpp src/motive_expression.cpp src/motive_performance.cpp
ifdef ARCH_WIN
WIN_THREAD_FLAGS := -static-libgcc -Wl,-Bstatic -lwinpthread -Wl,-Bdynamic
LDFLAGS += $(WIN_THREAD_FLAGS)
TEST_LDFLAGS := -static-libstdc++ $(WIN_THREAD_FLAGS)
TEST_BINARY := $(TEST_BINARY).exe
QUANTIZER_TEST_BINARY := $(QUANTIZER_TEST_BINARY).exe
MOTIVE_TEST_BINARY := $(MOTIVE_TEST_BINARY).exe
MOTIVE_DIAGNOSTICS_BINARY := $(MOTIVE_DIAGNOSTICS_BINARY).exe
MOTIVE_EXPRESSION_DIAGNOSTICS_BINARY := $(MOTIVE_EXPRESSION_DIAGNOSTICS_BINARY).exe
MOTIVE_RHYTHM_DIAGNOSTICS_BINARY := $(MOTIVE_RHYTHM_DIAGNOSTICS_BINARY).exe
MOTIVE_ENGRAVING_TEST_BINARY := $(MOTIVE_ENGRAVING_TEST_BINARY).exe
MOTIVE_ENGRAVING_DIAGNOSTICS_BINARY := $(MOTIVE_ENGRAVING_DIAGNOSTICS_BINARY).exe
MOTIVE_TIME_TEST_BINARY := $(MOTIVE_TIME_TEST_BINARY).exe
MOTIVE_WRITTEN_TEST_BINARY := $(MOTIVE_WRITTEN_TEST_BINARY).exe
MOTIVE_R5B_TEST_BINARY := $(MOTIVE_R5B_TEST_BINARY).exe
MOTIVE_R5B_DIAGNOSTICS_BINARY := $(MOTIVE_R5B_DIAGNOSTICS_BINARY).exe
MOTIVE_R5C_TEST_BINARY := $(MOTIVE_R5C_TEST_BINARY).exe
MOTIVE_R5C_DIAGNOSTICS_BINARY := $(MOTIVE_R5C_DIAGNOSTICS_BINARY).exe
MOTIVE_R6_TEST_BINARY := $(MOTIVE_R6_TEST_BINARY).exe
MOTIVE_R6_COMPARISON_BINARY := $(MOTIVE_R6_COMPARISON_BINARY).exe
MOTIVE_R6_EXAMPLES_BINARY := $(MOTIVE_R6_EXAMPLES_BINARY).exe
STRINGS_TEST_BINARY := $(STRINGS_TEST_BINARY).exe
STRINGS_NULL_BINARY := $(STRINGS_NULL_BINARY).exe
STRINGS_R8_NULL_BINARY := $(STRINGS_R8_NULL_BINARY).exe
STRINGS_R81_NULL_BINARY := $(STRINGS_R81_NULL_BINARY).exe
STRINGS_DIAGNOSTICS_BINARY := $(STRINGS_DIAGNOSTICS_BINARY).exe
endif
ifdef ARCH_LIN
FLAGS += -pthread
LDFLAGS += -pthread
endif

.PHONY: diagnostics
diagnostics:
	mkdir -p build
	$(CXX) -D_USE_MATH_DEFINES -std=c++11 -O2 -Wall -Wextra tests/motive_diagnostics.cpp $(MOTIVE_ENGINE_SOURCES) $(TEST_LDFLAGS) -o $(MOTIVE_DIAGNOSTICS_BINARY)

.PHONY: expression-diagnostics
expression-diagnostics:
	mkdir -p build
	$(CXX) -D_USE_MATH_DEFINES -std=c++11 -O2 -Wall -Wextra tests/motive_expression_diagnostics.cpp $(MOTIVE_ENGINE_SOURCES) $(TEST_LDFLAGS) -o $(MOTIVE_EXPRESSION_DIAGNOSTICS_BINARY)

.PHONY: rhythm-diagnostics
rhythm-diagnostics:
	mkdir -p build
	$(CXX) -D_USE_MATH_DEFINES -std=c++11 -O2 -Wall -Wextra tests/motive_rhythm_diagnostics.cpp $(MOTIVE_ENGINE_SOURCES) $(TEST_LDFLAGS) -o $(MOTIVE_RHYTHM_DIAGNOSTICS_BINARY)

.PHONY: engraving-diagnostics
engraving-diagnostics:
	mkdir -p build
	$(CXX) -D_USE_MATH_DEFINES -std=c++11 -O2 -Wall -Wextra tests/motive_engraving_diagnostics.cpp src/motive_engraving.cpp $(MOTIVE_ENGINE_SOURCES) $(TEST_LDFLAGS) -o $(MOTIVE_ENGRAVING_DIAGNOSTICS_BINARY)
ifdef CODESIGN
	$(CODESIGN) $(MOTIVE_ENGRAVING_DIAGNOSTICS_BINARY)
endif

.PHONY: test-motive-engraving
test-motive-engraving:
	mkdir -p build
	$(CXX) -D_USE_MATH_DEFINES -std=c++11 -O2 -Wall -Wextra tests/test_motive_engraving.cpp src/motive_engraving.cpp $(MOTIVE_ENGINE_SOURCES) $(TEST_LDFLAGS) -o $(MOTIVE_ENGRAVING_TEST_BINARY)
ifdef CODESIGN
	$(CODESIGN) $(MOTIVE_ENGRAVING_TEST_BINARY)
endif
	./$(MOTIVE_ENGRAVING_TEST_BINARY)

.PHONY: test-motive-time
test-motive-time:
	mkdir -p build
	$(CXX) -std=c++11 -O2 -Wall -Wextra tests/test_motive_time.cpp $(TEST_LDFLAGS) -o $(MOTIVE_TIME_TEST_BINARY)
	$(CXX) -D_USE_MATH_DEFINES -std=c++11 -O2 -Wall -Wextra tests/test_motive_written.cpp $(MOTIVE_ENGINE_SOURCES) $(TEST_LDFLAGS) -o $(MOTIVE_WRITTEN_TEST_BINARY)
ifdef CODESIGN
	$(CODESIGN) $(MOTIVE_TIME_TEST_BINARY)
	$(CODESIGN) $(MOTIVE_WRITTEN_TEST_BINARY)
endif
	./$(MOTIVE_TIME_TEST_BINARY)
	./$(MOTIVE_WRITTEN_TEST_BINARY)

.PHONY: test-motive-r5b
test-motive-r5b:
	mkdir -p build
	$(CXX) -D_USE_MATH_DEFINES -std=c++11 -O2 -Wall -Wextra tests/test_motive_r5b.cpp $(MOTIVE_ENGINE_SOURCES) $(TEST_LDFLAGS) -o $(MOTIVE_R5B_TEST_BINARY)
ifdef CODESIGN
	$(CODESIGN) $(MOTIVE_R5B_TEST_BINARY)
endif
	./$(MOTIVE_R5B_TEST_BINARY)

.PHONY: r5b-diagnostics
r5b-diagnostics:
	mkdir -p build
	$(CXX) -D_USE_MATH_DEFINES -std=c++11 -O2 -Wall -Wextra tests/motive_r5b_diagnostics.cpp $(MOTIVE_ENGINE_SOURCES) $(TEST_LDFLAGS) -o $(MOTIVE_R5B_DIAGNOSTICS_BINARY)
ifdef CODESIGN
	$(CODESIGN) $(MOTIVE_R5B_DIAGNOSTICS_BINARY)
endif

.PHONY: r5b-audit
r5b-audit: r5b-diagnostics
	mkdir -p build/r5b-audit
	./$(MOTIVE_R5B_DIAGNOSTICS_BINARY) build/r5b-audit

.PHONY: test-motive-r5c
test-motive-r5c:
	mkdir -p build
	$(CXX) -D_USE_MATH_DEFINES -std=c++11 -O2 -Wall -Wextra tests/test_motive_r5c.cpp src/motive_engraving.cpp $(MOTIVE_ENGINE_SOURCES) $(TEST_LDFLAGS) -o $(MOTIVE_R5C_TEST_BINARY)
ifdef CODESIGN
	$(CODESIGN) $(MOTIVE_R5C_TEST_BINARY)
endif
	./$(MOTIVE_R5C_TEST_BINARY)

.PHONY: r5c-diagnostics
r5c-diagnostics:
	mkdir -p build
	$(CXX) -D_USE_MATH_DEFINES -std=c++11 -O2 -Wall -Wextra tests/motive_r5c_diagnostics.cpp src/motive_engraving.cpp $(MOTIVE_ENGINE_SOURCES) $(TEST_LDFLAGS) -o $(MOTIVE_R5C_DIAGNOSTICS_BINARY)
ifdef CODESIGN
	$(CODESIGN) $(MOTIVE_R5C_DIAGNOSTICS_BINARY)
endif

.PHONY: r5c-audit
r5c-audit: r5c-diagnostics
	mkdir -p build/r5c-audit
	./$(MOTIVE_R5C_DIAGNOSTICS_BINARY) build/r5c-audit

# Section 66 comparison: the shared PLAY benchmark compiled against archived R5b sources.
# Run before r5c-audit so build/r5c-audit/performance-comparison.csv is produced.
R5B_SRC ?= build/probe/r5b/src
.PHONY: r5b-benchmark
r5b-benchmark:
	mkdir -p build/r5c-audit
	$(CXX) -D_USE_MATH_DEFINES -std=c++11 -O2 -I$(R5B_SRC) -Itests tests/motive_r5b_benchmark.cpp $(addprefix $(R5B_SRC)/,motive.cpp motive_r5b.cpp motive_hierarchy.cpp motive_expression.cpp motive_performance.cpp) $(TEST_LDFLAGS) -o build/motive-r5b-benchmark$(if $(ARCH_WIN),.exe,)
ifdef CODESIGN
	$(CODESIGN) build/motive-r5b-benchmark$(if $(ARCH_WIN),.exe,)
endif
	./build/motive-r5b-benchmark$(if $(ARCH_WIN),.exe,) build/r5c-audit/performance-r5b.csv

.PHONY: test-motive-r6
test-motive-r6:
	mkdir -p build
	$(CXX) -D_USE_MATH_DEFINES -std=c++11 -O2 -Wall -Wextra tests/test_motive_r6.cpp $(MOTIVE_ENGINE_SOURCES) $(TEST_LDFLAGS) -o $(MOTIVE_R6_TEST_BINARY)
ifdef CODESIGN
	$(CODESIGN) $(MOTIVE_R6_TEST_BINARY)
endif
	./$(MOTIVE_R6_TEST_BINARY)

# Matched-seed comparison and listening material. R6_BASELINE_SRC points at archived R5c
# sources (the review ZIP keeps them in diagnostics/r5c-reference/src) to build the baseline.
R6_BASELINE_SRC ?= build/r6/r5c-baseline/src
PYTHON ?= python
R6_SOURCES = motive_engraving.cpp motive.cpp motive_r5b.cpp motive_variation.cpp motive_hierarchy.cpp motive_expression.cpp motive_performance.cpp
.PHONY: r6-comparison
r6-comparison:
	mkdir -p build/r6/comparison
	$(CXX) -D_USE_MATH_DEFINES -std=c++11 -O2 -Isrc tests/motive_r6_comparison.cpp $(addprefix src/,$(R6_SOURCES)) src/motive_composer.cpp $(TEST_LDFLAGS) -o $(MOTIVE_R6_COMPARISON_BINARY)
	$(CXX) -D_USE_MATH_DEFINES -std=c++11 -O2 -I$(R6_BASELINE_SRC) tests/motive_r6_comparison.cpp $(addprefix $(R6_BASELINE_SRC)/,$(R6_SOURCES)) $(TEST_LDFLAGS) -o build/motive-r5c-comparison$(if $(ARCH_WIN),.exe,)
ifdef CODESIGN
	$(CODESIGN) $(MOTIVE_R6_COMPARISON_BINARY)
	$(CODESIGN) build/motive-r5c-comparison$(if $(ARCH_WIN),.exe,)
endif
	./build/motive-r5c-comparison$(if $(ARCH_WIN),.exe,) build/r6/comparison/r5c.csv
	./$(MOTIVE_R6_COMPARISON_BINARY) build/r6/comparison/r6.csv
	$(PYTHON) tests/motive_r6_compare.py build/r6/comparison/r5c.csv build/r6/comparison/r6.csv build/r6/comparison/summary.md

# R6.1 engraving comparison against archived R6 sources (the review ZIP keeps them in
# diagnostics/r6-reference/src). Only identical compositions are compared.
R61_BASELINE_SRC ?= build/r61/r6-baseline/src
R61_ENGRAVING_BINARY := build/motive-r61-engraving$(if $(ARCH_WIN),.exe,)
R61_BASELINE_BINARY := build/motive-r6-engraving$(if $(ARCH_WIN),.exe,)
.PHONY: r61-engraving
r61-engraving:
	mkdir -p build/r61/svg-r6 build/r61/svg-r61
	$(CXX) -D_USE_MATH_DEFINES -std=c++11 -O2 -Isrc tests/motive_r61_engraving.cpp src/motive_engraving.cpp $(MOTIVE_ENGINE_SOURCES) $(TEST_LDFLAGS) -o $(R61_ENGRAVING_BINARY)
	$(CXX) -D_USE_MATH_DEFINES -std=c++11 -O2 -I$(R61_BASELINE_SRC) tests/motive_r61_engraving.cpp $(addprefix $(R61_BASELINE_SRC)/,$(R6_SOURCES)) $(R61_BASELINE_SRC)/motive_composer.cpp $(TEST_LDFLAGS) -o $(R61_BASELINE_BINARY)
ifdef CODESIGN
	$(CODESIGN) $(R61_ENGRAVING_BINARY)
	$(CODESIGN) $(R61_BASELINE_BINARY)
endif
	./$(R61_BASELINE_BINARY) build/r61/r6.csv build/r61/svg-r6
	./$(R61_ENGRAVING_BINARY) build/r61/r61.csv build/r61/svg-r61
	$(PYTHON) tests/motive_r61_compare.py build/r61/r6.csv build/r61/r61.csv build/r61/summary.md build/r61/index.html build/r61/svg-r6 build/r61/svg-r61

.PHONY: r6-examples
r6-examples:
	mkdir -p build/r6/examples-r6 build/r6/examples-r5c
	$(CXX) -D_USE_MATH_DEFINES -std=c++11 -O2 -Isrc tests/motive_r6_examples.cpp $(addprefix src/,$(R6_SOURCES)) src/motive_composer.cpp $(TEST_LDFLAGS) -o $(MOTIVE_R6_EXAMPLES_BINARY)
	$(CXX) -D_USE_MATH_DEFINES -std=c++11 -O2 -I$(R6_BASELINE_SRC) tests/motive_r6_examples.cpp $(addprefix $(R6_BASELINE_SRC)/,$(R6_SOURCES)) $(TEST_LDFLAGS) -o build/motive-r5c-examples$(if $(ARCH_WIN),.exe,)
ifdef CODESIGN
	$(CODESIGN) $(MOTIVE_R6_EXAMPLES_BINARY)
	$(CODESIGN) build/motive-r5c-examples$(if $(ARCH_WIN),.exe,)
endif
	./$(MOTIVE_R6_EXAMPLES_BINARY) build/r6/examples-r6 3
	./build/motive-r5c-examples$(if $(ARCH_WIN),.exe,) build/r6/examples-r5c 3

.PHONY: test
test: test-strings
	mkdir -p build
	$(CXX) -D_USE_MATH_DEFINES -std=c++11 -O2 -Wall -Wextra -pthread -I$(RACK_DIR)/include -I$(RACK_DIR)/dep/include tests/test_cantus.cpp src/cantus.cpp $(TEST_LDFLAGS) -o $(TEST_BINARY)
	$(CXX) -D_USE_MATH_DEFINES -std=c++11 -O2 -Wall -Wextra tests/test_quantizer.cpp src/quantizer.cpp src/registers.cpp src/harmony.cpp src/cantus.cpp $(TEST_LDFLAGS) -o $(QUANTIZER_TEST_BINARY)
	$(CXX) -D_USE_MATH_DEFINES -std=c++11 -O2 -Wall -Wextra tests/test_motive.cpp $(MOTIVE_ENGINE_SOURCES) $(TEST_LDFLAGS) -o $(MOTIVE_TEST_BINARY)
	$(CXX) -D_USE_MATH_DEFINES -std=c++11 -O2 -Wall -Wextra tests/test_motive_r5b.cpp $(MOTIVE_ENGINE_SOURCES) $(TEST_LDFLAGS) -o $(MOTIVE_R5B_TEST_BINARY)
	$(CXX) -D_USE_MATH_DEFINES -std=c++11 -O2 -Wall -Wextra tests/test_motive_r6.cpp $(MOTIVE_ENGINE_SOURCES) $(TEST_LDFLAGS) -o $(MOTIVE_R6_TEST_BINARY)
ifdef CODESIGN
	$(CODESIGN) $(TEST_BINARY)
	$(CODESIGN) $(QUANTIZER_TEST_BINARY)
	$(CODESIGN) $(MOTIVE_TEST_BINARY)
	$(CODESIGN) $(MOTIVE_R5B_TEST_BINARY)
	$(CODESIGN) $(MOTIVE_R6_TEST_BINARY)
endif
	./$(TEST_BINARY)
	./$(QUANTIZER_TEST_BINARY)
	./$(MOTIVE_TEST_BINARY)
	./$(MOTIVE_R5B_TEST_BINARY)
	./$(MOTIVE_R6_TEST_BINARY)

# Strings: the contract tests of the R8.2 engine; null tests that keep the frozen R8.1.1 reference
# (tests/reference) identical to its own ancestors R7, R8 and R8.1 under strict IEEE arithmetic; and
# the offline diagnostics of R8.2 (CSV measurements against R8.1.1, benchmarks, WAV listening
# examples). STRINGS_SECTIONS selects a subset, comma separated.
STRINGS_SOURCES := src/strings_dsp.cpp src/strings_performer.cpp src/strings_ranges.cpp
STRINGS_R811 := tests/reference/strings_r811_dsp.cpp
STRINGS_OUT ?= build/r82/diagnostics
STRINGS_SECTIONS ?= all
.PHONY: test-strings
test-strings:
	mkdir -p build
	$(CXX) $(STRINGS_FLAGS) -pthread tests/test_strings.cpp $(STRINGS_SOURCES) $(STRINGS_R811) $(TEST_LDFLAGS) -o $(STRINGS_TEST_BINARY)
	$(CXX) $(STRINGS_NULL_FLAGS) tests/test_strings_r7_null.cpp $(STRINGS_R811) tests/reference/strings_r7_dsp.cpp $(TEST_LDFLAGS) -o $(STRINGS_NULL_BINARY)
	$(CXX) $(STRINGS_NULL_FLAGS) tests/test_strings_r8_null.cpp $(STRINGS_R811) tests/reference/strings_r8_dsp.cpp $(TEST_LDFLAGS) -o $(STRINGS_R8_NULL_BINARY)
	$(CXX) $(STRINGS_NULL_FLAGS) tests/test_strings_r81_null.cpp $(STRINGS_R811) tests/reference/strings_r81_dsp.cpp $(TEST_LDFLAGS) -o $(STRINGS_R81_NULL_BINARY)
ifdef CODESIGN
	$(CODESIGN) $(STRINGS_TEST_BINARY)
	$(CODESIGN) $(STRINGS_NULL_BINARY)
	$(CODESIGN) $(STRINGS_R8_NULL_BINARY)
	$(CODESIGN) $(STRINGS_R81_NULL_BINARY)
endif
	./$(STRINGS_TEST_BINARY)
	./$(STRINGS_NULL_BINARY)
	./$(STRINGS_R8_NULL_BINARY)
	./$(STRINGS_R81_NULL_BINARY)

.PHONY: strings-diagnostics
strings-diagnostics:
	mkdir -p build
	$(CXX) $(subst c++11,c++14,$(STRINGS_FLAGS)) -pthread tests/strings_diagnostics_r82.cpp $(STRINGS_SOURCES) $(STRINGS_R811) $(TEST_LDFLAGS) $(if $(ARCH_WIN),-lpsapi,) -o $(STRINGS_DIAGNOSTICS_BINARY)
ifdef CODESIGN
	$(CODESIGN) $(STRINGS_DIAGNOSTICS_BINARY)
endif

.PHONY: strings-audit
strings-audit: strings-diagnostics
	mkdir -p $(STRINGS_OUT)/listening
	./$(STRINGS_DIAGNOSTICS_BINARY) $(STRINGS_OUT) $(STRINGS_SECTIONS)

# The studies of R7 to R8.1.1, kept reproducible on the frozen R8.1.1 engine.
.PHONY: strings-diagnostics-r811
strings-diagnostics-r811:
	mkdir -p build
	$(CXX) $(STRINGS_FLAGS) -pthread tests/strings_diagnostics.cpp $(STRINGS_R811) tests/reference/strings_r7_dsp.cpp tests/reference/strings_r8_dsp.cpp tests/reference/strings_r81_dsp.cpp $(TEST_LDFLAGS) -o build/strings-diagnostics-r811$(if $(ARCH_WIN),.exe,)
ifdef CODESIGN
	$(CODESIGN) build/strings-diagnostics-r811$(if $(ARCH_WIN),.exe,)
endif

ifdef ARCH_WIN
.PHONY: test-motive-rack
test-motive-rack:
	@test -n "$(RACK_RUNTIME_DIR)" || (echo "Set RACK_RUNTIME_DIR to the installed Rack directory"; exit 1)
	mkdir -p build
	$(CXX) -D_USE_MATH_DEFINES -std=c++11 -O2 -Wall -Wextra -Wno-unused-parameter -I$(RACK_DIR)/include -I$(RACK_DIR)/dep/include tests/test_motive_rack.cpp src/motive_engraving.cpp $(MOTIVE_ENGINE_SOURCES) -L$(RACK_DIR) -lRack $(TEST_LDFLAGS) -o build/motive-rack-tests.exe
ifdef CODESIGN
	$(CODESIGN) build/motive-rack-tests.exe
endif
	PATH="$(RACK_RUNTIME_DIR):$$PATH" ./build/motive-rack-tests.exe

# The Strings module inside Rack's engine (no window): presets, cables, bypass.
.PHONY: test-strings-rack
test-strings-rack:
	@test -n "$(RACK_RUNTIME_DIR)" || (echo "Set RACK_RUNTIME_DIR to the installed Rack directory"; exit 1)
	mkdir -p build
	$(CXX) $(STRINGS_FLAGS) -Wno-unused-parameter -Wno-cpp -I$(RACK_DIR)/include -I$(RACK_DIR)/dep/include tests/test_strings_rack.cpp $(STRINGS_SOURCES) -L$(RACK_DIR) -lRack $(TEST_LDFLAGS) -o build/strings-rack-tests.exe
ifdef CODESIGN
	$(CODESIGN) build/strings-rack-tests.exe
endif
	PATH="$(RACK_RUNTIME_DIR):$$PATH" ./build/strings-rack-tests.exe
endif
