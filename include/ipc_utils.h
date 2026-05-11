

#ifndef IPC_UTILS_H
#define IPC_UTILS_H

#include "common.h"
#include "bed_allocator.h"
#include <sys/ipc.h>
#include <sys/shm.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <semaphore.h>

/* ---- shared memory functions ---- */
int        shm_create(size_t size);          /* returns shmid */
WardState *shm_attach(int shmid);
void       shm_detach(WardState *ws);
void       shm_remove(int shmid);

/* ---- named fifo functions ---- */
int  fifo_create(const char *path);
int  fifo_open_write(const char *path);
int  fifo_open_read(const char *path);

/* ---- semaphore helpers ---- */
sem_t *sem_open_create(const char *name, int init_value);
void   sem_cleanup(const char *name, sem_t *s);

#endif /* IPC_UTILS_H */
