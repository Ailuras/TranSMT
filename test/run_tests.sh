#!/bin/bash
# REG-Split Unified Test Suite Runner

set -e

REGSPLIT="./build/REG-Split"
TEST_BASE="test"
OUTPUT_BASE="test/output"

# Colors
GREEN='\033[0;32m'
RED='\033[0;31m'
YELLOW='\033[1;33m'
BLUE='\033[0;34m'
NC='\033[0m'

echo "========================================"
echo "REG-Split Unified Test Suite"
echo "========================================"
echo ""

# Check executable
if [ ! -f "$REGSPLIT" ]; then
    echo -e "${RED}Error: REG-Split executable not found${NC}"
    echo "Run 'cd build && make' first."
    exit 1
fi

# Counters
TOTAL=0
PASSED=0
FAILED=0

# Run single test
run_test() {
    local test_file=$1
    local category=$2
    local test_name=$(basename "$test_file" .smt2)
    local output_dir="$OUTPUT_BASE/$category"
    local output_file="$output_dir/${test_name}_out.smt2"
    local log_file="$output_dir/${test_name}.log"
    
    mkdir -p "$output_dir"
    TOTAL=$((TOTAL + 1))
    
    printf "  %-35s" "$test_name"
    
    if $REGSPLIT "$test_file" "$output_file" -l 0 > "$log_file" 2>&1; then
        echo -e "${GREEN}PASS${NC}"
        PASSED=$((PASSED + 1))
    else
        echo -e "${RED}FAIL${NC}"
        FAILED=$((FAILED + 1))
    fi
}

# Run category
run_category() {
    local category=$1
    local dir="$TEST_BASE/$category"
    
    if [ ! -d "$dir" ]; then
        return
    fi
    
    local count=$(find "$dir" -maxdepth 1 -name "*.smt2" | wc -l | tr -d ' ')
    if [ "$count" -eq 0 ]; then
        return
    fi
    
    echo -e "${BLUE}[$category]${NC} ($count tests)"
    
    for test_file in "$dir"/*.smt2; do
        if [ -f "$test_file" ]; then
            run_test "$test_file" "$category"
        fi
    done
    echo ""
}

# Run all categories
for category in bool theory split; do
    run_category "$category"
done

# Summary
echo "========================================"
echo "Test Summary:"
echo "  Total:  $TOTAL"
echo -e "  Passed: ${GREEN}$PASSED${NC}"
if [ $FAILED -gt 0 ]; then
    echo -e "  Failed: ${RED}$FAILED${NC}"
    exit 1
else
    echo "  Failed: 0"
fi
echo "========================================"
