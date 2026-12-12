CXX ?= g++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -Wpedantic

TARGET := build/store-console
ifeq ($(OS),Windows_NT)
TARGET := build/store-console.exe
endif

.PHONY: all clean
all: $(TARGET)

$(TARGET): store.cpp
	mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(LDFLAGS) $< $(LDLIBS) -o $@

clean:
	rm -rf build
