
#ifndef COMMON_H
#define COMMON_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <errno.h>

/* ---- ward capacity ---- */
#define MAX_BEDS         20
#define ICU_BEDS          4
#define ISOLATION_BEDS    4
#define GENERAL_BEDS     12

/* ---- total care units in the ward memory model ---- */
/* icu=3 units each, isolation=2 each, general=1 each */
#define TOTAL_CARE_UNITS  (ICU_BEDS*3 + ISOLATION_BEDS*2 + GENERAL_BEDS*1)  /* 32 */

/* ---- page size for paging simulation ---- */
#define PAGE_SIZE 2

/* ---- maximum patients that can wait in the queue ---- */
#define MAX_QUEUE 50

/* ---- named ipc paths ---- */
#define DISCHARGE_FIFO   "/tmp/discharge_fifo"
#define SHM_NAME         "/hospital_shm"
#define SEM_ICU          "/sem_icu_limit"
#define SEM_ISOLATION    "/sem_isolation_limit"
#define SEM_QUEUE        "/sem_queue_slots"

/* ---- shared memory key for sysv shm ---- */
#define SHM_KEY          0xBEDF00D

/* ---- log file paths ---- */
#define SCHEDULE_LOG     "logs/schedule_log.txt"
#define MEMORY_LOG       "logs/memory_log.txt"

/* ---- triage priority levels ---- */
#define PRIORITY_CRITICAL    1
#define PRIORITY_URGENT      2
#define PRIORITY_MODERATE    3
#define PRIORITY_MINOR       4
#define PRIORITY_LOW         5

/* ---- bed type strings ---- */
#define BED_ICU        "ICU"
#define BED_ISOLATION  "ISOLATION"
#define BED_GENERAL    "GENERAL"

/* ---- strategy flags ---- */
#define STRATEGY_BEST   0
#define STRATEGY_FIRST  1
#define STRATEGY_WORST  2

/* ---- patient record passed via ipc ---- */
typedef struct {
    int    patient_id;
    char   name[64];
    int    age;
    int    severity;       /* raw severity 1-10 from triage */
    int    priority;       /* computed triage priority 1-5 */
    int    care_units;     /* memory units required */
    time_t arrival_time;
    int    assigned_bed;   /* bed partition id, -1 if not yet assigned */
    int    treatment_time; /* simulated treatment duration in seconds */
} PatientRecord;

/* ---- single bed partition in the ward memory model ---- */
typedef struct {
    int  partition_id;
    int  start_unit;       /* index in ward array */
    int  size;             /* number of care units */
    int  is_free;          /* 1 = free, 0 = occupied */
    int  patient_id;       /* -1 if free */
    char bed_type[16];     /* "ICU", "GENERAL", "ISOLATION" */
} BedPartition;

/* ---- scheduling statistics for a patient ---- */
typedef struct {
    int    patient_id;
    int    priority;
    int    arrival_order;
    int    burst_time;     /* treatment time = burst time */
    int    wait_time;
    int    turnaround_time;
    int    start_time;
    int    finish_time;
} SchedEntry;

#endif /* COMMON_H */
