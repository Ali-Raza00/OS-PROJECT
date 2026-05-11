#!/bin/bash
# ============================================================
# Project : Hospital Patient Triage & Bed Allocator
# Script  : stress_test.sh
# Group   : Group 07
# Members : Ali Raza (24F-0616), Khizer (24F-0696)
# Date    : 2026-04-26
# Purpose : Automated stress test — spawns 20 patient arrivals
#           in rapid succession to test concurrent handling.
# Usage   : ./scripts/stress_test.sh
# ============================================================

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
cd "$SCRIPT_DIR/.." || exit 1

TRIAGE_PIPE="/tmp/triage_input_pipe"

# ---- check that hospital is running ----
if [ ! -f /tmp/hospital_admissions.pid ]; then
    echo "Error: hospital is not running. Start it first with ./scripts/start_hospital.sh"
    exit 1
fi

if [ ! -p "$TRIAGE_PIPE" ]; then
    echo "Error: triage pipe not found at $TRIAGE_PIPE"
    exit 1
fi

echo "=============================================="
echo " Stress Test: sending 20 patients rapidly"
echo "=============================================="

# patient name list for variety
NAMES=("Ahmed" "Sara" "Ali" "Fatima" "Usman" "Ayesha" "Bilal" "Hina"
       "Zaid" "Nadia" "Omar" "Sana" "Hamza" "Rida" "Tariq" "Maryam"
       "Asad" "Lubna" "Faisal" "Amna")

for i in $(seq 1 20); do
    NAME="${NAMES[$((i-1))]}"
    # vary age between 10 and 80
    AGE=$((10 + RANDOM % 70))
    # vary severity between 1 and 10
    SEVERITY=$((1 + RANDOM % 10))

    echo " Sending patient $i: $NAME age=$AGE severity=$SEVERITY"
    echo "$NAME $AGE $SEVERITY" > "$TRIAGE_PIPE" &

    # small delay between patients (0.2 seconds)
    sleep 0.2
done

echo ""
echo " All 20 patients sent!"
echo " Watch the admissions manager output for results."
echo "=============================================="
