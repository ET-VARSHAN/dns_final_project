/* ============================================================================
 *  MODULE 7: LOGGING MODULE
 *  File: logger.h
 *
 *  A tiny leveled logger used across every other module. Writes millisecond-
 *  precision timestamped entries to a log file and, for warnings/errors,
 *  also echoes to stderr.
 * ==========================================================================*/

#ifndef LOGGER_H
#define LOGGER_H

typedef enum {
    LOG_DEBUG,
    LOG_INFO,
    LOG_WARN,
    LOG_ERROR
} LogLevel;

/* Opens the log file (append mode) and sets the minimum level that will
 * actually be written. Safe to call once at program startup.             */
void log_init(const char *filename, LogLevel min_level);

/* Writes one log line: "[timestamp] [LEVEL] message". Below min_level,
 * messages are silently dropped for performance.                         */
void log_message(LogLevel level, const char *fmt, ...);

/* Flushes and closes the log file. */
void log_close(void);

/* Returns a short human-readable name for a level, e.g. "INFO". */
const char *log_level_name(LogLevel level);

#endif /* LOGGER_H */
