CXX := g++

BUILD_DIR := build
TARGET := $(BUILD_DIR)/compiler.exe

SOURCES := $(wildcard source/*.cpp) $(wildcard library/*.cpp)

CPPFLAGS := -Iinclude -Ilibrary

WARNINGS := \
    -Wall \
    -Wextra \
    -Wpedantic \
    -Werror \
    -Wconversion \
    -Wsign-conversion \
    -Wshadow \
    -Wformat=2 \
    -Wundef \
    -Wcast-align \
    -Wnull-dereference \
    -Wdouble-promotion \
    -Wimplicit-fallthrough

COMMON_FLAGS := \
    -std=c++20 \
    -fno-exceptions

BUILD ?= debug

ifeq ($(BUILD),debug)

CXXFLAGS := \
    $(COMMON_FLAGS) \
    $(WARNINGS) \
    -O0 \
    -g3

else ifeq ($(BUILD),release)

CXXFLAGS := \
    $(COMMON_FLAGS) \
    $(WARNINGS) \
    -O2 \
    -DNDEBUG

else

$(error Invalid BUILD configuration: $(BUILD))

endif

# Windows command interpreter
SHELL := cmd.exe
.SHELLFLAGS := /C

.PHONY: all clean

all: $(TARGET)

$(TARGET): $(SOURCES)
	if not exist "$(BUILD_DIR)" mkdir "$(BUILD_DIR)"
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(SOURCES) -o $@

clean:
	if exist "$(BUILD_DIR)" rmdir /S /Q "$(BUILD_DIR)"
