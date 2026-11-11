#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#ifndef _WIN32
#include <strings.h>
#endif
#include "include/system.h"
#include "include/colors.h"

int show_all = 0;
int long_format = 0;
int human_readable = 0;
int use_color = 0;

typedef struct {
    char name[256];
    mode_t mode;
    char modes[11];
    unsigned long nlink;
    char user[256];
    char group[256];
    long size;
    char size_str[16];
    char timebuf[64];
} FileEntry;

static void format_size(long bytes, char *buf, size_t buf_size) {
    if (!human_readable) {
        snprintf(buf, buf_size, "%ld", bytes);
        return;
    }

    // god help you if something is over a petabyte
    const char *units[] = {"B", "K", "M", "G", "T", "P"};
    int unit_idx = 0;
    double val = (double)bytes;

    while (val >= 1024.0 && unit_idx < 5) {
        val /= 1024.0;
        unit_idx++;
    }

    if (unit_idx == 0) {
        snprintf(buf, buf_size, "%ldB", bytes);
    } else if (val < 10.0) {
        snprintf(buf, buf_size, "%.1f%s", val, units[unit_idx]);
    } else {
        snprintf(buf, buf_size, "%.0f%s", val, units[unit_idx]);
    }
}

const char *os_path_ptr(void) {
    return ".";
}

void mode_string(mode_t mode, char *str) {
    if (S_ISDIR(mode)) str[0] = 'd';
    else if (S_ISLNK(mode)) str[0] = 'l';
    else if (S_ISCHR(mode)) str[0] = 'c';
    else if (S_ISBLK(mode)) str[0] = 'b';
    else if (S_ISFIFO(mode)) str[0] = 'p';
    else if (S_ISSOCK(mode)) str[0] = 's';
    else str[0] = '-';

    str[1] = (mode & S_IRUSR) ? 'r' : '-';
    str[2] = (mode & S_IWUSR) ? 'w' : '-';
    str[3] = (mode & S_IXUSR) ? 'x' : '-';
    str[4] = (mode & S_IRGRP) ? 'r' : '-';
    str[5] = (mode & S_IWGRP) ? 'w' : '-';
    str[6] = (mode & S_IXGRP) ? 'x' : '-';
    str[7] = (mode & S_IROTH) ? 'r' : '-';
    str[8] = (mode & S_IWOTH) ? 'w' : '-';
    str[9] = (mode & S_IXOTH) ? 'x' : '-';
    str[10] = '\0';
}

static int num_digits_ulong(unsigned long n) {
    int len = 1;
    while (n >= 10) {
        n /= 10;
        len++;
    }
    return len;
}

int build_entry(const char *dir, const char *name, FileEntry *out) {
    snprintf(out->name, sizeof(out->name), "%s", name);
    out->mode = 0;
    
    char fullpath[4096];
    snprintf(fullpath, sizeof(fullpath), "%s/%s", dir, name);
    
    struct stat st;
    if (lstat(fullpath, &st) < 0) {
        if (!long_format && !use_color) {
            // Plain listings can still show the name if metadata is unavailable.
            return 0;
        }
        perror(name);
        return -1;
    }
    
    out->mode = st.st_mode;
    
    if (!long_format) {
        return 0;
    }

    mode_string(st.st_mode, out->modes);
    out->nlink = (unsigned long)st.st_nlink;
    get_file_owner(fullpath, &st, out->user, sizeof(out->user), out->group, sizeof(out->group));
    out->size = (long)st.st_size;
    format_size(out->size, out->size_str, sizeof(out->size_str));

    struct tm *tm = localtime(&st.st_mtime);
    if (tm) {
        strftime(out->timebuf, sizeof(out->timebuf), "%b %d %H:%M", tm);
    } else {
        snprintf(out->timebuf, sizeof(out->timebuf), "??? ?? ??:??");
    }

    return 0;
}

static int compare_folder_names(const void *left, const void *right) {
    const FileEntry *a = *(const FileEntry *const *)left;
    const FileEntry *b = *(const FileEntry *const *)right;
#ifdef _WIN32
    int order = _stricmp(a->name, b->name);
#else
    int order = strcasecmp(a->name, b->name);
#endif
    return order != 0 ? order : strcmp(a->name, b->name);
}

static const FileEntry **order_entries(const FileEntry *entries, size_t count) {
    const FileEntry **ordered = malloc(count * sizeof(*ordered));
    if (!ordered) {
        return NULL;
    }

    size_t folder_count = 0;
    for (size_t i = 0; i < count; i++) {
        folder_count += S_ISDIR(entries[i].mode) != 0;
    }

    size_t next_folder = 0;
    size_t next_file = folder_count;
    for (size_t i = 0; i < count; i++) {
        if (S_ISDIR(entries[i].mode)) {
            ordered[next_folder++] = &entries[i];
        } else {
            ordered[next_file++] = &entries[i];
        }
    }

    qsort(ordered, folder_count, sizeof(*ordered), compare_folder_names);
    return ordered;
}

void print_entries(const FileEntry *const *entries, size_t count) {
    // initialize minimum widths to match the header titles
    int w_modes = 10; // "PERMISSIONS" is 11, or "MODE" is 4 (10 fits "-rwxr-xr-x")
    int w_nlink = 5;  // strlen("LINKS")
    int w_user  = 4;  // strlen("USER")
    int w_group = 5;  // strlen("GROUP")
    int w_size  = 4;  // strlen("SIZE")
    int w_time  = 12; // strlen("MODIFIED") is 8; timestamps like "Nov 11 01:18" are 12

    if (long_format) {
        // expand widths if any file data is wider than the header: p1
        for (size_t i = 0; i < count; i++) {
            const FileEntry *entry = entries[i];
            int nl = num_digits_ulong(entry->nlink);
            int u  = (int)strlen(entry->user);
            int g  = (int)strlen(entry->group);
            int s = (int)strlen(entry->size_str);

            if (s > w_size) w_size = s;
            if (nl > w_nlink) w_nlink = nl;
            if (u  > w_user)  w_user  = u;
            if (g  > w_group) w_group = g;
            if (s  > w_size)  w_size  = s;
        }

        // header row
        printf(
            "%-*s %*s %-*s %-*s %*s %-*s %s\n",
            w_modes, "MODE",
            w_nlink, "LINKS",
            w_user,  "USER",
            w_group, "GROUP",
            w_size,  "SIZE",
            w_time,  "MODIFIED",
            "NAME"
        );

        // opt seperator line
        printf(
            "%-*s %*s %-*s %-*s %*s %-*s %s\n",
            w_modes, "----------",
            w_nlink, "-----",
            w_user,  "----",
            w_group, "-----",
            w_size,  "----",
            w_time,  "------------",
            "----"
        );
    }

    const char *reset = use_color ? ANSI_RESET : "";
    for (size_t i = 0; i < count; i++) {
        const FileEntry *entry = entries[i];
        const char *color = get_mode_color(entry->mode, use_color);
        if (long_format) {
            printf(
                "%s %*lu %-*s %-*s %*s %s %s%s%s\n",
                entry->modes,
                w_nlink, entry->nlink,
                w_user,  entry->user,
                w_group, entry->group,
                w_size,  entry->size_str,
                entry->timebuf,
                color, entry->name, reset
            );
        } else {
            printf("%s%s%s\n", color, entry->name, reset);
        }
    }
}

int main(int argc, char *argv[]) {
    use_color = init_terminal_colors();
    
    int opt;
    while ((opt = getopt(argc, argv, "alhn")) != -1) {
        switch (opt) {
            case 'a': show_all = 1; break;
            case 'l': long_format = 1; break;
            case 'h': human_readable = 1; break;
            case 'n': use_color = 0; break;
            default: fprintf(stderr, "usage: %s [-alhn] [path]\n", argv[0]); return 1;
        }
    }

    const char *path = (optind < argc) ? argv[optind] : os_path_ptr();

    DIR *dir = opendir(path);
    if (!dir) {
        perror("opendir");
        return 1;
    }

    size_t cap = 64;
    size_t count = 0;
    FileEntry *entries = malloc(cap * sizeof(FileEntry));
    if (!entries) {
        perror("malloc");
        closedir(dir);
        return 1;
    }

    struct dirent *entry;
    while ((entry = readdir(dir)) != NULL) {
        if (!show_all && entry->d_name[0] == '.') continue;

        if (count >= cap) {
            cap *= 2;
            FileEntry *tmp = realloc(entries, cap * sizeof(FileEntry));
            if (!tmp) {
                perror("realloc");
                free(entries);
                closedir(dir);
                return 1;
            }
            entries = tmp;
        }

        if (build_entry(path, entry->d_name, &entries[count]) == 0) {
            count++;
        }
    }

    closedir(dir);

    if (count == 0) {
        free(entries);
        return 0;
    }

    const FileEntry **ordered = order_entries(entries, count);
    if (!ordered) {
        perror("malloc");
        free(entries);
        return 1;
    }

    print_entries(ordered, count);
    free(ordered);
    free(entries);

    return 0;
}
