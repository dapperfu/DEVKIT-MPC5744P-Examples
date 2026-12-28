#!/bin/sh
# Fail, and remove the ELF file, when a dynamic allocation function is linked.
#
# Usage: sh check-no-alloc.sh <nm> <elf>
#
# A script of its own rather than an sh -c in the CMakeLists.txt: Ninja runs
# commands through cmd.exe on Windows, which takes the | in the pattern as a
# pipe of its own.
nm="$1"
elf="$2"

symbols=$("$nm" "$elf") || exit 1
found=$(printf '%s\n' "$symbols" | tr -d '\r' | awk '{ print $NF }' |
    grep -x -E 'malloc|calloc|realloc|free|pvPortMalloc|vPortFree')
if [ -n "$found" ]; then
    echo "error: dynamic allocation linked: $found" >&2
    rm -f "$elf"
    exit 1
fi
