#!/bin/bash
# Boolean Layer Test Suite Runner

set -e

REGSPLIT="./build/REG-Split"
TEST_DIR="test/bool"
OUTPUT_DIR="test/bool/output"

# Colors for output
GREEN='\033[0;32m'
RED='\033[0;31m'
YELLOW='\033[1;33m'
NC='\033[0m' # No Color

echo "========================================"
echo "REG-Split Boolean Layer Test Suite"
echo "========================================"
echo ""

# Check if executable exists
if [ ! -f "$REGSPLIT" ]; then
    echo -e "${RED}Error: REG-Split executable not found at $REGSPLIT${NC}"
    echo "Please run 'make' in the build directory first."
    exit 1
fi

# Create output directory
mkdir -p "$OUTPUT_DIR"

# Test counter
PASSED=0
FAILED=0
TOTAL=0

# Function to run a single test
run_test() {
    local test_file=$1
    local test_name=$(basename "$test_file" .smt2)
    local output_file="$OUTPUT_DIR/${test_name}_out.smt2"
    local log_file="$OUTPUT_DIR/${test_name}.log"
    
    TOTAL=$((TOTAL + 1))
    
    echo -n "Running $test_name... "
    
    # Run REG-Split with debug logging
    if $REGSPLIT "$test_file" "$output_file" -l 0 > "$log_file" 2>&1; then
        echo -e "${GREEN}PASS${NC}"
        PASSED=$((PASSED + 1))
        
        # Show key metrics from log
        echo "  Atoms registered: $(grep -c "Registered Atom" "$log_file" || echo 0)"
        echo "  CNF clauses: $(grep "Generated.*CNF clauses" "$log_file" | grep -oE '[0-9]+' | head -1 || echo 0)"
        echo "  Propagated units: $(grep -c "Propagated unit" "$log_file" || echo 0)"
    else
        echo -e "${RED}FAIL${NC}"
        FAILED=$((FAILED + 1))
        echo "  See log: $log_file"
    fi
    echo ""
}

# Run all tests
for test_file in "$TEST_DIR"/*.smt2; do
    if [ -f "$test_file" ]; then
        run_test "$test_file"
    fi
done

echo "========================================"
echo "Test Summary:"
echo "  Total:  $TOTAL"
echo -e "  Passed: ${GREEN}$PASSED${NC}"
if [ $FAILED -gt 0 ]; then
    echo -e "  Failed: ${RED}$FAILED${NC}"
else
    echo -e "  Failed: $FAILED"
fi
echo "========================================"

# Exit with error if any test failed
if [ $FAILED -gt 0 ]; then
    exit 1
fi

exit 0
