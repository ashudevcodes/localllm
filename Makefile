CC ?= cc
CFLAGS ?= -O2 -pipe -std=c11 -Wall -Wextra -Wpedantic
CPPFLAGS ?= -Iinclude -D_POSIX_C_SOURCE=200809L
LDFLAGS ?=

TARGET := localllm
BUILD_DIR := build
SOURCES := $(wildcard src/*.c src/*/*.c)
OBJECTS := $(patsubst src/%.c,$(BUILD_DIR)/%.o,$(SOURCES))
HEADERS := $(wildcard include/*.h)

.PHONY: all clean install fmt static zip

all: $(TARGET)

$(TARGET): $(OBJECTS)
	$(CC) $(CFLAGS) $(OBJECTS) -o $@ $(LDFLAGS)

$(BUILD_DIR)/%.o: src/%.c $(HEADERS)
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

static: CFLAGS += -static
static: LDFLAGS += -static
static: $(TARGET)

clean:
	rm -rf $(BUILD_DIR) $(TARGET)
	rm -f "localllm.zip"

fmt:
	@clang-format -i $(SOURCES) $(HEADERS)

zip:
	@rm -f "localllm.zip"
	@zip -r "localllm.zip" ../localllm
	@printf '%s\n' \
		'This zip is only for my local setup usecase. Not for public use' \
		'DO NOT SHARE THIS ZIP FILE IT CONTAIN ALL FILE FROM THIS DIRECTORY'

install: $(TARGET)
	cp localllm ~/.local/bin/
