#!/usr/bin/env bash
# usage: tools/ghidra/ghidra.sh <collectors|steam|granny|granny-steam> <Script> [script args...]
# Runs one of the scripts in this directory against an analysed program
# in local/ghidra and prints only the script's own output.
set -euo pipefail

root=$(cd "$(dirname "$0")/../.." && pwd)
ghidra_home=${GHIDRA_HOME:-$HOME/.local/opt/ghidra_12.2_PUBLIC}

folder=dlords
case ${1:-} in
    collectors) program=dlords.exe ;;
    steam) program=DLSteamEdition.exe ;;
    granny) program=granny2.dll ;;
    granny-steam) program=granny2.dll folder=dlords/steam ;;
    *) echo "usage: $0 <collectors|steam|granny|granny-steam> <Script> [args...]" >&2; exit 2 ;;
esac
script=$2
shift 2

"$ghidra_home/support/analyzeHeadless" "$root/local/ghidra" "$folder" \
    -process "$program" -noanalysis -readOnly \
    -scriptPath "$root/tools/ghidra" -postScript "$script.java" "$@" 2>&1 |
    sed -n 's/^@@ \{0,1\}//p'
