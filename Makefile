RACK_DIR ?= ../Rack-SDK

SOURCES += $(wildcard src/*.cpp)
DISTRIBUTABLES += res LICENSE
LDFLAGS += -static-libgcc -Wl,-Bstatic -lwinpthread -Wl,-Bdynamic

include $(RACK_DIR)/plugin.mk

.PHONY: test
test:
	mkdir -p build
	$(CXX) -D_USE_MATH_DEFINES -std=c++11 -O2 -Wall -Wextra -pthread -I$(RACK_DIR)/include -I$(RACK_DIR)/dep/include tests/test_cantus.cpp src/cantus.cpp -o build/native-tests.exe
	./build/native-tests.exe
