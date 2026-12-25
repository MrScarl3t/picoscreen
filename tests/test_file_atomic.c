#include "core/ps_file_atomic.h"
#include "ps_test_util.h"

#include <dirent.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static bool contents_match(const char *path, const char *expected) {
    char buffer[32];
    FILE *stream = fopen(path, "rb");
    if (!stream)
        return false;
    size_t length = fread(buffer, 1, sizeof(buffer), stream);
    bool matches =
        !ferror(stream) && length == strlen(expected) && memcmp(buffer, expected, length) == 0;
    return fclose(stream) == 0 && matches;
}

static bool fail_after_write(FILE *stream, void *context) {
    (void)context;
    PS_CHECK((fcntl(fileno(stream), F_GETFD) & FD_CLOEXEC) != 0);
    PS_CHECK(fputs("uncommitted", stream) >= 0);
    return false;
}

static void check_no_temporaries(const char *directory) {
    DIR *dir = opendir(directory);
    PS_CHECK(dir != NULL);
    if (!dir)
        return;
    struct dirent *entry;
    while ((entry = readdir(dir)) != NULL) {
        PS_CHECK(strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0 ||
                 strcmp(entry->d_name, "config") == 0 || strcmp(entry->d_name, "target") == 0 ||
                 strcmp(entry->d_name, "config.tmp.XXXXXX") == 0);
    }
    closedir(dir);
}

static void test_atomic(void) {
    char directory[] = "/tmp/ps-atomic-XXXXXX";
    if (!mkdtemp(directory)) {
        PS_CHECK(false);
        return;
    }
    char path[128], target[128], decoy[128];
    snprintf(path, sizeof(path), "%s/config", directory);
    snprintf(target, sizeof(target), "%s/target", directory);
    snprintf(decoy, sizeof(decoy), "%s/config.tmp.XXXXXX", directory);
    struct stat status;
    PS_CHECK(ps_file_atomic_write(path, "first", 5) == PS_OK);
    PS_CHECK(contents_match(path, "first"));
    PS_CHECK(stat(path, &status) == 0 && (status.st_mode & 0777) == 0644);
    PS_CHECK(chmod(path, 0600) == 0);
    PS_CHECK(ps_file_atomic_write(path, "second", 6) == PS_OK);
    PS_CHECK(stat(path, &status) == 0 && (status.st_mode & 0777) == 0600);
    {
        static const mode_t modes[] = {0600, 0640, 0660, 0755};
        for (size_t i = 0; i < sizeof(modes) / sizeof(modes[0]); i++) {
            PS_CHECK(chmod(path, modes[i]) == 0);
            PS_CHECK(ps_file_atomic_write(path, "mode", 4) == PS_OK);
            PS_CHECK(stat(path, &status) == 0 && (status.st_mode & 0777) == modes[i]);
        }
    }
    PS_CHECK(chmod(path, 0600) == 0);
    PS_CHECK(ps_file_atomic_write(path, "second", 6) == PS_OK);
    PS_CHECK(stat(path, &status) == 0 && (status.st_mode & 0777) == 0600);
    PS_CHECK(ps_file_atomic_stream(path, fail_after_write, NULL) == PS_ERR_IO);
    PS_CHECK(contents_match(path, "second"));
    check_no_temporaries(directory);
    PS_CHECK(ps_file_atomic_write(path, NULL, 0) == PS_OK);
    PS_CHECK(contents_match(path, ""));
    PS_CHECK(ps_file_atomic_write(target, "target", 6) == PS_OK);
    PS_CHECK(unlink(path) == 0);
    PS_CHECK(symlink(target, path) == 0);
    PS_CHECK(symlink(target, decoy) == 0);
    PS_CHECK(ps_file_atomic_write(path, "replaced", 8) == PS_OK);
    PS_CHECK(lstat(path, &status) == 0 && S_ISREG(status.st_mode));
    PS_CHECK(lstat(decoy, &status) == 0 && S_ISLNK(status.st_mode));
    PS_CHECK(contents_match(path, "replaced"));
    PS_CHECK(contents_match(target, "target"));
    check_no_temporaries(directory);
    PS_CHECK(unlink(decoy) == 0);
    PS_CHECK(unlink(target) == 0);
    PS_CHECK(unlink(path) == 0);
    PS_CHECK(rmdir(directory) == 0);
}

static void test_invalid(void) {
    char long_path[512];
    memset(long_path, 'x', sizeof(long_path) - 1);
    long_path[sizeof(long_path) - 1] = '\0';
    PS_CHECK(ps_file_atomic_write(NULL, "x", 1) == PS_ERR_INVALID);
    PS_CHECK(ps_file_atomic_write("", "x", 1) == PS_ERR_INVALID);
    PS_CHECK(ps_file_atomic_write(long_path, "x", 1) == PS_ERR_INVALID);
    PS_CHECK(ps_file_atomic_write("unused", NULL, 1) == PS_ERR_INVALID);
    PS_CHECK(ps_file_atomic_stream("unused", NULL, NULL) == PS_ERR_INVALID);
}

int main(void) {
    test_atomic();
    test_invalid();
    return ps_test_report("file_atomic");
}
