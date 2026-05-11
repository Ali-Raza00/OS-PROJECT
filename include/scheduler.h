

#ifndef SCHEDULER_H
#define SCHEDULER_H

#include "common.h"

/* ---- priority queue node ---- */
typedef struct QueueNode {
    PatientRecord       record;
    struct QueueNode   *next;
} QueueNode;

/* ---- priority queue (sorted linked list, lowest number = highest priority) ---- */
typedef struct {
    QueueNode  *head;
    int         count;
} PriorityQueue;

/* queue operations */
void  queue_init(PriorityQueue *q);
void  queue_insert(PriorityQueue *q, PatientRecord *rec);
int   queue_remove(PriorityQueue *q, PatientRecord *out);  /* returns 0 on success */
int   queue_is_empty(PriorityQueue *q);

/* scheduling simulations */
void  simulate_fcfs(SchedEntry *entries, int count);
void  simulate_priority(SchedEntry *entries, int count);
void  compute_and_log_metrics(SchedEntry *entries, int count, const char *algo_name);

#endif /* SCHEDULER_H */
