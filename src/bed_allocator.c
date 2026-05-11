

#include "../include/bed_allocator.h"
#include <stdio.h>
#include <string.h>
#include <time.h>

/* forward declare logger helper */
void log_to_file(const char *filepath, const char *format, ...);
void log_info(const char *format, ...);

/* ============================================================
 *  WARD INITIALIZATION
 * ============================================================ */

/* set up the ward with 3 initial partitions: icu, isolation, general */
void ward_init(WardState *ws) {
    memset(ws, 0, sizeof(WardState));

    /* mark entire ward array as free (-1 = free) */
    for (int i = 0; i < WARD_SIZE; i++) {
        ws->ward[i] = -1;
    }

    /* partition 0: icu zone — 4 beds x 3 units = 12 units */
    ws->partitions[0].partition_id = 0;
    ws->partitions[0].start_unit   = 0;
    ws->partitions[0].size         = ICU_BEDS * 3;   /* 12 */
    ws->partitions[0].is_free      = 1;
    ws->partitions[0].patient_id   = -1;
    strncpy(ws->partitions[0].bed_type, BED_ICU, 15);

    /* partition 1: isolation zone — 4 beds x 2 units = 8 units */
    ws->partitions[1].partition_id = 1;
    ws->partitions[1].start_unit   = 12;
    ws->partitions[1].size         = ISOLATION_BEDS * 2;  /* 8 */
    ws->partitions[1].is_free      = 1;
    ws->partitions[1].patient_id   = -1;
    strncpy(ws->partitions[1].bed_type, BED_ISOLATION, 15);

    /* partition 2: general zone — 12 beds x 1 unit = 12 units */
    ws->partitions[2].partition_id = 2;
    ws->partitions[2].start_unit   = 20;
    ws->partitions[2].size         = GENERAL_BEDS * 1;  /* 12 */
    ws->partitions[2].is_free      = 1;
    ws->partitions[2].patient_id   = -1;
    strncpy(ws->partitions[2].bed_type, BED_GENERAL, 15);

    ws->num_partitions = 3;
    ws->strategy = STRATEGY_BEST;  /* default */

    log_info("Ward initialized: %d care units total (%d ICU + %d ISO + %d GEN)",
             WARD_SIZE, ICU_BEDS*3, ISOLATION_BEDS*2, GENERAL_BEDS*1);
}

/* ============================================================
 *  STRATEGY SELECTION HELPERS
 * ============================================================ */

/* find best-fit: smallest free partition >= units_needed */
int find_best_fit(WardState *ws, int units_needed) {
    int best = -1;
    int best_size = WARD_SIZE + 1;  /* start with a large value */

    for (int i = 0; i < ws->num_partitions; i++) {
        if (ws->partitions[i].is_free &&
            ws->partitions[i].size >= units_needed) {
            /* check if this is a smaller fit than current best */
            if (ws->partitions[i].size < best_size) {
                best_size = ws->partitions[i].size;
                best = i;
            }
        }
    }
    return best;  /* -1 if no fit found */
}

/* find first-fit: first free partition >= units_needed */
int find_first_fit(WardState *ws, int units_needed) {
    for (int i = 0; i < ws->num_partitions; i++) {
        if (ws->partitions[i].is_free &&
            ws->partitions[i].size >= units_needed) {
            return i;
        }
    }
    return -1;
}

/* find worst-fit: largest free partition >= units_needed */
int find_worst_fit(WardState *ws, int units_needed) {
    int worst = -1;
    int worst_size = -1;

    for (int i = 0; i < ws->num_partitions; i++) {
        if (ws->partitions[i].is_free &&
            ws->partitions[i].size >= units_needed) {
            if (ws->partitions[i].size > worst_size) {
                worst_size = ws->partitions[i].size;
                worst = i;
            }
        }
    }
    return worst;
}

/* ============================================================
 *  ALLOCATE BED
 * ============================================================ */

/* allocate a bed for a patient using the selected strategy */
int allocate_bed(WardState *ws, PatientRecord *rec) {
    int units = rec->care_units;
    int idx   = -1;

    /* pick the right strategy */
    if (ws->strategy == STRATEGY_BEST) {
        idx = find_best_fit(ws, units);
        log_info("Using Best-Fit strategy for patient %d (needs %d units)",
                 rec->patient_id, units);
    } else if (ws->strategy == STRATEGY_FIRST) {
        idx = find_first_fit(ws, units);
        log_info("Using First-Fit strategy for patient %d (needs %d units)",
                 rec->patient_id, units);
    } else {
        idx = find_worst_fit(ws, units);
        log_info("Using Worst-Fit strategy for patient %d (needs %d units)",
                 rec->patient_id, units);
    }

    /* no suitable partition found */
    if (idx == -1) {
        log_info("No free partition for patient %d — will wait in queue",
                 rec->patient_id);
        return -1;
    }

    BedPartition *p = &ws->partitions[idx];

    /* if partition is larger than needed, split it */
    if (p->size > units && ws->num_partitions < MAX_BEDS) {
        /* create a new partition from the leftover space */
        int new_idx = ws->num_partitions;
        ws->partitions[new_idx].partition_id = new_idx;
        ws->partitions[new_idx].start_unit   = p->start_unit + units;
        ws->partitions[new_idx].size         = p->size - units;
        ws->partitions[new_idx].is_free      = 1;
        ws->partitions[new_idx].patient_id   = -1;
        strncpy(ws->partitions[new_idx].bed_type, p->bed_type, 15);
        ws->num_partitions++;

        /* shrink current partition to exact fit */
        p->size = units;
    }

    /* mark partition as occupied */
    p->is_free     = 0;
    p->patient_id  = rec->patient_id;

    /* mark ward array cells as occupied */
    for (int i = p->start_unit; i < p->start_unit + p->size; i++) {
        ws->ward[i] = rec->patient_id;
    }

    log_info("Bed allocated: partition %d | start=%d | size=%d | type=%s | patient=%d",
             idx, p->start_unit, p->size, p->bed_type, rec->patient_id);
    log_to_file(MEMORY_LOG,
                "ALLOC partition=%d patient=%d units=%d start=%d type=%s strategy=%d",
                idx, rec->patient_id, units, p->start_unit,
                p->bed_type, ws->strategy);

    /* run fragmentation report after allocation */
    report_fragmentation(ws);

    return idx;
}

/* ============================================================
 *  FREE BED
 * ============================================================ */

/* free a bed partition when patient is discharged */
void free_bed(WardState *ws, int partition_id) {
    if (partition_id < 0 || partition_id >= ws->num_partitions) {
        log_info("free_bed: invalid partition id %d", partition_id);
        return;
    }

    BedPartition *p = &ws->partitions[partition_id];

    /* mark ward array cells as free */
    for (int i = p->start_unit; i < p->start_unit + p->size; i++) {
        ws->ward[i] = -1;
    }

    int old_patient = p->patient_id;

    /* mark partition as free */
    p->is_free    = 1;
    p->patient_id = -1;

    log_info("Bed freed: partition %d | patient %d discharged", partition_id, old_patient);
    log_to_file(MEMORY_LOG,
                "FREE  partition=%d patient=%d units=%d start=%d",
                partition_id, old_patient, p->size, p->start_unit);

    /* print ward map before coalescing */
    printf("\n--- Ward map BEFORE coalescing ---\n");
    print_ward_map(ws);

    /* merge adjacent free partitions */
    coalesce_free(ws);

    /* print ward map after coalescing */
    printf("--- Ward map AFTER  coalescing ---\n");
    print_ward_map(ws);

    /* report fragmentation after freeing */
    report_fragmentation(ws);
}

/* ============================================================
 *  COALESCING
 * ============================================================ */

/* merge adjacent free partitions to reduce fragmentation */
void coalesce_free(WardState *ws) {
    int merged = 1;  /* keep looping until no more merges happen */

    while (merged) {
        merged = 0;

        for (int i = 0; i < ws->num_partitions; i++) {
            if (!ws->partitions[i].is_free) continue;  /* skip occupied */

            for (int j = 0; j < ws->num_partitions; j++) {
                if (i == j) continue;
                if (!ws->partitions[j].is_free) continue;

                BedPartition *a = &ws->partitions[i];
                BedPartition *b = &ws->partitions[j];

                /* check if b starts right where a ends (adjacent) */
                if (a->start_unit + a->size == b->start_unit &&
                    strcmp(a->bed_type, b->bed_type) == 0) {

                    /* merge b into a */
                    a->size += b->size;
                    log_info("Coalesce: merged partition %d into %d (new size=%d)",
                             j, i, a->size);
                    log_to_file(MEMORY_LOG,
                                "COALESCE merged partition %d into %d new_size=%d",
                                j, i, a->size);

                    /* remove partition j by shifting array */
                    for (int k = j; k < ws->num_partitions - 1; k++) {
                        ws->partitions[k] = ws->partitions[k + 1];
                        ws->partitions[k].partition_id = k;
                    }
                    ws->num_partitions--;
                    merged = 1;
                    break;
                }
            }
            if (merged) break;  /* restart outer loop after a merge */
        }
    }
}

/* ============================================================
 *  WARD MAP DISPLAY
 * ============================================================ */

/* print a visual map of the ward array */
void print_ward_map(WardState *ws) {
    printf("Ward map [%d units]: ", WARD_SIZE);
    for (int i = 0; i < WARD_SIZE; i++) {
        if (ws->ward[i] == -1) {
            printf("[ . ]");  /* free cell */
        } else {
            printf("[P%02d]", ws->ward[i]);  /* occupied by patient */
        }
    }
    printf("\n");

    /* also print partition table */
    printf("Partitions (%d total):\n", ws->num_partitions);
    for (int i = 0; i < ws->num_partitions; i++) {
        BedPartition *p = &ws->partitions[i];
        printf("  [%d] start=%-3d size=%-3d type=%-10s %s patient=%d\n",
               p->partition_id, p->start_unit, p->size, p->bed_type,
               p->is_free ? "FREE    " : "OCCUPIED",
               p->patient_id);
    }
    printf("\n");
    fflush(stdout);
}

/* ============================================================
 *  FRAGMENTATION REPORTING
 * ============================================================ */

/* compute and log external fragmentation statistics */
void report_fragmentation(WardState *ws) {
    int total_free   = 0;
    int largest_free = 0;

    /* count free units and find largest contiguous free block */
    for (int i = 0; i < ws->num_partitions; i++) {
        if (ws->partitions[i].is_free) {
            total_free += ws->partitions[i].size;
            if (ws->partitions[i].size > largest_free) {
                largest_free = ws->partitions[i].size;
            }
        }
    }

    /* external fragmentation formula: (1 - largest_free / total_free) * 100 */
    float frag_pct = 0.0f;
    if (total_free > 0) {
        frag_pct = (1.0f - (float)largest_free / (float)total_free) * 100.0f;
    }

    printf("  [MEM] Free=%d | Largest block=%d | Ext. fragmentation=%.1f%%\n",
           total_free, largest_free, frag_pct);
    fflush(stdout);

    log_to_file(MEMORY_LOG,
                "FRAG  total_free=%d largest_block=%d frag_pct=%.1f%%",
                total_free, largest_free, frag_pct);
}

/* ============================================================
 *  PAGING SIMULATION
 * ============================================================ */

/* simulate page table and report internal fragmentation */
void simulate_paging(WardState *ws, int patient_id, int care_units) {
    (void)ws;  /* suppress unused warning */

    /* calculate how many pages are needed (round up) */
    int pages_needed   = (care_units + PAGE_SIZE - 1) / PAGE_SIZE;
    int total_units    = pages_needed * PAGE_SIZE;
    int internal_waste = total_units - care_units;  /* wasted units inside last page */

    printf("  [PAGE] Patient %d | care_units=%d | page_size=%d | pages=%d | internal_waste=%d\n",
           patient_id, care_units, PAGE_SIZE, pages_needed, internal_waste);
    fflush(stdout);

    log_to_file(MEMORY_LOG,
                "PAGE  patient=%d care_units=%d pages=%d internal_waste=%d",
                patient_id, care_units, pages_needed, internal_waste);

    /* print a simple page table */
    printf("  Page table for patient %d:\n", patient_id);
    for (int pg = 0; pg < pages_needed; pg++) {
        int used = (pg == pages_needed - 1) ? (care_units % PAGE_SIZE) : PAGE_SIZE;
        if (used == 0) used = PAGE_SIZE;  /* last page exactly full */
        printf("    Page %d: %d/%d units used\n", pg, used, PAGE_SIZE);
    }
    fflush(stdout);
}
