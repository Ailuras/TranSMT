
# Wrapper Makefile for CMake

SOURCE_DIR = ..
BUILD_DIR = build
BIN = $(BUILD_DIR)/bin/regsplit

.PHONY: all clean run test

all: $(BUILD_DIR)/Makefile
	@echo "Building project..."
	@$(MAKE) -C $(BUILD_DIR)

$(BUILD_DIR)/Makefile:
	@echo "Configuring CMake..."
	@mkdir -p $(BUILD_DIR)
	@cd $(BUILD_DIR) && cmake $(SOURCE_DIR)

clean:
	@echo "Cleaning build directory..."
	@rm -rf $(BUILD_DIR)

run: all
	@echo "Running regsplit..."
	@$(BIN)

test: all
	@echo "Running verification..."
	@$(BIN) ./benchmarks/QF_S/02_track_4.smt2
