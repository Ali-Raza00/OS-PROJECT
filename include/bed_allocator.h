
#ifndef BED_ALLOCATOR_H
#define BED_ALLOCATOR_H

#include "common.h"

/* ---- ward (contiguous care-unit array) ---- */
#define WARD_SIZE TOTAL_CARE_UNITS  /* 28 care units total */

/* ---- free list node ---- */
typedef struct FreeNode {
    int             start;
    int             size;
    struct FreeNode *next;
} FreeNode;

/* ---- ward state (kept in shared memory) ---- */
typedef struct {
    BedPartition partitions[MAX_BEDS];
    int          num_partitions;
    int          ward[WARD_SIZE];   /* -1 = free, >=0 = patient_id */
    int          strategy;          /* best/first/worst */
} WardState;

/* allocator functions */
void  ward_init(WardState *ws);
int   allocate_bed(WardState *ws, PatientRecord *rec);    /* returns partition_id or -1 */
void  free_bed(WardState *ws, int partition_id);
void  coalesce_free(WardState *ws);

/* reporting */
void  print_ward_map(WardState *ws);
void  report_fragmentation(WardState *ws);
void  simulate_paging(WardState *ws, int patient_id, int care_units);

/* internal helpers exposed for testing */
int   find_best_fit(WardState *ws, int units_needed);
int   find_first_fit(WardState *ws, int units_needed);
int   find_worst_fit(WardState *ws, int units_needed);

#endif /* BED_ALLOCATOR_H */
