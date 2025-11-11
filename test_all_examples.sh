#!/bin/bash
# Test script for building all examples with GCC or LLVM compiler
#
# Usage:
#   ./test_all_examples.sh          # Test with GCC (default)
#   ./test_all_examples.sh gcc      # Test with GCC
#   ./test_all_examples.sh llvm      # Test with LLVM

set -e

# Get compiler from argument or default to gcc
COMPILER=${1:-gcc}

if [ "$COMPILER" != "gcc" ] && [ "$COMPILER" != "llvm" ]; then
    echo "Error: Compiler must be 'gcc' or 'llvm'"
    echo "Usage: $0 [gcc|llvm]"
    exit 1
fi

# Get script directory and navigate to Examples
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
EXAMPLES_DIR="${SCRIPT_DIR}/Examples/MPC5744P"

if [ ! -d "$EXAMPLES_DIR" ]; then
    echo "Error: Examples directory not found: $EXAMPLES_DIR"
    exit 1
fi

cd "$EXAMPLES_DIR"

echo "=========================================="
echo "Testing all examples with COMPILER=$COMPILER"
echo "=========================================="
echo ""

# Counters
TOTAL=0
PASSED=0
FAILED=0
FAILED_LIST=()

# Test each example
for dir in */; do
    # Remove trailing slash
    dir=${dir%/}
    
    # Skip if no Makefile
    if [ ! -f "$dir/Makefile" ]; then
        continue
    fi
    
    TOTAL=$((TOTAL + 1))
    echo "[$TOTAL] Building $dir..."
    
    # Build with specified compiler
    if (cd "$dir" && COMPILER="$COMPILER" make clean >/dev/null 2>&1 && COMPILER="$COMPILER" make >/dev/null 2>&1); then
        echo "  ✓ $dir - SUCCESS"
        PASSED=$((PASSED + 1))
    else
        echo "  ✗ $dir - FAILED"
        FAILED=$((FAILED + 1))
        FAILED_LIST+=("$dir")
    fi
done

echo ""
echo "=========================================="
echo "Results:"
echo "  Total:  $TOTAL"
echo "  Passed: $PASSED"
echo "  Failed: $FAILED"
echo "=========================================="

if [ $FAILED -gt 0 ]; then
    echo ""
    echo "Failed examples:"
    for example in "${FAILED_LIST[@]}"; do
        echo "  - $example"
    done
    exit 1
else
    echo ""
    echo "All examples built successfully!"
    exit 0
fi

