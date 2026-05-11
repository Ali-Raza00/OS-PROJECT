/*
 * ============================================================
 * Project : Hospital Patient Triage & Bed Allocator
 * File    : logger.c
 * Group   : Group 07
 * Members : Ali Raza (24F-0616), Khizer (24F-0696)
 * Date    : 2026-04-26
 * Purpose : Write timestamped entries to log files
 * Compile : part of main build via Makefile
 * ============================================================
 */

#include <stdio.h>
#include <time.h>
#include <stdarg.h>
#include <string.h>
#include "../include/common.h"

/* ---- write a timestamped line to a log file ---- */
void log_to_file(const char *filepath, const char *format, ...) {
    /* open file in append mode */
    FILE *fp = fopen(filepath, "a");
    if (fp == NULL) {
        perror("log_to_file: fopen failed");
        return;
    }

    /* get current time string */
    time_t now = time(NULL);
    char timebuf[32];
    struct tm *t = localtime(&now);
    strftime(timebuf, sizeof(timebuf), "%Y-%m-%d %H:%M:%S", t);

    /* write timestamp */
    fprintf(fp, "[%s] ", timebuf);

    /* write the formatted message */
    va_list args;
    va_start(args, format);
    vfprintf(fp, format, args);
    va_end(args);

    fprintf(fp, "\n");
    fclose(fp);
}

/* ---- also print to stdout with timestamp ---- */
void log_info(const char *format, ...) {
    time_t now = time(NULL);
    char timebuf[32];
    struct tm *t = localtime(&now);
    strftime(timebuf, sizeof(timebuf), "%H:%M:%S", t);

    printf("[%s] ", timebuf);

    va_list args;
    va_start(args, format);
    vprintf(format, args);
    va_end(args);

    printf("\n");
    fflush(stdout);
}
