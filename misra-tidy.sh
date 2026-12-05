#!/usr/bin/env bash
########################################################################
# misra-tidy.sh
#
# Runs every C example through misra-tidy
# (https://github.com/dapperfu/clang-tidy-misra), as an example of putting
# a MISRA check into a code-checking step such as CI or a pre-commit hook.
#
# Usage:
#   ./misra-tidy.sh [options] [example ...]
#
#   example       Example directory, such as examples/basics/Hello_World.
#                 Default: every directory examples/<category>/<project>
#                 that has a Makefile.
#
# Options:
#   -s STD        Guideline set: c2012 (default) or c2023
#   -o DIR        Directory for the reports (default: build/misra-tidy)
#   -a            Check every .c file of an example, including the bundled
#                 FreeRTOS kernel. Default: skip FreeRTOS/, which is
#                 third-party code.
#   -h            Print this help
#
# Environment:
#   MISRA_TIDY    The misra-tidy command. Default: misra-tidy in PATH,
#                 then /opt/e200-toolchain/bin/misra-tidy.
#
# Output:
#   One line per example with its number of findings and the number of
#   files misra-tidy could not check, then the totals by guideline. The
#   findings themselves go to DIR/<category>/<project>.txt, one per line as
#   path:RULE text, and what misra-tidy printed for an unchecked file goes
#   to DIR/errors.txt.
#
# Exit status:
#   0  no findings
#   1  at least one example has findings
#   2  misra-tidy is missing or could not check a file, or the arguments
#      are wrong
########################################################################

set -u

usage() {
    # Print the comment block at the top of this file, without the '# '.
    sed -n '2,/^####*$/{/^####*$/d;s/^# \{0,1\}//;p}' "$0"
}

std=c2012
out_dir=build/misra-tidy
all_sources=0

while getopts 's:o:ah' opt; do
    case ${opt} in
        s) std=${OPTARG} ;;
        o) out_dir=${OPTARG} ;;
        a) all_sources=1 ;;
        h) usage; exit 0 ;;
        *) usage >&2; exit 2 ;;
    esac
done
shift $((OPTIND - 1))

case ${std} in
    c2012|c2023) ;;
    *) echo "misra-tidy.sh: -s takes c2012 or c2023, not '${std}'" >&2; exit 2 ;;
esac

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
# Find misra-tidy
########################################################################

if [ -z "${MISRA_TIDY:-}" ]; then
    if command -v misra-tidy >/dev/null 2>&1; then
        MISRA_TIDY=misra-tidy
    elif [ -x /opt/e200-toolchain/bin/misra-tidy ]; then
        MISRA_TIDY=/opt/e200-toolchain/bin/misra-tidy
    else
        echo "misra-tidy.sh: misra-tidy not found. Install it from" >&2
        echo "  https://github.com/dapperfu/clang-tidy-misra" >&2
        echo "or set MISRA_TIDY to the command." >&2
        exit 2
    fi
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

# A finding starts a line as path:RULE, where RULE is a rule (R17.9) or a
# directive (D4.10). Its text can run over several lines.
finding='^[^:]+:[DR][0-9]+(\.[0-9]+)+ '

total=0
with_findings=0
failed=0
reports=()

printf '%-55s %6s %9s %10s\n' "Example (--std ${std})" Files Findings Unchecked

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

    report=${out_dir}/${example#examples/}.txt
    mkdir -p "$(dirname "${report}")"
    : > "${report}"

    # One file per run: misra-tidy stops at the first file it cannot read,
    # so a run over several files would lose the files after that one.
    unchecked=0
    for source in "${sources[@]}"; do
        "${MISRA_TIDY}" --std "${std}" "${source}" > "${out_dir}/file.txt" 2> "${out_dir}/file.err"
        status=$?
        # misra-tidy exits 0 for a clean file and 1 when it reports
        # findings. Anything else, or exit 1 without a finding, is a
        # failed run.
        if [ ${status} -gt 1 ] ||
            { [ ${status} -eq 1 ] && ! grep -qE "${finding}" "${out_dir}/file.txt"; }; then
            { echo "== ${source}: misra-tidy exit status ${status}"; cat "${out_dir}/file.err"; } >> "${errors}"
            unchecked=$((unchecked + 1))
        else
            cat "${out_dir}/file.txt" >> "${report}"
        fi
    done
    rm -f "${out_dir}/file.txt" "${out_dir}/file.err"

    count=$(grep -cE "${finding}" "${report}")
    printf '%-55s %6d %9d %10d\n' "${example}" ${#sources[@]} "${count}" ${unchecked}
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
    grep -hoE "${finding}" "${reports[@]}" | sed 's/^[^:]*://; s/ $//' |
        sort | uniq -c | sort -k1,1nr -k2,2V |
        awk '{ printf "  %-8s %7d\n", $2, $1 }'
fi

if [ ${failed} -gt 0 ]; then
    echo >&2
    echo "misra-tidy.sh: misra-tidy failed on ${failed} files; see ${errors}" >&2
    exit 2
fi

[ ${total} -eq 0 ]
