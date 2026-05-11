
CC      = gcc
CFLAGS  = -Wall -Wextra -pthread -I./include
LDFLAGS = -lpthread

# source files (shared between admissions)
COMMON_SRCS = src/scheduler.c src/bed_allocator.c src/ipc_utils.c src/logger.c

# admissions binary
ADMISSIONS_SRCS = src/admissions.c $(COMMON_SRCS)
ADMISSIONS_OBJ  = admissions

# patient simulator binary
SIMULATOR_SRCS  = src/patient_simulator.c
SIMULATOR_OBJ   = patient_simulator

# default target: build everything
all: $(ADMISSIONS_OBJ) $(SIMULATOR_OBJ) make_dirs
	@echo "Build complete. Run 'make run' to start the hospital."

# build admissions manager
$(ADMISSIONS_OBJ): $(ADMISSIONS_SRCS) include/common.h include/scheduler.h include/bed_allocator.h include/ipc_utils.h
	$(CC) $(CFLAGS) -o $@ $(ADMISSIONS_SRCS) $(LDFLAGS)
	@echo "Built: $@"

# build patient simulator
$(SIMULATOR_OBJ): $(SIMULATOR_SRCS) include/common.h
	$(CC) $(CFLAGS) -o $@ $(SIMULATOR_SRCS)
	@echo "Built: $@"

# create required directories
make_dirs:
	@mkdir -p logs
	@chmod +x scripts/*.sh

# run the hospital simulation
run: all
	@echo "Starting hospital..."
	@./scripts/start_hospital.sh

# clean build artifacts
clean:
	@rm -f $(ADMISSIONS_OBJ) $(SIMULATOR_OBJ)
	@rm -f /tmp/discharge_fifo /tmp/triage_input_pipe
	@rm -f /tmp/hospital_admissions.pid /tmp/hospital_triage_pipe.path
	@ipcrm -M 0xBEDF00D 2>/dev/null || true
	@rm -f /dev/shm/sem.sem_icu_limit /dev/shm/sem.sem_isolation_limit \
		/dev/shm/sem.sem_queue_slots 2>/dev/null || true
	@echo "Clean complete."

# run tests: start hospital, send test patients, then stop
test: all
	@echo "=== Running test with 5 patients ==="
	@mkdir -p logs
	@> logs/schedule_log.txt
	@> logs/memory_log.txt
	@mkfifo /tmp/triage_input_pipe 2>/dev/null || true
	@./admissions &
	@sleep 1
	@echo "Ahmed 35 9"  > /tmp/triage_input_pipe &
	@sleep 0.3
	@echo "Sara 25 7"   > /tmp/triage_input_pipe &
	@sleep 0.3
	@echo "Ali 60 5"    > /tmp/triage_input_pipe &
	@sleep 0.3
	@echo "Fatima 40 3" > /tmp/triage_input_pipe &
	@sleep 0.3
	@echo "Omar 18 1"   > /tmp/triage_input_pipe &
	@sleep 20
	@kill $$(cat /tmp/hospital_admissions.pid 2>/dev/null) 2>/dev/null || pkill -f admissions
	@rm -f /tmp/triage_input_pipe /tmp/discharge_fifo
	@ipcrm -M 0xBEDF00D 2>/dev/null || true
	@echo "=== Test complete. Check logs/ directory ==="

.PHONY: all run clean test make_dirs
