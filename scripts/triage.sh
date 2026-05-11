#!/bin/bash
# ============================================================
# Project : Hospital Patient Triage & Bed Allocator
# Script  : triage.sh
# Group   : Group 07
# Members : Ali Raza (24F-0616), Khizer (24F-0696)
# Date    : 2026-04-26
# Purpose : Compute triage priority and pipe patient data
#           to the admissions manager process.
# Usage   : ./triage.sh <name> <age> <severity 1-10>
# ============================================================

# ---- check that exactly 3 arguments are given ----
if [ "$#" -ne 3 ]; then
    echo "Usage: $0 <name> <age> <severity 1-10>"
    echo "Example: $0 Ahmed 35 8"
    exit 1
fi

NAME="$1"
AGE="$2"
SEVERITY="$3"

# ---- validate name: must not be empty ----
if [ -z "$NAME" ]; then
    echo "Error: patient name cannot be empty"
    exit 1
fi

# ---- validate age: must be a positive integer ----
if ! [[ "$AGE" =~ ^[0-9]+$ ]]; then
    echo "Error: age must be a positive integer (got: $AGE)"
    exit 1
fi

if [ "$AGE" -lt 1 ] || [ "$AGE" -gt 120 ]; then
    echo "Error: age must be between 1 and 120 (got: $AGE)"
    exit 1
fi

# ---- validate severity: must be 1-10 ----
if ! [[ "$SEVERITY" =~ ^[0-9]+$ ]]; then
    echo "Error: severity must be a number (got: $SEVERITY)"
    exit 1
fi

if [ "$SEVERITY" -lt 1 ] || [ "$SEVERITY" -gt 10 ]; then
    echo "Error: severity must be between 1 and 10 (got: $SEVERITY)"
    exit 1
fi

# ---- compute triage priority from severity ----
# severity 9-10 → priority 1 (critical, ICU)
# severity 7-8  → priority 2 (urgent, ICU)
# severity 5-6  → priority 3 (moderate, isolation)
# severity 3-4  → priority 4 (minor, general)
# severity 1-2  → priority 5 (low, general)

if [ "$SEVERITY" -ge 9 ]; then
    PRIORITY=1
    LABEL="CRITICAL (ICU)"
elif [ "$SEVERITY" -ge 7 ]; then
    PRIORITY=2
    LABEL="URGENT (ICU)"
elif [ "$SEVERITY" -ge 5 ]; then
    PRIORITY=3
    LABEL="MODERATE (Isolation)"
elif [ "$SEVERITY" -ge 3 ]; then
    PRIORITY=4
    LABEL="MINOR (General)"
else
    PRIORITY=5
    LABEL="LOW (General)"
fi

# ---- print triage summary ----
echo "============================================"
echo " TRIAGE ASSESSMENT"
echo "============================================"
echo " Name     : $NAME"
echo " Age      : $AGE"
echo " Severity : $SEVERITY / 10"
echo " Priority : $PRIORITY — $LABEL"
echo "============================================"

# ---- pipe patient data to admissions manager via stdin ----
# format: "name age severity"
# admissions reads from stdin (connected via pipe in start_hospital.sh)
echo "$NAME $AGE $SEVERITY"
