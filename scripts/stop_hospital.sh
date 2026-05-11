#!/bin/bash
# ============================================================
# Project : Hospital Patient Triage & Bed Allocator
# Script  : stop_hospital.sh
# Group   : Group 07
# Members : Ali Raza (24F-0616), Khizer (24F-0696)
# Date    : 2026-04-26
# Purpose : Send SIGTERM to admissions, clean up all IPC
#           resources, and print a final ward status summary.
# Usage   : ./stop_hospital.sh
# ============================================================

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
cd "$SCRIPT_DIR/.." || exit 1

echo "=============================================="
echo " Stopping Hospital System..."
echo "=============================================="

# ---- read the admissions pid ----
PID_FILE="/tmp/hospital_admissions.pid"
PIPE_FILE="/tmp/hospital_triage_pipe.path"

if [ -f "$PID_FILE" ]; then
    ADMISSIONS_PID=$(cat "$PID_FILE")
    echo " Sending SIGTERM to admissions (PID: $ADMISSIONS_PID)..."
    kill -SIGTERM "$ADMISSIONS_PID" 2>/dev/null

    # wait a moment for graceful shutdown
    sleep 2

    # force kill if still running
    if kill -0 "$ADMISSIONS_PID" 2>/dev/null; then
        echo " Force killing admissions (PID: $ADMISSIONS_PID)..."
        kill -SIGKILL "$ADMISSIONS_PID" 2>/dev/null
    fi

    rm -f "$PID_FILE"
else
    echo " Warning: no PID file found. Admissions may not be running."
fi

# ---- also kill any patient_simulator processes still running ----
echo " Killing any remaining patient_simulator processes..."
pkill -f "patient_simulator" 2>/dev/null || true

# ---- close the triage input pipe ----
if [ -f "$PIPE_FILE" ]; then
    TRIAGE_PIPE=$(cat "$PIPE_FILE")
    rm -f "$TRIAGE_PIPE"
    rm -f "$PIPE_FILE"
fi

# ---- clean up shared memory ----
echo " Cleaning up shared memory..."
ipcrm -M 0xBEDF00D 2>/dev/null || true

# ---- remove named fifo ----
echo " Removing named FIFO..."
rm -f /tmp/discharge_fifo

# ---- remove posix semaphores ----
echo " Removing POSIX semaphores..."
rm -f /dev/shm/sem.sem_icu_limit      2>/dev/null || true
rm -f /dev/shm/sem.sem_isolation_limit 2>/dev/null || true
rm -f /dev/shm/sem.sem_queue_slots    2>/dev/null || true

# ---- print final summary from logs ----
echo ""
echo "=============================================="
echo " FINAL WARD STATUS SUMMARY"
echo "=============================================="

if [ -f logs/memory_log.txt ]; then
    # count total admissions from log
    TOTAL_ADMITTED=$(grep -c "^.*ADMIT" logs/memory_log.txt 2>/dev/null || echo "0")
    TOTAL_FREED=$(grep -c "^.*FREE" logs/memory_log.txt 2>/dev/null || echo "0")
    echo " Total patients admitted : $TOTAL_ADMITTED"
    echo " Total patients freed    : $TOTAL_FREED"
    echo " Still in ward           : $((TOTAL_ADMITTED - TOTAL_FREED))"
else
    echo " (no memory log found)"
fi

echo ""
echo " Log files:"
echo "   logs/schedule_log.txt"
echo "   logs/memory_log.txt"
echo "=============================================="
echo " Hospital shutdown complete."
echo "=============================================="
