#!/bin/bash
# ============================================================
# Project : Hospital Patient Triage & Bed Allocator
# Script  : start_hospital.sh
# Group   : Group 07
# Members : Ali Raza (24F-0616), Khizer (24F-0696)
# Date    : 2026-04-26
# Purpose : Initialize IPC resources and launch the admissions
#           manager process in the background.
# Usage   : ./start_hospital.sh [--strategy best|first|worst]
# ============================================================

# ---- go to project root directory ----
SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
cd "$SCRIPT_DIR/.." || exit 1

# ---- print startup banner ----
echo "=============================================="
echo "   Hospital Patient Triage & Bed Allocator"
echo "   Group 07 | Ali Raza | Khizer"
echo "=============================================="
echo " Ward capacity:"
echo "   ICU       : 4 beds (3 care units each)"
echo "   Isolation : 4 beds (2 care units each)"
echo "   General   : 12 beds (1 care unit each)"
echo " Total care units: 28"
echo "=============================================="

# ---- check that binaries exist ----
if [ ! -f "./admissions" ]; then
    echo "Error: admissions binary not found. Run 'make all' first."
    exit 1
fi
if [ ! -f "./patient_simulator" ]; then
    echo "Error: patient_simulator binary not found. Run 'make all' first."
    exit 1
fi

# ---- remove leftover ipc resources from previous run ----
ipcrm -M 0xBEDF00D 2>/dev/null
rm -f /tmp/discharge_fifo
# remove leftover posix semaphores
rm -f /dev/shm/sem_icu_limit 2>/dev/null
rm -f /dev/shm/sem_isolation_limit 2>/dev/null
rm -f /dev/shm/sem_queue_slots 2>/dev/null

# ---- create logs directory ----
mkdir -p logs

# ---- clear old log files ----
> logs/schedule_log.txt
> logs/memory_log.txt

echo "" >> logs/memory_log.txt
echo "=== Hospital started at $(date) ===" >> logs/memory_log.txt
echo "=== Hospital started at $(date) ===" >> logs/schedule_log.txt

# ---- handle strategy flag ----
STRATEGY_FLAG=""
if [ "$1" == "--strategy" ] && [ -n "$2" ]; then
    STRATEGY_FLAG="--strategy $2"
    echo " Allocation strategy: $2"
else
    echo " Allocation strategy: best (default)"
fi
echo "=============================================="

# ---- create the discharge fifo ----
mkfifo /tmp/discharge_fifo 2>/dev/null || true

# ---- launch admissions manager in background ----
# admissions reads patient data from stdin (pipe from triage.sh)
# we create a named pipe for triage input
TRIAGE_PIPE="/tmp/triage_input_pipe"
mkfifo "$TRIAGE_PIPE" 2>/dev/null || true

# start admissions reading from the triage pipe
./admissions $STRATEGY_FLAG < "$TRIAGE_PIPE" &
ADMISSIONS_PID=$!

# save pid to file so stop_hospital.sh can find it
echo "$ADMISSIONS_PID" > /tmp/hospital_admissions.pid
echo "$TRIAGE_PIPE" > /tmp/hospital_triage_pipe.path

echo ""
echo " Admissions manager started (PID: $ADMISSIONS_PID)"
echo " Triage pipe: $TRIAGE_PIPE"
echo ""
echo " To admit a patient:"
echo "   echo 'Name Age Severity' > $TRIAGE_PIPE"
echo "   OR: ./scripts/triage.sh Name Age Severity > $TRIAGE_PIPE"
echo ""
echo " To stop the hospital:"
echo "   ./scripts/stop_hospital.sh"
echo "=============================================="
