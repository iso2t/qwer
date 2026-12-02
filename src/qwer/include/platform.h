// One directory cursor per invocation. Cloth copies each result before advancing it.
#pragma once

#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <aclapi.h>
#include <io.h>
#include <lmcons.h>
#include <shellapi.h>
#include <wchar.h>

enum { NAME_UNITS = sizeof(((struct _wdirent *)0)->d_name) / sizeof(wchar_t) };
static _WDIR *directory;
static struct _stat64 metadata;
static wchar_t *path, *leaf;
static char entry_name[3 * NAME_UNITS], owner[3 * (UNLEN + 1)], group_name[sizeof(owner)];

static wchar_t *to_wide(const unsigned char *input, size_t length, size_t extra, int *units) {
    if (length > INT_MAX || length > SIZE_MAX / sizeof(wchar_t) - extra - 1) {
        errno = ENAMETOOLONG;
        return NULL;
    }
    wchar_t *wide = malloc((length + extra + 1) * sizeof(*wide));
    if (!wide) return NULL;
    *units = length ? MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, (const char *)input,
                                          (int)length, wide, (int)length) : 0;
    if (length && !*units) {
        free(wide);
        errno = EILSEQ;
        return NULL;
    }
    wide[*units] = L'\0';
    return wide;
}

static int open_dir(const unsigned char *input, size_t length) {
    int units;
    path = to_wide(input, length, NAME_UNITS + 1, &units);
    if (!path) return errno;
    directory = _wopendir(path);
    if (!directory) {
        int error = errno;
        free(path);
        return error;
    }
    leaf = path + units;
    if (units && !wcschr(L"/\\:", leaf[-1])) *leaf++ = L'\\';
    return 0;
}

static int next_entry(void) {
    errno = 0;
    struct _wdirent *entry = _wreaddir(directory);
    if (!entry) return -errno;
    wcscpy(leaf, entry->d_name); // Both buffers have room for NAME_UNITS.
    if (!WideCharToMultiByte(CP_UTF8, 0, leaf, -1, entry_name, sizeof(entry_name), NULL, NULL))
        return -EILSEQ;
    return 1;
}

static void account_name(PSID sid, char *out, int capacity) {
    wchar_t name[UNLEN + 1], domain[256];
    DWORD n = UNLEN + 1, d = sizeof(domain) / sizeof(*domain);
    SID_NAME_USE type;
    if (!sid || !LookupAccountSidW(NULL, sid, name, &n, domain, &d, &type) ||
        !WideCharToMultiByte(CP_UTF8, 0, name, -1, out, capacity, NULL, NULL))
        strcpy(out, "?");
}

static int read_stat(int details) {
    if (_wstat64(path, &metadata) != 0) return errno;
    if (details) {
        PSECURITY_DESCRIPTOR descriptor = NULL;
        PSID user = NULL, group = NULL;
        DWORD status = GetNamedSecurityInfoW(path, SE_FILE_OBJECT, OWNER_SECURITY_INFORMATION | GROUP_SECURITY_INFORMATION,
                                              &user, &group, NULL, NULL, &descriptor);
        account_name(status == ERROR_SUCCESS ? user : NULL, owner, sizeof(owner));
        account_name(status == ERROR_SUCCESS ? group : NULL, group_name, sizeof(group_name));
        if (descriptor) LocalFree(descriptor);
    }
    return 0;
}

static void close_dir(void) { _wclosedir(directory); free(path); }

static int enable_color(void) {
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode;
    return GetConsoleMode(out, &mode) && SetConsoleMode(out, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
}

// Preserve the exact invocation spelling for getopt-style usage diagnostics.
static const char *invocation_name(void) {
    static char name[3 * 32768]; // Maximum length of the Windows command line in UTF-16 units.
    int argc;
    wchar_t **argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    int ok = argv && argc && WideCharToMultiByte(CP_UTF8, 0, argv[0], -1, name, sizeof(name), NULL, NULL);
    if (argv) LocalFree(argv);
    return ok ? name : "qwer";
}
#else
#include <fcntl.h>
#include <grp.h>
#include <pwd.h>
#include <unistd.h>

static DIR *directory;
static struct stat metadata;
static const char *entry_name;

static int open_dir(const unsigned char *input, size_t length) {
    (void)length;
    directory = opendir((const char *)input);
    return directory ? 0 : errno;
}

static int next_entry(void) {
    errno = 0;
    struct dirent *entry = readdir(directory);
    if (!entry) return -errno;
    entry_name = entry->d_name;
    return 1;
}
static int read_stat(int details) {
    (void)details;
    return fstatat(dirfd(directory), entry_name, &metadata, AT_SYMLINK_NOFOLLOW) == 0 ? 0 : errno;
}
static void close_dir(void) { closedir(directory); }
static int enable_color(void) { return isatty(STDOUT_FILENO); }
static const char *invocation_name(void) {
#ifdef __linux__
    extern char *program_invocation_name;
    return program_invocation_name;
#else
    return "qwer";
#endif
}
#endif

// Interop returns scalars. The current text is borrowed just until Cloth has copied its bytes.
static const unsigned char *text;
static size_t expose(const char *value) { text = (const unsigned char *)value; return strlen(value); }

static size_t account(int want_group) {
#ifdef _WIN32
    return expose(want_group ? group_name : owner);
#else
    if (want_group) {
        struct group *group = getgrgid(metadata.st_gid);
        return expose(group ? group->gr_name : "?");
    }
    struct passwd *user = getpwuid(metadata.st_uid);
    return expose(user ? user->pw_name : "?");
#endif
}

static int write_bytes(const unsigned char *data, size_t length, int error_stream) {
    if (!length) return 1;
    FILE *stream = error_stream ? stderr : stdout;
#ifdef _WIN32
    HANDLE handle = GetStdHandle(error_stream ? STD_ERROR_HANDLE : STD_OUTPUT_HANDLE);
    DWORD mode, written;
    if (GetConsoleMode(handle, &mode)) {
        int units;
        wchar_t *wide = to_wide(data, length, 0, &units);
        if (!wide) return 0;
        int ok = WriteConsoleW(handle, wide, (DWORD)units, &written, NULL) && written == (DWORD)units;
        free(wide);
        return ok;
    }
#endif
    return fwrite(data, 1, length, stream) == length;
}
