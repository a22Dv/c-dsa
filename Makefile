TARGET = cdsa-impl
COMPILER = gcc
STANDARD = c99
SRC = src/*.c
INCLUDES = $(wildcard include/*.h)

build-debug: $(SRC) $(INCLUDES)
	@mkdir -p ./build/debug/
	@$(COMPILER) --std=$(STANDARD) -O0 -g -Iinclude src/*.c -o ./build/debug/$(TARGET) 
build-release: $(SRC) $(INCLUDES)
	@mkdir -p build/release/
	@$(COMPILER) --std=$(STANDARD) -O2 -Iinclude src/*.c -o ./build/release/$(TARGET)

debug: build-debug
	@./build/debug/$(TARGET)
release: build-release
	@./build/release/$(TARGET)