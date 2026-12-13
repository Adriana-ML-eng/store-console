CXX ?= g++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -Wpedantic

TARGET := build/store-console
COMPACT := build/store-console-compact
ifeq ($(OS),Windows_NT)
TARGET := build/store-console.exe
COMPACT := build/store-console-compact.exe
endif

.PHONY: all clean compact
all: $(TARGET)
compact: $(COMPACT)

$(TARGET): store.cpp
	mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(LDFLAGS) $< $(LDLIBS) -o $@

$(COMPACT): store-compact.cpp
	mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(LDFLAGS) $< $(LDLIBS) -o $@

clean:
	-rm -rf build
