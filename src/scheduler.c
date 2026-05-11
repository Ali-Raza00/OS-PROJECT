

#include "../include/scheduler.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void log_to_file(const char *filepath, const char *format, ...);
void log_info(const char *format, ...);

/* ============================================================
 *  PRIORITY QUEUE (sorted linked list)
 *  head = highest priority patient (lowest priority number)
 * ============================================================ */

/* initialize an empty queue */
void queue_init(PriorityQueue *q) {
    q->head  = NULL;
    q->count = 0;
}

/* insert a patient record in priority order (1 = highest priority) */
void queue_insert(PriorityQueue *q, PatientRecord *rec) {
    /* allocate a new node */
    QueueNode *node = (QueueNode *)malloc(sizeof(QueueNode));
    if (node == NULL) {
        perror("queue_insert: malloc failed");
        return;
    }
    node->record = *rec;
    node->next   = NULL;

    /* insert at head if queue is empty or new patient has higher priority */
    if (q->head == NULL || rec->priority < q->head->record.priority) {
        node->next = q->head;
        q->head    = node;
        q->count++;
        log_info("Queue: inserted patient %d (priority %d) at HEAD — queue size=%d",
                 rec->patient_id, rec->priority, q->count);
        return;
    }

    /* find the right position */
    QueueNode *cur = q->head;
    while (cur->next != NULL &&
           cur->next->record.priority <= rec->priority) {
        cur = cur->next;
    }

    /* insert after cur */
    node->next = cur->next;
    cur->next  = node;
    q->count++;

    log_info("Queue: inserted patient %d (priority %d) — queue size=%d",
             rec->patient_id, rec->priority, q->count);
}

/* remove the highest-priority patient from the queue */
int queue_remove(PriorityQueue *q, PatientRecord *out) {
    if (q->head == NULL) {
        return -1;  /* queue is empty */
    }

    QueueNode *top = q->head;
    *out  = top->record;
    q->head = top->next;
    free(top);
    q->count--;

    log_info("Queue: removed patient %d (priority %d) — queue size=%d",
             out->patient_id, out->priority, q->count);
    return 0;
}

/* check if queue is empty */
int queue_is_empty(PriorityQueue *q) {
    return (q->head == NULL);
}

/* ============================================================
 *  SCHEDULING SIMULATION HELPER — sort entries
 * ============================================================ */

/* simple insertion sort by arrival order (for fcfs) */
static void sort_by_arrival(SchedEntry *entries, int count) {
    for (int i = 1; i < count; i++) {
        SchedEntry key = entries[i];
        int j = i - 1;
        while (j >= 0 && entries[j].arrival_order > key.arrival_order) {
            entries[j + 1] = entries[j];
            j--;
        }
        entries[j + 1] = key;
    }
}

/* simple insertion sort by priority (for priority scheduling) */
static void sort_by_priority(SchedEntry *entries, int count) {
    for (int i = 1; i < count; i++) {
        SchedEntry key = entries[i];
        int j = i - 1;
        while (j >= 0 && entries[j].priority > key.priority) {
            entries[j + 1] = entries[j];
            j--;
        }
        entries[j + 1] = key;
    }
}

/* ============================================================
 *  FCFS SIMULATION
 * ============================================================ */

/* simulate first-come first-served scheduling */
void simulate_fcfs(SchedEntry *entries, int count) {
    if (count == 0) return;

    /* sort by arrival order */
    sort_by_arrival(entries, count);

    int current_time = 0;

    for (int i = 0; i < count; i++) {
        entries[i].start_time      = current_time;
        entries[i].wait_time       = current_time - entries[i].arrival_order;
        if (entries[i].wait_time < 0) entries[i].wait_time = 0;
        entries[i].finish_time     = current_time + entries[i].burst_time;
        entries[i].turnaround_time = entries[i].finish_time - entries[i].arrival_order;
        current_time               = entries[i].finish_time;
    }

    log_info("FCFS simulation complete for %d patients", count);
}

/* ============================================================
 *  PRIORITY SCHEDULING SIMULATION
 * ============================================================ */

/* simulate non-preemptive priority scheduling (triage level = priority) */
void simulate_priority(SchedEntry *entries, int count) {
    if (count == 0) return;

    /* sort by priority (1 = critical gets cpu first) */
    sort_by_priority(entries, count);

    int current_time = 0;

    for (int i = 0; i < count; i++) {
        entries[i].start_time      = current_time;
        entries[i].wait_time       = current_time;  /* arrived at time 0 conceptually */
        entries[i].finish_time     = current_time + entries[i].burst_time;
        entries[i].turnaround_time = entries[i].finish_time;
        current_time               = entries[i].finish_time;
    }

    log_info("Priority scheduling simulation complete for %d patients", count);
}

/* ============================================================
 *  METRICS + GANTT LOG
 * ============================================================ */

/* compute averages and write a gantt-style log */
void compute_and_log_metrics(SchedEntry *entries, int count, const char *algo_name) {
    if (count == 0) return;

    FILE *fp = fopen(SCHEDULE_LOG, "a");
    if (fp == NULL) {
        perror("compute_and_log_metrics: fopen failed");
        return;
    }

    fprintf(fp, "\n========================================\n");
    fprintf(fp, " Algorithm : %s\n", algo_name);
    fprintf(fp, " Patients  : %d\n", count);
    fprintf(fp, "========================================\n");

    /* gantt chart header */
    fprintf(fp, "%-5s %-15s %-8s %-8s %-6s %-8s %-12s\n",
            "PID", "Name", "Priority", "Burst", "Start", "Finish", "Turnaround");
    fprintf(fp, "---------------------------------------------------------------\n");

    float total_wait = 0;
    float total_tat  = 0;

    /* print gantt-style row for each patient */
    for (int i = 0; i < count; i++) {
        fprintf(fp, "%-5d %-15s %-8d %-8d %-6d %-8d %-12d\n",
                entries[i].patient_id,
                "Patient",
                entries[i].priority,
                entries[i].burst_time,
                entries[i].start_time,
                entries[i].finish_time,
                entries[i].turnaround_time);

        total_wait += entries[i].wait_time;
        total_tat  += entries[i].turnaround_time;
    }

    fprintf(fp, "---------------------------------------------------------------\n");
    fprintf(fp, " Avg Waiting Time    : %.2f s\n", total_wait / count);
    fprintf(fp, " Avg Turnaround Time : %.2f s\n", total_tat  / count);
    fprintf(fp, "========================================\n\n");

    fclose(fp);

    /* also print to stdout */
    printf("\n--- Scheduling: %s ---\n", algo_name);
    printf("Avg Waiting Time    : %.2f s\n", total_wait / count);
    printf("Avg Turnaround Time : %.2f s\n", total_tat  / count);
    printf("(Details written to %s)\n\n", SCHEDULE_LOG);
    fflush(stdout);
}
