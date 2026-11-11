#pragma once

#include <stdio.h>
#include <sys/stat.h>
#include "../include/system.h"

#ifdef _WIN32
    #define WIN32_LEAN_AND_MEAN
    #include <windows.h>
    #include <io.h>
    #define ISATTY _isatty
    #define STDOUT_FD _fileno(stdout)
#else
    #include <unistd.h>
    #define ISATTY isatty
    #define STDOUT_FD STDOUT_FILENO
#endif

// Standard ANSI Escape Codes
#define ANSI_RESET       "\x1b[0m"
#define ANSI_BOLD        "\x1b[1m"
#define ANSI_DIM         "\x1b[2m"

#define ANSI_RED         "\x1b[31m"
#define ANSI_GREEN       "\x1b[32m"
#define ANSI_YELLOW      "\x1b[33m"
#define ANSI_BLUE        "\x1b[34m"
#define ANSI_MAGENTA     "\x1b[35m"
#define ANSI_CYAN        "\x1b[36m"
#define ANSI_WHITE       "\x1b[37m"

#define ANSI_BOLD_BLUE   "\x1b[1;34m"
#define ANSI_BOLD_GREEN  "\x1b[1;32m"
#define ANSI_BOLD_CYAN   "\x1b[1;36m"
#define ANSI_BOLD_YELLOW "\x1b[1;33m"

// Enables ANSI escape sequences on Windows 10/11 consoles and checks if stdout is a TTY
static inline int init_terminal_colors(void) {
    if (!ISATTY(STDOUT_FD)) {
        return 0; // Disable colors if output is redirected to a file or pipe
    }

#ifdef _WIN32
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    if (hOut == INVALID_HANDLE_VALUE) {
        return 0;
    }

    DWORD dwMode = 0;
    if (!GetConsoleMode(hOut, &dwMode)) {
        return 0;
    }

    dwMode |= ENABLE_VIRTUAL_TERMINAL_PROCESSING;
    if (!SetConsoleMode(hOut, dwMode)) {
        return 0;
    }
#endif

    return 1;
}

// Returns the appropriate ANSI color sequence for a file's st_mode
static inline const char *get_mode_color(mode_t mode, int use_color) {
    if (!use_color) {
        return "";
    }

    if (S_ISDIR(mode)) {
        return ANSI_BOLD_BLUE;
    }
    if (S_ISLNK(mode)) {
        return ANSI_BOLD_CYAN;
    }
    if (S_ISFIFO(mode) || S_ISSOCK(mode)) {
        return ANSI_YELLOW;
    }
    if (S_ISBLK(mode) || S_ISCHR(mode)) {
        return ANSI_BOLD_YELLOW;
    }
    if (mode & (S_IXUSR | S_IXGRP | S_IXOTH)) {
        return ANSI_BOLD_GREEN;
    }

    return "";
}