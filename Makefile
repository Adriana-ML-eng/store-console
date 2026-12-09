CXX ?= g++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -Wpedantic
LDLIBS ?= -lsqlite3
PYTHON ?= python3

SOURCES := $(wildcard src/*/*.cpp)
OBJECTS := $(patsubst src/%.cpp,build/%.o,$(SOURCES))
TARGET := build/store-console
ifeq ($(OS),Windows_NT)
TARGET := build/store-console.exe
endif

.PHONY: all clean test
all: $(TARGET)

$(TARGET): $(OBJECTS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@

build/%.o: src/%.cpp
	mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -MMD -MP -c $< -o $@

test: $(TARGET)
	$(PYTHON) tests/test_store.py

clean:
	rm -rf build

-include $(OBJECTS:.o=.d)
