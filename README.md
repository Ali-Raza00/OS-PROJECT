# Hospital Patient Triage & Bed Allocator

## Group Members

* Ali Raza (24F-0616)
* Khizer (24F-0696)

---

## Project Description

This project is a simulation of a hospital system using Operating Systems concepts.

Patients arrive with different severity levels, get assigned a priority, and are allocated beds (ICU, Isolation, General). The system manages multiple patients at the same time using processes, threads, and memory management techniques.

---

## Features

* patient triage (priority 1–5)
* process creation using fork and exec
* inter-process communication (pipes, fifo, shared memory)
* priority scheduling
* threads (receptionist, scheduler, nurses)
* synchronization using mutex, semaphore, condition variables
* memory allocation (best-fit, first-fit, worst-fit)
* fragmentation and paging simulation
* logging system

---

## Project Structure

```
src/        → C source files  
include/    → header files  
scripts/    → shell scripts  
logs/       → output logs  
Makefile    → build file  
```

---

## How to Compile

```bash
make all
```

---

## How to Run

```bash
make run
```

or manually:

```bash
./scripts/start_hospital.sh
```

---

## How to Add Patient

```bash
./scripts/triage.sh <name> <age> <severity>
```

example:

```bash
./scripts/triage.sh ali 20 8
```

---

## How to Stop

```bash
./scripts/stop_hospital.sh
```

---

## Logs

* logs/schedule_log.txt → scheduling output
* logs/memory_log.txt → memory and fragmentation

---

## Requirements

* linux (vmware)
* gcc compiler
* pthread library

---

## Note

this project is made for learning operating systems concepts. code is written in simple way for easy understanding and viva.

---
# OS-PROJECT
