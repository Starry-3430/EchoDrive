/*
 * EchoDrive - logging implementation.
 */

#include <fcntl.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/time.h>

#include "ed_log.h"

#define ED_LOG_LINE_MAX 1024

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static FILE *g_file;
static ed_log_level g_level = ED_LOG_INFO;
static int g_echo = 1;

const char *ed_log_level_str(ed_log_level level)
{
    switch (level) {
    case ED_LOG_ERROR: return "ERROR";
    case ED_LOG_WARN:  return "WARN";
    case ED_LOG_INFO:  return "INFO";
    case ED_LOG_DEBUG: return "DEBUG";
    default:           return "?";
    }
}

ed_status ed_log_level_parse(const char *s, ed_log_level *out)
{
    if (s == NULL || out == NULL)
        return ED_ERR_INVALID;

    if (strcmp(s, "error") == 0 || strcmp(s, "ERROR") == 0) {
        *out = ED_LOG_ERROR;
    } else if (strcmp(s, "warn") == 0 || strcmp(s, "WARN") == 0) {
        *out = ED_LOG_WARN;
    } else if (strcmp(s, "info") == 0 || strcmp(s, "INFO") == 0) {
        *out = ED_LOG_INFO;
    } else if (strcmp(s, "debug") == 0 || strcmp(s, "DEBUG") == 0) {
        *out = ED_LOG_DEBUG;
    } else {
        return ED_ERR_INVALID;
    }
    return ED_OK;
}

ed_status ed_log_init(const char *path, ed_log_level level)
{
    int fd;
    FILE *fp;

    pthread_mutex_lock(&g_lock);
    g_level = level;

    if (path == NULL) {
        if (g_file != NULL) {
            fclose(g_file);
            g_file = NULL;
        }
        g_echo = 1;
        pthread_mutex_unlock(&g_lock);
        return ED_OK;
    }

    fd = open(path, O_WRONLY | O_CREAT | O_APPEND | O_NOFOLLOW, 0640);
    if (fd < 0) {
        pthread_mutex_unlock(&g_lock);
        return ED_ERR_IO;
    }
    fp = fdopen(fd, "a");
    if (fp == NULL) {
        close(fd);
        pthread_mutex_unlock(&g_lock);
        return ED_ERR_IO;
    }

    if (g_file != NULL)
        fclose(g_file);
    g_file = fp;
    g_echo = 0;

    pthread_mutex_unlock(&g_lock);
    return ED_OK;
}

void ed_log_close(void)
{
    pthread_mutex_lock(&g_lock);
    if (g_file != NULL) {
        fclose(g_file);
        g_file = NULL;
    }
    g_echo = 1;
    pthread_mutex_unlock(&g_lock);
}

void ed_log_set_level(ed_log_level level)
{
    pthread_mutex_lock(&g_lock);
    g_level = level;
    pthread_mutex_unlock(&g_lock);
}

void ed_log(ed_log_level level, const char *fmt, ...)
{
    char msg[ED_LOG_LINE_MAX];
    char stamp[32];
    struct timeval tv;
    struct tm tmv;
    time_t sec;
    va_list ap;
    int ms;

    if (fmt == NULL || level > g_level)
        return;

    va_start(ap, fmt);
    vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);

    gettimeofday(&tv, NULL);
    sec = tv.tv_sec;
    localtime_r(&sec, &tmv);
    strftime(stamp, sizeof stamp, "%Y-%m-%d %H:%M:%S", &tmv);
    ms = (int)(tv.tv_usec / 1000);

    pthread_mutex_lock(&g_lock);
    if (g_file != NULL) {
        fprintf(g_file, "%s.%03d [%-5s] %s\n",
                stamp, ms, ed_log_level_str(level), msg);
        fflush(g_file);
    }
    if (g_echo) {
        fprintf(stderr, "%s.%03d [%-5s] %s\n",
                stamp, ms, ed_log_level_str(level), msg);
        fflush(stderr);
    }
    pthread_mutex_unlock(&g_lock);
}
