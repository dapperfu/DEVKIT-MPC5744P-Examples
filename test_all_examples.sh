#!/bin/bash
# Test script for building all examples with GCC or LLVM compiler
#
# Usage:
#   ./test_all_examples.sh          # Test with GCC (default)
#   ./test_all_examples.sh gcc      # Test with GCC only
#   ./test_all_examples.sh llvm     # Test with LLVM only
#   ./test_all_examples.sh both     # Test with both GCC and LLVM

# Don't use set -e because we want to handle errors manually when testing both compilers

# Get compiler from argument or default to gcc
COMPILER=${1:-gcc}

if [ "$COMPILER" != "gcc" ] && [ "$COMPILER" != "llvm" ] && [ "$COMPILER" != "both" ]; then
    echo "Error: Compiler must be 'gcc', 'llvm', or 'both'"
    echo "Usage: $0 [gcc|llvm|both]"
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

# Function to test with a specific compiler
test_compiler() {
    local compiler=$1
    local total=0
    local passed=0
    local failed=0
    local failed_list=()
    
    echo "=========================================="
    echo "Testing all examples with COMPILER=$compiler"
    echo "=========================================="
    echo ""
    
    # Test each example
    for dir in */; do
        # Remove trailing slash
        dir=${dir%/}
        
        # Skip if no Makefile
        if [ ! -f "$dir/Makefile" ]; then
            continue
        fi
        
        total=$((total + 1))
        echo "[$total] Building $dir with $compiler..."
        
        # Build with specified compiler
        if (cd "$dir" && COMPILER="$compiler" make clean >/dev/null 2>&1 && COMPILER="$compiler" make >/dev/null 2>&1); then
            echo "  ✓ $dir - SUCCESS"
            passed=$((passed + 1))
        else
            echo "  ✗ $dir - FAILED"
            failed=$((failed + 1))
            failed_list+=("$dir")
        fi
    done
    
    echo ""
    echo "=========================================="
    echo "Results for $compiler:"
    echo "  Total:  $total"
    echo "  Passed: $passed"
    echo "  Failed: $failed"
    echo "=========================================="
    
    if [ $failed -gt 0 ]; then
        echo ""
        echo "Failed examples with $compiler:"
        for example in "${failed_list[@]}"; do
            echo "  - $example"
        done
    fi
    
    echo ""
    return $failed
}

# Test based on compiler selection
if [ "$COMPILER" = "both" ]; then
    # Test both compilers
    GCC_FAILED=0
    LLVM_FAILED=0
    
    # Test GCC first (don't exit on failure)
    set +e
    test_compiler "gcc"
    GCC_FAILED=$?
    set -e
    echo ""
    echo ""
    
    # Test LLVM second (don't exit on failure)
    set +e
    test_compiler "llvm"
    LLVM_FAILED=$?
    set -e
    echo ""
    echo ""
    
    # Summary
    echo "=========================================="
    echo "Summary:"
    echo "  GCC:  $([ $GCC_FAILED -eq 0 ] && echo "PASSED" || echo "FAILED ($GCC_FAILED examples)")"
    echo "  LLVM: $([ $LLVM_FAILED -eq 0 ] && echo "PASSED" || echo "FAILED ($LLVM_FAILED examples)")"
    echo "=========================================="
    
    if [ $GCC_FAILED -eq 0 ] && [ $LLVM_FAILED -eq 0 ]; then
        echo ""
        echo "All examples built successfully with both compilers!"
        exit 0
    else
        exit 1
    fi
else
    # Test single compiler (exit on failure)
    set -e
    test_compiler "$COMPILER"
    exit $?
fi

