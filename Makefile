# Project config
SRC_DIR = src
BUILD_DIR = build
TARGET = $(BUILD_DIR)/asciivideo

CC = clang

CFLAGS = -Wall -Wextra -g -Iinclude $(shell pkg-config --cflags libavformat libavcodec libavutil libswscale)
LDFLAGS = $(shell pkg-config --libs libavformat libavcodec libavutil libswscale)

# Create build dir if missing
$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

# Pattern rule: compile a .c file from src to object in build
$(BUILD_DIR)/%.o: $(SRC_DIR)/%.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

# Build executable from object file in build
$(TARGET): $(BUILD_DIR)/main.o
	$(CC) $^ $(LDFLAGS) -o $@

# Build rule invoked as "make filename.c"
%.c: 
	$(MAKE) $(TARGET)

# Default target: build asciivideo
all: $(TARGET)

# Clean build artifacts
clean:
	rm -rf $(BUILD_DIR)/*

.PHONY: all clean
