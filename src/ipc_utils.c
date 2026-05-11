

#include "../include/ipc_utils.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ============================================================
 *  SHARED MEMORY (SysV shmget / shmat)
 * ============================================================ */

/* create a shared memory segment and return its id */
int shm_create(size_t size) {
    /* create a new shared memory segment */
    int shmid = shmget(SHM_KEY, size, IPC_CREAT | 0666);
    if (shmid == -1) {
        perror("shm_create: shmget failed");
        return -1;
    }
    return shmid;
}

/* attach to existing shared memory segment */
WardState *shm_attach(int shmid) {
    WardState *ws = (WardState *)shmat(shmid, NULL, 0);
    if (ws == (WardState *)-1) {
        perror("shm_attach: shmat failed");
        return NULL;
    }
    return ws;
}

/* detach shared memory segment */
void shm_detach(WardState *ws) {
    if (shmdt(ws) == -1) {
        perror("shm_detach: shmdt failed");
    }
}

/* remove shared memory segment from the system */
void shm_remove(int shmid) {
    if (shmctl(shmid, IPC_RMID, NULL) == -1) {
        perror("shm_remove: shmctl failed");
    }
}

/* ============================================================
 *  NAMED FIFO (mkfifo)
 * ============================================================ */

/* create the named fifo if it does not exist */
int fifo_create(const char *path) {
    /* try to create; ignore error if it already exists */
    if (mkfifo(path, 0666) == -1) {
        if (errno != EEXIST) {
            perror("fifo_create: mkfifo failed");
            return -1;
        }
    }
    return 0;
}

/* open fifo for writing (non-blocking so we don't hang) */
int fifo_open_write(const char *path) {
    int fd = open(path, O_WRONLY | O_NONBLOCK);
    if (fd == -1) {
        /* fall back to blocking open */
        fd = open(path, O_WRONLY);
        if (fd == -1) {
            perror("fifo_open_write: open failed");
        }
    }
    return fd;
}

/* open fifo for reading */
int fifo_open_read(const char *path) {
    int fd = open(path, O_RDONLY);
    if (fd == -1) {
        perror("fifo_open_read: open failed");
    }
    return fd;
}

/* ============================================================
 *  POSIX SEMAPHORES
 * ============================================================ */

/* create or open a named semaphore with initial value */
sem_t *sem_open_create(const char *name, int init_value) {
    sem_t *s = sem_open(name, O_CREAT, 0666, init_value);
    if (s == SEM_FAILED) {
        perror("sem_open_create: sem_open failed");
        return NULL;
    }
    return s;
}

/* close and unlink a named semaphore */
void sem_cleanup(const char *name, sem_t *s) {
    if (s != NULL && s != SEM_FAILED) {
        sem_close(s);
    }
    sem_unlink(name);
}
