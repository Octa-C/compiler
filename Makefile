
CXX       = g++

CXXFLAGS  = -std=c++17 -O2 -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion
CXXFLAGS += -Wold-style-cast -Wnon-virtual-dtor -Woverloaded-virtual
CXXFLAGS += -Wmissing-declarations -Wzero-as-null-pointer-constant -Wextra-semi

LDFLAGS   = -pthread

CPPFLAGS  = -Iir/include -Ilexer/include -Iparser/include -Iutils/include -Itests/unit -MMD -MP

# The sanitizer flags. make sanitize builds with them into its own directory.
SANITIZE  = -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer -g

BUILD   ?= build
EXTRA   ?=
CXXFLAGS += $(EXTRA)
LDFLAGS  += $(EXTRA)

ifeq ($(OS),Windows_NT)
  EXE = .exe
endif

PYTHON ?= $(if $(wildcard .venv/bin/python),.venv/bin/python,python3)
TARGET  = $(BUILD)/octacc$(EXE)
UNIT    = $(BUILD)/unit_tests$(EXE)

LIBSRCS  = $(wildcard lexer/src/*.cpp) $(wildcard parser/src/*.cpp) $(wildcard utils/src/*.cpp)
LIBSRCS += $(wildcard ir/src/*.cpp)
UNITSRCS = $(wildcard tests/unit/*.cpp)

LIBOBJS  = $(LIBSRCS:%.cpp=$(BUILD)/%.o)
MAINOBJ  = $(BUILD)/main.o
UNITOBJS = $(UNITSRCS:%.cpp=$(BUILD)/%.o)
DEPS     = $(LIBOBJS:.o=.d) $(MAINOBJ:.o=.d) $(UNITOBJS:.o=.d)

FORMAT  = main.cpp $(wildcard lexer/*/*.hpp lexer/*/*.cpp parser/*/*.hpp parser/*/*.cpp)
FORMAT += $(wildcard utils/*/*.hpp utils/*/*.cpp tests/unit/*.hpp tests/unit/*.cpp)
FORMAT += $(wildcard ir/*/*.hpp ir/*/*.cpp)

.PHONY: all test sanitize format clean

all: $(TARGET)

$(TARGET): $(MAINOBJ) $(LIBOBJS)
	$(CXX) $^ $(LDFLAGS) -o $@

$(UNIT): $(UNITOBJS) $(LIBOBJS)
	$(CXX) $^ $(LDFLAGS) -o $@

$(BUILD)/%.o: %.cpp
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) $(CPPFLAGS) -c $< -o $@

# make test ARGS=-v lists every error in each failing case
test: $(TARGET) $(UNIT)
	$(PYTHON) -m pytest tests --compiler=$(TARGET) $(ARGS)

# the same tests, with the program built with AddressSanitizer and UndefinedBehaviorSanitizer
sanitize:
	$(MAKE) BUILD=build-asan EXTRA="$(SANITIZE)" test

format:
	clang-format -i $(FORMAT)

clean:
	rm -rf build build-asan

-include $(DEPS)
