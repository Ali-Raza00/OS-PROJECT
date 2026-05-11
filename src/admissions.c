

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <sys/wait.h>
#include <sys/types.h>
#include <fcntl.h>
#include <pthread.h>
#include <semaphore.h>
#include <errno.h>

#include "../include/common.h"
#include "../include/scheduler.h"
#include "../include/bed_allocator.h"
#include "../include/ipc_utils.h"

/* ============================================================
 *  GLOBAL STATE
 * ============================================================ */

/* shared memory */
static int        g_shmid   = -1;
static WardState *g_ward    = NULL;

/* semaphores */
static sem_t *g_sem_icu       = NULL;
static sem_t *g_sem_isolation = NULL;
static sem_t *g_sem_queue     = NULL;  /* bounded queue — producer/consumer */

/* priority queue for waiting patients */
static PriorityQueue g_queue;
static pthread_mutex_t g_queue_mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t  g_queue_cond  = PTHREAD_COND_INITIALIZER;

/* bed bitmap mutex and condition variable */
static pthread_mutex_t g_bed_mutex   = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t  g_bed_freed   = PTHREAD_COND_INITIALIZER;

/* keeps track of active patient processes */
static volatile int g_active_patients = 0;
static pthread_mutex_t g_patient_count_mutex = PTHREAD_MUTEX_INITIALIZER;

/* flag to signal threads to stop */
static volatile int g_running = 1;

/* scheduling log entries */
static SchedEntry g_sched_entries[MAX_QUEUE];
static int        g_sched_count = 0;
static pthread_mutex_t g_sched_mutex = PTHREAD_MUTEX_INITIALIZER;

/* patient id counter */
static int g_next_patient_id = 1;
static pthread_mutex_t g_pid_mutex = PTHREAD_MUTEX_INITIALIZER;

/* discharge notification: bed ids to free (read from fifo by nurse threads) */
static int g_discharge_patient = -1;
static int g_discharge_bed     = -1;
static pthread_mutex_t g_discharge_mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t  g_discharge_cond  = PTHREAD_COND_INITIALIZER;

/* path to patient_simulator binary */
static char g_simulator_path[256];

/* logger declarations */
void log_to_file(const char *filepath, const char *format, ...);
void log_info(const char *format, ...);

/* ============================================================
 *  SIGCHLD HANDLER — automatically reap zombie processes
 * ============================================================ */

static void sigchld_handler(int sig) {
    (void)sig;
    int status;
    pid_t pid;
    /* reap all terminated children without blocking */
    while ((pid = waitpid(-1, &status, WNOHANG)) > 0) {
        /* decrement active patient count */
        pthread_mutex_lock(&g_patient_count_mutex);
        if (g_active_patients > 0) g_active_patients--;
        pthread_mutex_unlock(&g_patient_count_mutex);
    }
}

/* ============================================================
 *  SIGTERM HANDLER — graceful shutdown
 * ============================================================ */

static void sigterm_handler(int sig) {
    (void)sig;
    g_running = 0;
    /* wake up any blocked threads */
    pthread_cond_broadcast(&g_queue_cond);
    pthread_cond_broadcast(&g_bed_freed);
    pthread_cond_broadcast(&g_discharge_cond);
}

/* ============================================================
 *  HELPER — determine care units from priority
 * ============================================================ */

static int priority_to_care_units(int priority) {
    if (priority <= 2) return 3;        /* icu: 3 units */
    if (priority == 3) return 2;        /* isolation: 2 units */
    return 1;                           /* general: 1 unit */
}

static const char *priority_to_bed_type(int priority) {
    if (priority <= 2) return BED_ICU;
    if (priority == 3) return BED_ISOLATION;
    return BED_GENERAL;
}

/* ============================================================
 *  SPAWN PATIENT SIMULATOR PROCESS
 * ============================================================ */

static void spawn_patient(PatientRecord *rec) {
    char pid_str[16], pri_str[16], bed_str[16], cu_str[16];
    snprintf(pid_str, sizeof(pid_str), "%d", rec->patient_id);
    snprintf(pri_str, sizeof(pri_str), "%d", rec->priority);
    snprintf(bed_str, sizeof(bed_str), "%d", rec->assigned_bed);
    snprintf(cu_str,  sizeof(cu_str),  "%d", rec->care_units);

    pid_t pid = fork();

    if (pid == -1) {
        perror("spawn_patient: fork failed");
        return;
    }

    if (pid == 0) {
        /* child process: replace with patient_simulator */
        char *args[] = {
            g_simulator_path,
            pid_str, pri_str, bed_str, cu_str,
            NULL
        };
        execv(g_simulator_path, args);
        /* if execv returns, something went wrong */
        perror("spawn_patient: execv failed");
        exit(1);
    }

    /* parent: increment active count */
    pthread_mutex_lock(&g_patient_count_mutex);
    g_active_patients++;
    pthread_mutex_unlock(&g_patient_count_mutex);

    log_info("Spawned patient process pid=%d for patient_id=%d", pid, rec->patient_id);
}

/* ============================================================
 *  THREAD 1: RECEPTIONIST — reads from stdin pipe and enqueues patients
 * ============================================================ */

void *receptionist_thread(void *arg) {
    (void)arg;
    log_info("Receptionist thread started — reading from stdin pipe");

    char line[256];

    while (g_running) {
        /* read a patient record line: "name age severity" */
        if (fgets(line, sizeof(line), stdin) == NULL) {
            /* stdin closed or error — no more patients from pipe */
            sleep(1);
            continue;
        }

        /* strip newline */
        line[strcspn(line, "\n")] = '\0';
        if (strlen(line) == 0) continue;

        /* parse the line */
        char name[64];
        int  age, severity;
        if (sscanf(line, "%63s %d %d", name, &age, &severity) != 3) {
            log_info("Receptionist: bad line format: '%s'", line);
            continue;
        }

        /* generate patient record */
        PatientRecord rec;
        memset(&rec, 0, sizeof(rec));

        pthread_mutex_lock(&g_pid_mutex);
        rec.patient_id = g_next_patient_id++;
        pthread_mutex_unlock(&g_pid_mutex);

        strncpy(rec.name, name, 63);
        rec.age          = age;
        rec.severity     = severity;
        rec.arrival_time = time(NULL);
        rec.assigned_bed = -1;

        /* compute triage priority from severity (1-10 → 1-5) */
        if      (severity >= 9) rec.priority = PRIORITY_CRITICAL;
        else if (severity >= 7) rec.priority = PRIORITY_URGENT;
        else if (severity >= 5) rec.priority = PRIORITY_MODERATE;
        else if (severity >= 3) rec.priority = PRIORITY_MINOR;
        else                    rec.priority = PRIORITY_LOW;

        rec.care_units = priority_to_care_units(rec.priority);

        log_info("Receptionist: new patient %d | %s | age=%d | severity=%d | priority=%d | type=%s",
                 rec.patient_id, rec.name, rec.age, rec.severity,
                 rec.priority, priority_to_bed_type(rec.priority));

        /* wait for a queue slot (bounded producer-consumer semaphore) */
        sem_wait(g_sem_queue);

        /* insert into priority queue */
        pthread_mutex_lock(&g_queue_mutex);
        queue_insert(&g_queue, &rec);
        pthread_cond_signal(&g_queue_cond);  /* wake scheduler */
        pthread_mutex_unlock(&g_queue_mutex);

        /* add scheduling entry for simulation */
        pthread_mutex_lock(&g_sched_mutex);
        if (g_sched_count < MAX_QUEUE) {
            SchedEntry *se = &g_sched_entries[g_sched_count++];
            se->patient_id    = rec.patient_id;
            se->priority      = rec.priority;
            se->arrival_order = g_sched_count;
            se->burst_time    = rec.care_units * 3;  /* approximate burst */
        }
        pthread_mutex_unlock(&g_sched_mutex);
    }

    log_info("Receptionist thread exiting");
    return NULL;
}

/* ============================================================
 *  THREAD 2: SCHEDULER — dequeues patients and assigns beds
 * ============================================================ */

void *scheduler_thread(void *arg) {
    (void)arg;
    log_info("Scheduler thread started");

    while (g_running) {
        PatientRecord rec;

        /* wait for a patient to appear in the queue */
        pthread_mutex_lock(&g_queue_mutex);
        while (queue_is_empty(&g_queue) && g_running) {
            pthread_cond_wait(&g_queue_cond, &g_queue_mutex);
        }
        if (!g_running) {
            pthread_mutex_unlock(&g_queue_mutex);
            break;
        }

        queue_remove(&g_queue, &rec);
        pthread_mutex_unlock(&g_queue_mutex);

        /* release one queue slot for receptionist */
        sem_post(g_sem_queue);

        /* acquire the right bed-type semaphore */
        if (rec.priority <= 2) {
            /* icu patient — check icu semaphore */
            log_info("Scheduler: patient %d needs ICU — acquiring ICU semaphore",
                     rec.patient_id);
            sem_wait(g_sem_icu);
        } else if (rec.priority == 3) {
            /* isolation patient */
            log_info("Scheduler: patient %d needs ISOLATION — acquiring ISOLATION semaphore",
                     rec.patient_id);
            sem_wait(g_sem_isolation);
        }

        /* try to allocate a bed */
        pthread_mutex_lock(&g_bed_mutex);

        int partition_id = -1;
        while (partition_id == -1 && g_running) {
            partition_id = allocate_bed(g_ward, &rec);
            if (partition_id == -1) {
                /* no bed right now — wait for a bed to be freed */
                log_info("Scheduler: no bed for patient %d — waiting...",
                         rec.patient_id);
                pthread_cond_wait(&g_bed_freed, &g_bed_mutex);
            }
        }

        if (partition_id != -1) {
            rec.assigned_bed = partition_id;

            /* run paging simulation for this patient */
            simulate_paging(g_ward, rec.patient_id, rec.care_units);

            pthread_mutex_unlock(&g_bed_mutex);

            /* spawn the patient simulator child process */
            spawn_patient(&rec);

            log_to_file(MEMORY_LOG, "ADMIT patient=%d priority=%d bed=%d care_units=%d",
                        rec.patient_id, rec.priority, partition_id, rec.care_units);
        } else {
            pthread_mutex_unlock(&g_bed_mutex);
            /* return semaphore since we didn't actually admit */
            if (rec.priority <= 2)      sem_post(g_sem_icu);
            else if (rec.priority == 3) sem_post(g_sem_isolation);
        }
    }

    log_info("Scheduler thread exiting");
    return NULL;
}

/* ============================================================
 *  THREAD 3-5: NURSE THREADS — monitor discharge FIFO and free beds
 *  Three nurse threads, one per bed type (ICU, Isolation, General)
 * ============================================================ */

typedef struct {
    int  nurse_id;
    char bed_type[16];  /* which bed type this nurse monitors */
} NurseArg;

void *nurse_thread(void *arg) {
    NurseArg *na = (NurseArg *)arg;
    log_info("Nurse %d started — monitoring %s beds", na->nurse_id, na->bed_type);

    while (g_running) {
        /* wait for a discharge notification */
        pthread_mutex_lock(&g_discharge_mutex);
        while (g_discharge_patient == -1 && g_running) {
            pthread_cond_wait(&g_discharge_cond, &g_discharge_mutex);
        }
        if (!g_running) {
            pthread_mutex_unlock(&g_discharge_mutex);
            break;
        }

        int pid = g_discharge_patient;
        int bid = g_discharge_bed;

        /* check if this discharge belongs to our bed type */
        if (bid >= 0 && bid < g_ward->num_partitions) {
            if (strcmp(g_ward->partitions[bid].bed_type, na->bed_type) != 0) {
                /* not our bed type — let another nurse handle it */
                pthread_mutex_unlock(&g_discharge_mutex);
                continue;
            }
        }

        /* consume the discharge notification */
        g_discharge_patient = -1;
        g_discharge_bed     = -1;
        pthread_mutex_unlock(&g_discharge_mutex);

        log_info("Nurse %d (%s): processing discharge of patient %d from bed %d",
                 na->nurse_id, na->bed_type, pid, bid);

        /* free the bed and coalesce */
        pthread_mutex_lock(&g_bed_mutex);
        free_bed(g_ward, bid);

        /* release bed-type semaphore */
        if (strcmp(na->bed_type, BED_ICU) == 0) {
            sem_post(g_sem_icu);
        } else if (strcmp(na->bed_type, BED_ISOLATION) == 0) {
            sem_post(g_sem_isolation);
        }

        /* signal waiting scheduler that a bed is free */
        pthread_cond_broadcast(&g_bed_freed);
        pthread_mutex_unlock(&g_bed_mutex);

        log_info("Nurse %d: bed freed and coalesced — signaled scheduler", na->nurse_id);
    }

    log_info("Nurse %d exiting", na->nurse_id);
    free(na);
    return NULL;
}

/* ============================================================
 *  DISCHARGE FIFO READER — reads FIFO and signals nurse threads
 * ============================================================ */

void *fifo_reader_thread(void *arg) {
    (void)arg;
    log_info("FIFO reader thread started — reading from %s", DISCHARGE_FIFO);

    /* open fifo for reading (blocks until writer connects) */
    int fd = open(DISCHARGE_FIFO, O_RDONLY);
    if (fd == -1) {
        perror("fifo_reader: open failed");
        return NULL;
    }

    char buf[64];
    while (g_running) {
        /* read one discharge message */
        ssize_t n = read(fd, buf, sizeof(buf) - 1);
        if (n <= 0) {
            if (n == 0) {
                /* end of file — reopen fifo */
                close(fd);
                sleep(1);
                fd = open(DISCHARGE_FIFO, O_RDONLY);
                if (fd == -1) break;
                continue;
            }
            if (errno == EINTR) continue;
            break;
        }
        buf[n] = '\0';

        /* parse "patient_id bed_id" */
        int p_id, b_id;
        if (sscanf(buf, "%d %d", &p_id, &b_id) == 2) {
            log_info("FIFO: discharge notification — patient=%d bed=%d", p_id, b_id);

            /* store discharge info and signal nurse threads */
            pthread_mutex_lock(&g_discharge_mutex);
            g_discharge_patient = p_id;
            g_discharge_bed     = b_id;
            pthread_cond_broadcast(&g_discharge_cond);
            pthread_mutex_unlock(&g_discharge_mutex);
        }
    }

    close(fd);
    log_info("FIFO reader thread exiting");
    return NULL;
}

/* ============================================================
 *  CLEANUP — release all IPC resources
 * ============================================================ */

static void cleanup(void) {
    log_info("Admissions: cleaning up IPC resources...");

    /* detach and remove shared memory */
    if (g_ward) {
        shm_detach(g_ward);
        g_ward = NULL;
    }
    if (g_shmid != -1) {
        shm_remove(g_shmid);
        g_shmid = -1;
    }

    /* remove named fifo */
    unlink(DISCHARGE_FIFO);

    /* clean up semaphores */
    if (g_sem_icu)       sem_cleanup(SEM_ICU,       g_sem_icu);
    if (g_sem_isolation) sem_cleanup(SEM_ISOLATION,  g_sem_isolation);
    if (g_sem_queue)     sem_cleanup(SEM_QUEUE,       g_sem_queue);

    log_info("Cleanup complete.");
}

/* ============================================================
 *  MAIN
 * ============================================================ */

int main(int argc, char *argv[]) {
    /* find path to patient_simulator binary (same dir as admissions) */
    strncpy(g_simulator_path, "./patient_simulator", sizeof(g_simulator_path) - 1);

    /* check for strategy flag */
    int strategy = STRATEGY_BEST;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--strategy") == 0 && i + 1 < argc) {
            if (strcmp(argv[i+1], "first") == 0)  strategy = STRATEGY_FIRST;
            else if (strcmp(argv[i+1], "worst") == 0) strategy = STRATEGY_WORST;
            else strategy = STRATEGY_BEST;
        }
    }

    printf("==============================================\n");
    printf("  Hospital Patient Triage & Bed Allocator\n");
    printf("  Group 07 | Ali Raza (24F-0616) | Khizer (24F-0696)\n");
    printf("==============================================\n");
    printf("  Ward: %d ICU beds | %d Isolation | %d General\n",
           ICU_BEDS, ISOLATION_BEDS, GENERAL_BEDS);
    printf("  Total care units: %d\n", WARD_SIZE);
    printf("  Strategy: %s\n",
           strategy == STRATEGY_BEST  ? "Best-Fit"  :
           strategy == STRATEGY_FIRST ? "First-Fit" : "Worst-Fit");
    printf("==============================================\n\n");
    fflush(stdout);

    /* ensure log directory exists */
    system("mkdir -p logs");

    /* set up signal handlers */
    signal(SIGCHLD, sigchld_handler);
    signal(SIGTERM, sigterm_handler);
    signal(SIGINT,  sigterm_handler);

    /* create shared memory and initialize ward */
    g_shmid = shm_create(sizeof(WardState));
    if (g_shmid == -1) {
        fprintf(stderr, "admissions: failed to create shared memory\n");
        exit(1);
    }
    g_ward = shm_attach(g_shmid);
    if (g_ward == NULL) {
        fprintf(stderr, "admissions: failed to attach shared memory\n");
        exit(1);
    }
    g_ward->strategy = strategy;
    ward_init(g_ward);

    /* create named fifo for discharge notifications */
    fifo_create(DISCHARGE_FIFO);

    /* open semaphores */
    sem_unlink(SEM_ICU);
    sem_unlink(SEM_ISOLATION);
    sem_unlink(SEM_QUEUE);

    g_sem_icu       = sem_open_create(SEM_ICU,       ICU_BEDS);
    g_sem_isolation = sem_open_create(SEM_ISOLATION,  ISOLATION_BEDS);
    g_sem_queue     = sem_open_create(SEM_QUEUE,       MAX_QUEUE);

    if (!g_sem_icu || !g_sem_isolation || !g_sem_queue) {
        fprintf(stderr, "admissions: semaphore creation failed\n");
        cleanup();
        exit(1);
    }

    /* initialize patient queue */
    queue_init(&g_queue);

    /* ---- start threads ---- */

    pthread_t t_receptionist, t_scheduler, t_fifo;

    /* receptionist thread: reads patient data from stdin (pipe) */
    pthread_create(&t_receptionist, NULL, receptionist_thread, NULL);

    /* scheduler thread: assigns beds and spawns patient processes */
    pthread_create(&t_scheduler, NULL, scheduler_thread, NULL);

    /* fifo reader thread: reads discharge notifications */
    pthread_create(&t_fifo, NULL, fifo_reader_thread, NULL);

    /* nurse threads: one per bed type */
    pthread_t t_nurses[3];
    const char *nurse_types[] = { BED_ICU, BED_ISOLATION, BED_GENERAL };
    for (int i = 0; i < 3; i++) {
        NurseArg *na = (NurseArg *)malloc(sizeof(NurseArg));
        na->nurse_id = i + 1;
        strncpy(na->bed_type, nurse_types[i], 15);
        pthread_create(&t_nurses[i], NULL, nurse_thread, na);
    }

    log_info("All threads started. Admissions manager running.");
    log_info("Send patient data via pipe: name age severity");

    /* wait for all threads (they run until g_running = 0) */
    pthread_join(t_receptionist, NULL);
    pthread_join(t_scheduler,    NULL);
    pthread_join(t_fifo,         NULL);
    for (int i = 0; i < 3; i++) {
        pthread_join(t_nurses[i], NULL);
    }

    /* wait for any remaining child processes */
    log_info("Waiting for patient processes to finish...");
    while (wait(NULL) > 0);  /* reap remaining children */

    /* run scheduling simulations on collected entries */
    if (g_sched_count > 0) {
        log_info("Running scheduling simulations on %d patients...", g_sched_count);

        /* make a copy for each algorithm (each sorts differently) */
        SchedEntry fcfs_entries[MAX_QUEUE];
        SchedEntry pri_entries[MAX_QUEUE];
        memcpy(fcfs_entries, g_sched_entries, g_sched_count * sizeof(SchedEntry));
        memcpy(pri_entries,  g_sched_entries, g_sched_count * sizeof(SchedEntry));

        simulate_fcfs(fcfs_entries, g_sched_count);
        compute_and_log_metrics(fcfs_entries, g_sched_count, "FCFS");

        simulate_priority(pri_entries, g_sched_count);
        compute_and_log_metrics(pri_entries, g_sched_count, "Priority Scheduling");
    }

    /* print final ward status */
    printf("\n=== FINAL WARD STATUS ===\n");
    pthread_mutex_lock(&g_bed_mutex);
    print_ward_map(g_ward);
    report_fragmentation(g_ward);
    pthread_mutex_unlock(&g_bed_mutex);

    /* cleanup all ipc resources */
    cleanup();

    printf("\nHospital system shut down. Total patients served: %d\n",
           g_next_patient_id - 1);
    return 0;
}
