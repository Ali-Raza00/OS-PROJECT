

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <errno.h>
#include "../include/common.h"

int main(int argc, char *argv[]) {
    /* check arguments: patient_id, priority, bed_id, care_units */
    if (argc < 5) {
        fprintf(stderr, "usage: %s <patient_id> <priority> <bed_id> <care_units>\n",
                argv[0]);
        exit(1);
    }

    int patient_id = atoi(argv[1]);
    int priority   = atoi(argv[2]);
    int bed_id     = atoi(argv[3]);
    int care_units = atoi(argv[4]);

    /* seed random with patient_id so each process gets different sleep time */
    srand((unsigned int)(time(NULL) ^ patient_id));

    /* determine treatment time based on bed type (care units) */
    int treatment_time;
    if (care_units == 3) {
        /* icu patient: 5-15 seconds */
        treatment_time = 5 + rand() % 11;
    } else if (care_units == 2) {
        /* isolation patient: 3-10 seconds */
        treatment_time = 3 + rand() % 8;
    } else {
        /* general patient: 2-8 seconds */
        treatment_time = 2 + rand() % 7;
    }

    /* print arrival message */
    printf("[Patient %d] ARRIVED  | priority=%d | bed=%d | care_units=%d | treatment=%ds\n",
           patient_id, priority, bed_id, care_units, treatment_time);
    fflush(stdout);

    /* print treatment start */
    printf("[Patient %d] TREATING | sleeping for %d seconds...\n",
           patient_id, treatment_time);
    fflush(stdout);

    /* simulate treatment by sleeping */
    sleep(treatment_time);

    /* print discharge message */
    printf("[Patient %d] DISCHARGED | bed %d now free\n", patient_id, bed_id);
    fflush(stdout);

    /* notify admissions via named fifo */
    int fd = open(DISCHARGE_FIFO, O_WRONLY);
    if (fd == -1) {
        /* fifo might not be open yet, retry once */
        sleep(1);
        fd = open(DISCHARGE_FIFO, O_WRONLY);
    }

    if (fd != -1) {
        /* write patient_id and bed_id separated by space, newline terminated */
        char msg[32];
        int len = snprintf(msg, sizeof(msg), "%d %d\n", patient_id, bed_id);
        write(fd, msg, len);
        close(fd);
    } else {
        fprintf(stderr, "[Patient %d] Warning: could not open discharge fifo\n",
                patient_id);
    }

    return 0;
}
