#!/bin/sh
# run.sh - run every measurement and draw the figures (about 5 minutes).
#
#   make bench        (from the repository root), or:  sh bench/run.sh
#
# Writes figures and summary tables to bench/results/, raw data to bench/results/raw/.
set -e
cd "$(dirname "$0")/.."                       # repository root

make build/benchmark
BIN=./build/benchmark
OUT=bench/results
RAW=$OUT/raw

rm -rf "$OUT"
mkdir -p "$RAW/timeline"
{
    git log -1 --format='commit %h (%ad) %s' --date=short 2>/dev/null || true
    echo "machine: $(uname -srm)"
    echo "compiler: $(cc --version 2>&1 | head -1)"
    echo "date: $(date)"
} > "$RAW/machine.txt"

echo "[1/3] A/A check: segfit against itself (the ratio should be 1)"
$BIN throughput -a segfit,segfit -w main > "$RAW/aa_runs.csv"

echo "[2/3] throughput: simple vs segfit vs segfit_top"
$BIN throughput > "$RAW/throughput_runs.csv"

echo "[3/3] memory: H_min, U and breakdown"
$BIN memory -T "$RAW/timeline" > "$RAW/memory.csv"

python3 bench/plots.py "$OUT"
