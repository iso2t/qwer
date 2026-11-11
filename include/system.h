#pragma once

#include <stdio.h>
#include <sys/stat.h>

#ifndef S_ISLNK
    #define S_ISLNK(m) (0)
#endif

#ifndef S_ISSOCK
    #define S_ISSOCK(m) (0)
#endif

#ifndef S_ISFIFO
    #define S_ISFIFO(m) (0)
#endif

#ifndef S_IRGRP
    #define S_IRGRP 0
    #define S_IWGRP 0
    #define S_IXGRP 0
    #define S_IROTH 0
    #define S_IWOTH 0
    #define S_IXOTH 0
#endif

#ifdef _WIN32
    #define WIN32_LEAN_AND_MEAN
    #include <windows.h>
    #include <aclapi.h>

    #define lstat stat

    static inline void win32_lookup_sid(const char *path, SECURITY_INFORMATION sec_info, char *buf, size_t buf_size) {
        PSID sid = NULL;
        PSECURITY_DESCRIPTOR sd = NULL;

        DWORD res = GetNamedSecurityInfoA(
            path,
            SE_FILE_OBJECT,
            sec_info,
            (sec_info == OWNER_SECURITY_INFORMATION) ? &sid : NULL,
            (sec_info == GROUP_SECURITY_INFORMATION) ? &sid : NULL,
            NULL,
            NULL,
            &sd
        );

        if (res != ERROR_SUCCESS || !sid) {
            snprintf(buf, buf_size, "?");
            if (sd) LocalFree(sd);
            return;
        }

        char name[256];
        char domain[256];
        DWORD name_len = sizeof(name);
        DWORD domain_len = sizeof(domain);
        SID_NAME_USE sid_type;

        if (LookupAccountSidA(NULL, sid, name, &name_len, domain, &domain_len, &sid_type)) {
            snprintf(buf, buf_size, "%s", name);
        } else {
            snprintf(buf, buf_size, "?");
        }

        if (sd) LocalFree(sd);
    }

    static inline void get_file_owner(const char *path, const struct stat *st, char *user_buf, size_t user_size, char *group_buf, size_t group_size) {
        (void)st;
        win32_lookup_sid(path, OWNER_SECURITY_INFORMATION, user_buf, user_size);
        win32_lookup_sid(path, GROUP_SECURITY_INFORMATION, group_buf, group_size);
    }

#else
    #include <pwd.h>
    #include <grp.h>

    static inline void get_file_owner(const char *path, const struct stat *st, char *user_buf, size_t user_size, char *group_buf, size_t group_size) {
        (void)path;
        struct passwd *pw = getpwuid(st->st_uid);
        struct group  *gr = getgrgid(st->st_gid);

        snprintf(user_buf, user_size, "%s", pw ? pw->pw_name : "?");
        snprintf(group_buf, group_size, "%s", gr ? gr->gr_name : "?");
    }
#endif

const char *os_path_ptr(void);

void mode_string (mode_t mode, char *str);

void print_long(const char *dir, const char *name);
