#!/bin/bash
# Linux and macOS: what the .bat files do on Windows. Needs Docker. The results are in switch2/kit/out.
#   ./gowiiinx2.sh make <game folder> [update]      your copy of the game in, the game file out
#   ./gowiiinx2.sh send <ip> <game folder> [update] everything to the console, by FTP
#   ./gowiiinx2.sh logs <ip>                        the logs of the last run
set -euo pipefail
kit=$(cd "$(dirname "$0")" && pwd); src=$(cd "$kit/../.." && pwd); mkdir -p "$kit/out"
usage() { sed -n '3,5p' "$0" | cut -c5-; exit 2; }
run() { docker run --rm -e JOBS="${JOBS:-}" -v gowiiinx2-game:/port -v "$src:/src:ro" -v "$kit/out:/result" "$@"; }
dump() {
    [ -f "$1/eboot.bin" ] || { echo "There is no eboot.bin in $1"; exit 1; }
    local update=${2:-}
    [ -n "$update" ] || [ ! -f "${1%/}-patch/eboot.bin" ] || update=${1%/}-patch
    game=(-v "$(cd "$1" && pwd):/game:ro")
    [ -z "$update" ] || { echo "Update folder: $update"; game+=(-v "$(cd "$update" && pwd):/update:ro"); }
}
go=(gowiiinx2-game bash /src/switch2/kit/run.sh)
docker info > /dev/null 2>&1 || { echo "Docker is not running."; exit 1; }
case ${1:-} in make|send|logs) docker build -t gowiiinx2-game "$src/switch2/game_file";; *) usage;; esac
case $1 in
    make) [ $# -ge 2 ] || usage; dump "$2" "${3:-}"; run "${game[@]}" "${go[@]}" build;;
    send) [ $# -ge 3 ] || usage; dump "$3" "${4:-}"; run "${game[@]}" "${go[@]}" send "$2";;
    logs) [ $# -ge 2 ] || usage; run "${go[@]}" logs "$2";;
esac
