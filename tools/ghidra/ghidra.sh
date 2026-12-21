#!/usr/bin/env bash
# usage: tools/ghidra/ghidra.sh <collectors|steam> <Script> [script args...]
# Runs one of the scripts in this directory against the analysed executable
# in local/ghidra and prints only the script's own output.
set -euo pipefail

root=$(cd "$(dirname "$0")/../.." && pwd)
ghidra_home=${GHIDRA_HOME:-$HOME/.local/opt/ghidra_12.2_PUBLIC}

case ${1:-} in
    collectors) program=dlords.exe ;;
    steam) program=DLSteamEdition.exe ;;
    *) echo "usage: $0 <collectors|steam> <Script> [args...]" >&2; exit 2 ;;
esac
script=$2
shift 2

"$ghidra_home/support/analyzeHeadless" "$root/local/ghidra" dlords \
    -process "$program" -noanalysis -readOnly \
    -scriptPath "$root/tools/ghidra" -postScript "$script.java" "$@" 2>&1 |
    sed -n 's/^@@ \{0,1\}//p'
