RACK_DIR ?= ../Rack-SDK

SOURCES += $(wildcard src/*.cpp)
DISTRIBUTABLES += res LICENSE

include $(RACK_DIR)/plugin.mk

TEST_BINARY := build/native-tests
QUANTIZER_TEST_BINARY := build/quantizer-tests
ifdef ARCH_WIN
WIN_THREAD_FLAGS := -static-libgcc -Wl,-Bstatic -lwinpthread -Wl,-Bdynamic
LDFLAGS += $(WIN_THREAD_FLAGS)
TEST_LDFLAGS := -static-libstdc++ $(WIN_THREAD_FLAGS)
TEST_BINARY := $(TEST_BINARY).exe
QUANTIZER_TEST_BINARY := $(QUANTIZER_TEST_BINARY).exe
endif
ifdef ARCH_LIN
FLAGS += -pthread
LDFLAGS += -pthread
endif

.PHONY: test
test:
	mkdir -p build
	$(CXX) -D_USE_MATH_DEFINES -std=c++11 -O2 -Wall -Wextra -pthread -I$(RACK_DIR)/include -I$(RACK_DIR)/dep/include tests/test_cantus.cpp src/cantus.cpp $(TEST_LDFLAGS) -o $(TEST_BINARY)
	$(CXX) -D_USE_MATH_DEFINES -std=c++11 -O2 -Wall -Wextra tests/test_quantizer.cpp src/quantizer.cpp src/registers.cpp src/harmony.cpp src/cantus.cpp $(TEST_LDFLAGS) -o $(QUANTIZER_TEST_BINARY)
ifdef CODESIGN
	$(CODESIGN) $(TEST_BINARY)
	$(CODESIGN) $(QUANTIZER_TEST_BINARY)
endif
	./$(TEST_BINARY)
	./$(QUANTIZER_TEST_BINARY)
