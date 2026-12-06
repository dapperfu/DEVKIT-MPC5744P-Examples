#!/usr/bin/env bash
########################################################################
# misra-tidy.sh
#
# Checks every C example against MISRA C:2012 with the MISRA addon of
# cppcheck (https://cppcheck.sourceforge.io), as an example of putting a
# MISRA check into a code-checking step such as CI or a pre-commit hook.
#
# Usage:
#   ./misra-tidy.sh [options] [example ...]
#
#   example       Example directory, such as examples/basics/Hello_World.
#                 Default: every directory examples/<category>/<project>
#                 that has a Makefile.
#
# Options:
#   -o DIR        Directory for the reports (default: build/misra-tidy)
#   -a            Check every .c file of an example, including the bundled
#                 FreeRTOS kernel. Default: skip FreeRTOS/, which is
#                 third-party code.
#   -h            Print this help
#
# Environment:
#   CPPCHECK      The cppcheck command. Default: cppcheck in PATH.
#                 "pipx install cppcheck" installs one with the addon.
#
# What is checked:
#   The .c files of an example and the headers they include, with every
#   directory of the example that has a header as an include directory.
#   No macro is defined: cppcheck checks each combination of the #if
#   conditions it finds in a file (up to 12). The addon covers most rules
#   of MISRA C:2012 and its amendments, but few of the directives; cppcheck
#   --doc and the addon's documentation list them.
#
#   A deviation is recorded in the source, on the line before the code:
#       /* cppcheck-suppress misra-c2012-11.4 ; reason */
#
# Output:
#   One line per example with its number of findings and the number of
#   files cppcheck could not check, then the totals by guideline. The
#   findings themselves go to DIR/<category>/<project>.txt, one per line as
#   path:line: RULE, where RULE is a rule (R17.7) or a directive (D4.10),
#   and what cppcheck printed for an unchecked file goes to DIR/errors.txt.
#   The MISRA rule texts are not public, so a finding has the number only.
#
# Exit status:
#   0  no findings
#   1  at least one example has findings
#   2  cppcheck is missing or could not check a file, or the arguments
#      are wrong
########################################################################

set -u

usage() {
    # Print the comment block at the top of this file, without the '# '.
    sed -n '2,/^####*$/{/^####*$/d;s/^# \{0,1\}//;p}' "$0"
}

out_dir=build/misra-tidy
all_sources=0

while getopts 'o:ah' opt; do
    case ${opt} in
        o) out_dir=${OPTARG} ;;
        a) all_sources=1 ;;
        h) usage; exit 0 ;;
        *) usage >&2; exit 2 ;;
    esac
done
shift $((OPTIND - 1))

# Paths in the reports are relative to the repository root.
root=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)

# Example arguments are relative to where the script was called from.
examples=()
for arg in "$@"; do
    if ! dir=$(cd "${arg}" 2>/dev/null && pwd); then
        echo "misra-tidy.sh: no such example directory: ${arg}" >&2
        exit 2
    fi
    case ${dir} in
        "${root}"/*) examples+=("${dir#"${root}"/}") ;;
        *) echo "misra-tidy.sh: not inside ${root}: ${arg}" >&2; exit 2 ;;
    esac
done

case ${out_dir} in
    /*) ;;
    *) out_dir=${PWD}/${out_dir} ;;
esac

cd "${root}" || exit 2

########################################################################
# Find cppcheck
########################################################################

CPPCHECK=${CPPCHECK:-cppcheck}
if ! command -v "${CPPCHECK}" >/dev/null 2>&1; then
    echo "misra-tidy.sh: ${CPPCHECK} not found. Install cppcheck, for example with" >&2
    echo "  pipx install cppcheck" >&2
    echo "or set CPPCHECK to the command." >&2
    exit 2
fi

########################################################################
# Find the examples
########################################################################

if [ ${#examples[@]} -eq 0 ]; then
    for makefile in examples/*/*/Makefile; do
        [ -f "${makefile}" ] && examples+=("${makefile%/Makefile}")
    done
fi

if [ ${#examples[@]} -eq 0 ]; then
    echo "misra-tidy.sh: no examples found under ${root}/examples" >&2
    exit 2
fi

########################################################################
# Check each example
########################################################################

mkdir -p "${out_dir}" || exit 2
errors=${out_dir}/errors.txt
: > "${errors}"

# A finding is a line path:line: RULE, where RULE is a rule (R17.7) or a
# directive (D4.10).
finding='^[^:]+:[0-9]+: [DR][0-9]+(\.[0-9]+)+$'
# cppcheck messages that mean a file was not analysed
not_checked=': (syntaxError|unknownMacro|preprocessorErrorDirective|internalAstError|internalError|cppcheckError|missingInclude)$'

total=0
with_findings=0
failed=0
reports=()

printf '%-55s %6s %9s %10s\n' "Example (MISRA C:2012)" Files Findings Unchecked

for example in "${examples[@]}"; do
    sources=()
    while IFS= read -r -d '' source; do
        sources+=("${source}")
    done < <(
        if [ ${all_sources} -eq 1 ]; then
            find "${example}" -name '*.c' -print0
        else
            find "${example}" -name FreeRTOS -prune -o -name '*.c' -print0
        fi | sort -z
    )

    if [ ${#sources[@]} -eq 0 ]; then
        printf '%-55s %6d %9s %10s\n' "${example}" 0 - -
        continue
    fi

    # Every directory of the example with a header is an include directory
    includes=()
    while IFS= read -r dir; do
        includes+=("-I${dir}")
    done < <(find "${example}" -name '*.h' -printf '%h\n' | sort -u)

    report=${out_dir}/${example#examples/}.txt
    mkdir -p "$(dirname "${report}")"

    # --enable=style turns the addon's findings on. unix32 has the type
    # sizes of the e200: 32-bit int, long and pointers.
    "${CPPCHECK}" --addon=misra --enable=style --inline-suppr --quiet \
        --std=c99 --platform=unix32 -j "$(nproc)" \
        --suppress=missingIncludeSystem \
        --template='{file}:{line}: {id}' --template-location=' ' \
        "${includes[@]}" "${sources[@]}" > "${out_dir}/run.txt" 2>&1
    status=$?

    # Findings in the FreeRTOS headers are left out with its sources
    if [ ${all_sources} -eq 0 ]; then
        grep -v '/FreeRTOS/' "${out_dir}/run.txt" > "${out_dir}/run.tmp"
        mv "${out_dir}/run.tmp" "${out_dir}/run.txt"
    fi

    # misra-c2012-17.7 becomes R17.7, misra-c2012-dir-4.10 becomes D4.10.
    # One finding can come from several #if combinations: keep one.
    sed -nE 's/: misra-c2012-dir-([0-9.]+)$/: D\1/p; s/: misra-c2012-([0-9.]+)$/: R\1/p' \
        "${out_dir}/run.txt" | sort -u -t: -k1,1 -k2,2n -k3,3V > "${report}"

    unchecked=$(grep -E "${not_checked}" "${out_dir}/run.txt" | cut -d: -f1 | sort -u | wc -l)
    if [ ${status} -ne 0 ] && [ "${unchecked}" -eq 0 ]; then
        unchecked=${#sources[@]}
    fi
    if [ "${unchecked}" -gt 0 ]; then
        { echo "== ${example}: cppcheck exit status ${status}"
          grep -vE ': misra-c2012-|^ *$' "${out_dir}/run.txt"; } >> "${errors}"
    fi
    rm -f "${out_dir}/run.txt"

    count=$(grep -cE "${finding}" "${report}")
    printf '%-55s %6d %9d %10d\n' "${example}" ${#sources[@]} "${count}" "${unchecked}"
    reports+=("${report}")
    total=$((total + count))
    failed=$((failed + unchecked))
    [ "${count}" -gt 0 ] && with_findings=$((with_findings + 1))
done

########################################################################
# Summary
########################################################################

echo
echo "${total} findings in ${with_findings} of ${#examples[@]} examples"
echo "Reports: ${out_dir}"

if [ ${total} -gt 0 ]; then
    echo
    echo "Findings by guideline:"
    cat "${reports[@]}" | sed 's/^.*: //' |
        sort | uniq -c | sort -k1,1nr -k2,2V |
        awk '{ printf "  %-8s %7d\n", $2, $1 }'
fi

if [ ${failed} -gt 0 ]; then
    echo >&2
    echo "misra-tidy.sh: cppcheck could not check ${failed} files; see ${errors}" >&2
    exit 2
fi

[ ${total} -eq 0 ]
