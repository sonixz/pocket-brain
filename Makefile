# Pocket Brain host build: core library, unit tests and the pbcard tool.
# Nothing here talks to the device.

CXX      ?= g++
CXXSTD   := -std=c++17
WARN     := -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion \
            -Wnon-virtual-dtor -Wold-style-cast -Wcast-align -Wnull-dereference \
            -Wdouble-promotion -Wformat=2 -Werror
CXXFLAGS ?= -O2 -g
INCLUDES := -Ilib/pb_core/include
BUILD    := build/host
CLANG_FORMAT ?= clang-format

CORE_SRC := $(wildcard lib/pb_core/src/*.cpp)
SOURCES  := $(CORE_SRC) test/host/test_main.cpp tools/pbcard/pbcard.cpp \
            $(wildcard lib/pb_core/include/pb/*.hpp)

.PHONY: all test lint format format-check scan clean

all: $(BUILD)/test_core $(BUILD)/pbcard

$(BUILD)/test_core: $(CORE_SRC) test/host/test_main.cpp $(wildcard lib/pb_core/include/pb/*.hpp)
	@mkdir -p $(BUILD)
	$(CXX) $(CXXSTD) $(WARN) $(CXXFLAGS) -fsanitize=address,undefined $(INCLUDES) \
	  $(CORE_SRC) test/host/test_main.cpp -o $@

$(BUILD)/pbcard: $(CORE_SRC) tools/pbcard/pbcard.cpp $(wildcard lib/pb_core/include/pb/*.hpp)
	@mkdir -p $(BUILD)
	$(CXX) $(CXXSTD) $(WARN) $(CXXFLAGS) $(INCLUDES) $(CORE_SRC) tools/pbcard/pbcard.cpp -o $@

test: $(BUILD)/test_core $(BUILD)/pbcard
	./$(BUILD)/test_core
	./$(BUILD)/pbcard check test/fixtures/card-good
	! ./$(BUILD)/pbcard check test/fixtures/card-bad > /dev/null

# Lint = strict compile of every translation unit with all warnings as errors.
lint:
	$(CXX) $(CXXSTD) $(WARN) -fsyntax-only $(INCLUDES) $(CORE_SRC) test/host/test_main.cpp tools/pbcard/pbcard.cpp

format:
	$(CLANG_FORMAT) -i $(SOURCES)

format-check:
	$(CLANG_FORMAT) --dry-run --Werror $(SOURCES)

# Public-safety scan of tracked files: secrets and hardware identifiers.
scan:
	bash tools/scan-public.sh

clean:
	rm -rf build
