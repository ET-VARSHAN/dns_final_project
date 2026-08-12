/* ============================================================================
 *  MODULE 7: LOGGING MODULE
 *  File: logger.c
 * ==========================================================================*/

#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdarg.h>
#include <time.h>
#include <string.h>
#include <pthread.h>
#include "../include/logger.h"

static FILE *g_log_fp = NULL;
static LogLevel g_min_level = LOG_INFO;
static int g_initialized = 0;
static pthread_mutex_t g_log_mutex = PTHREAD_MUTEX_INITIALIZER;

static const char *log_level_name(LogLevel level) {
    switch (level) {
        case LOG_DEBUG: return "DEBUG";
        case LOG_INFO:  return "INFO";
        case LOG_WARN:  return "WARN";
        case LOG_ERROR: return "ERROR";
        default:        return "?????";
    }
}

void log_init(const char *filename, LogLevel min_level) {
    g_min_level = min_level;
    g_log_fp = fopen(filename, "a");
    if (!g_log_fp) {
        fprintf(stderr, "[logger] WARNING: could not open log file '%s', "
                "logging to stderr only\n", filename);
    }
    g_initialized = 1;
    log_message(LOG_INFO, "===== Logging session started =====");
}

void log_message(LogLevel level, const char *fmt, ...) {
    if (!g_initialized || level < g_min_level) return;

    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    time_t now = ts.tv_sec;
    long ms = ts.tv_nsec / 1000000L;

    char timebuf[32];
    struct tm tm_info_buf;
    struct tm *tm_info = localtime_r(&now, &tm_info_buf);
    strftime(timebuf, sizeof(timebuf), "%Y-%m-%d %H:%M:%S", tm_info);

    char msgbuf[512];
    va_list args;
    va_start(args, fmt);
    vsnprintf(msgbuf, sizeof(msgbuf), fmt, args);
    va_end(args);

    pthread_mutex_lock(&g_log_mutex);
    if (g_log_fp) {
        fprintf(g_log_fp, "[%s.%03ld] [%-5s] %s\n", timebuf, ms, log_level_name(level), msgbuf);
        fflush(g_log_fp);
    }
    if (level >= LOG_WARN) {
        fprintf(stderr, "[%s.%03ld] [%-5s] %s\n", timebuf, ms, log_level_name(level), msgbuf);
    }
    pthread_mutex_unlock(&g_log_mutex);
}

void log_close(void) {
    if (g_log_fp) {
        log_message(LOG_INFO, "===== Logging session ended =====");
        fclose(g_log_fp);
        g_log_fp = NULL;
    }
    g_initialized = 0;
}
