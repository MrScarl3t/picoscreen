#include <math.h>
#include <stdio.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>

#include "core/ps_budget.h"
#include "core/ps_diag.h"
#include "core/ps_err.h"
#include "core/ps_files.h"
#include "core/ps_snapshot.h"
#include "core/ps_types.h"
#include "ps_test_util.h"

static void test_errors(void) {
    PS_CHECK(strcmp(ps_err_name(PS_OK), "ok") == 0);
    PS_CHECK(strcmp(ps_err_name(PS_ERR_TIMEOUT), "timeout") == 0);
    PS_CHECK(strcmp(ps_err_name(PS_ERR_TOO_LARGE), "too-large") == 0);
    PS_CHECK(strcmp(ps_err_name(PS_ERR_INCOMPLETE), "incomplete") == 0);
    PS_CHECK(strcmp(ps_err_name((ps_err_t)99), "unknown") == 0);
}

static void test_states(void) {
    PS_CHECK(ps_print_state_from_string("ready") == PS_PRINT_STANDBY);
    PS_CHECK(ps_print_state_from_string("printing") == PS_PRINT_PRINTING);
    PS_CHECK(ps_print_state_from_string("paused") == PS_PRINT_PAUSED);
    PS_CHECK(ps_print_state_from_string("complete") == PS_PRINT_COMPLETE);
    PS_CHECK(ps_print_state_from_string("canceled") == PS_PRINT_CANCELLED);
    PS_CHECK(ps_print_state_from_string("nonsense") == PS_PRINT_UNKNOWN);
    PS_CHECK(strcmp(ps_print_state_name(PS_PRINT_PRINTING), "printing") == 0);
}

static void test_snapshot(void) {
    ps_snapshot snapshot;
    char why[96];
    ps_snapshot_init(&snapshot);
    snapshot.hotend.present = true;
    snapshot.hotend.current_c = 24.5f;
    snapshot.hotend.target_c = 0.0f;
    snapshot.bed.present = true;
    snapshot.bed.current_c = 22.0f;
    snapshot.bed.target_c = 0.0f;
    snapshot.progress = 0.0f;
    snapshot.speed_factor = 1.0f;
    snapshot.flow_factor = 1.0f;
    snapshot.state = PS_PRINT_STANDBY;
    PS_CHECK(ps_snapshot_validate(&snapshot, why, sizeof(why)));
    PS_CHECK(!ps_snapshot_is_fresh(&snapshot, 1000));
    ps_snapshot_touch(&snapshot, 1000);
    PS_CHECK(ps_snapshot_is_fresh(&snapshot, 1000));
    PS_CHECK(ps_snapshot_is_fresh(&snapshot, 3000));
    PS_CHECK(!ps_snapshot_is_fresh(&snapshot, 3001));
    PS_CHECK(!ps_snapshot_is_fresh(&snapshot, 999));
    snapshot.progress = 1.5f;
    PS_CHECK(!ps_snapshot_validate(&snapshot, why, sizeof(why)));
    snapshot.progress = 0.5f;
    snapshot.hotend.current_c = NAN;
    PS_CHECK(!ps_snapshot_validate(&snapshot, why, sizeof(why)));
    snapshot.hotend.current_c = 20.0f;
    memset(snapshot.filename, 'x', sizeof(snapshot.filename));
    PS_CHECK(!ps_snapshot_validate(&snapshot, why, sizeof(why)));
    memset(snapshot.filename, 0, sizeof(snapshot.filename));
    memset(snapshot.printer.name, 'x', sizeof(snapshot.printer.name));
    PS_CHECK(!ps_snapshot_validate(&snapshot, why, sizeof(why)));
    memset(snapshot.printer.name, 0, sizeof(snapshot.printer.name));

    snapshot.mesh_valid = true;
    snapshot.mesh_rows = 1;
    snapshot.mesh_cols = 1;
    snapshot.mesh[0][0] = 0.0f;
    PS_CHECK(ps_snapshot_validate(&snapshot, why, sizeof(why)));
    snapshot.mesh_rows = 0;
    PS_CHECK(!ps_snapshot_validate(&snapshot, why, sizeof(why)));
    snapshot.mesh_rows = PS_MESH_MAX + 1;
    snapshot.mesh_cols = 1;
    PS_CHECK(!ps_snapshot_validate(&snapshot, why, sizeof(why)));
    snapshot.mesh_rows = 1;
    snapshot.mesh_cols = PS_MESH_MAX + 1;
    PS_CHECK(!ps_snapshot_validate(&snapshot, why, sizeof(why)));
    snapshot.mesh_cols = 1;
    snapshot.mesh[0][0] = NAN;
    PS_CHECK(!ps_snapshot_validate(&snapshot, why, sizeof(why)));
    snapshot.mesh[0][0] = INFINITY;
    PS_CHECK(!ps_snapshot_validate(&snapshot, why, sizeof(why)));
    snapshot.mesh[0][0] = 60.0f;
    PS_CHECK(!ps_snapshot_validate(&snapshot, why, sizeof(why)));
    snapshot.mesh[0][0] = 0.0f;
    memset(snapshot.mesh_profile, 'x', sizeof(snapshot.mesh_profile));
    PS_CHECK(!ps_snapshot_validate(&snapshot, why, sizeof(why)));
    memset(snapshot.mesh_profile, 0, sizeof(snapshot.mesh_profile));
    snapshot.mesh_valid = false;
    PS_CHECK(ps_snapshot_validate(&snapshot, why, sizeof(why)));
}

static void test_files_boundaries(void) {
    ps_file_list list;
    ps_job_queue queue;
    ps_history history;
    ps_file_entry entry;
    ps_queue_entry job;
    ps_history_entry done;
    char path[PS_FILE_PATH_MAX + 2];
    char name[PS_FILENAME_MAX];
    ps_files_init(&list);

    memset(name, 'n', sizeof(name));
    name[PS_FILENAME_MAX - 1] = '\0';
    memset(&entry, 0, sizeof(entry));
    strcpy(entry.path, "a.gcode");
    memcpy(entry.name, name, sizeof(entry.name));
    PS_CHECK(ps_files_add(&list, &entry) == PS_OK);
    PS_CHECK(strlen(list.entries[0].name) == PS_FILENAME_MAX - 1);

    memset(path, 'p', sizeof(path));
    path[0] = 'd';
    path[1] = '/';
    path[PS_FILE_PATH_MAX - 1] = '\0';
    PS_CHECK(ps_file_path_safe(path));
    path[PS_FILE_PATH_MAX - 1] = 'p';
    path[PS_FILE_PATH_MAX] = '\0';
    PS_CHECK(!ps_file_path_safe(path));
    path[PS_FILE_PATH_MAX] = 'p';
    path[PS_FILE_PATH_MAX + 1] = '\0';
    PS_CHECK(!ps_file_path_safe(path));

    memset(&entry, 0, sizeof(entry));
    memset(entry.path, 'p', sizeof(entry.path));
    entry.path[0] = 'd';
    entry.path[1] = '/';
    entry.path[PS_FILE_PATH_MAX - 1] = '\0';
    PS_CHECK(ps_files_add(&list, &entry) == PS_ERR_INVALID);
    strcpy(entry.name, "ok.gcode");
    PS_CHECK(ps_files_add(&list, &entry) == PS_OK);
    PS_CHECK(strlen(list.entries[1].path) == PS_FILE_PATH_MAX - 1);

    memset(&entry, 0, sizeof(entry));
    memset(entry.path, 'a', sizeof(entry.path));
    entry.path[0] = 'd';
    entry.path[1] = '/';
    entry.path[2 + PS_FILENAME_MAX - 1] = '\0';
    PS_CHECK(ps_files_add(&list, &entry) == PS_OK);
    PS_CHECK(strlen(list.entries[2].name) == PS_FILENAME_MAX - 1);
    entry.path[2 + PS_FILENAME_MAX - 1] = 'a';
    entry.path[2 + PS_FILENAME_MAX] = '\0';
    PS_CHECK(ps_files_add(&list, &entry) == PS_ERR_INVALID);
    entry.path[2 + PS_FILENAME_MAX] = 'a';
    entry.path[2 + PS_FILENAME_MAX + 1] = '\0';
    PS_CHECK(ps_files_add(&list, &entry) == PS_ERR_INVALID);
    strcpy(entry.path, "folder/Job.gcode");
    PS_CHECK(ps_files_add(&list, &entry) == PS_OK);
    PS_CHECK(strcmp(list.entries[3].name, "Job.gcode") == 0);

    ps_job_queue_init(&queue);
    memset(&job, 0, sizeof(job));
    memset(job.name, 'j', sizeof(job.name));
    job.name[PS_FILENAME_MAX - 1] = '\0';
    PS_CHECK(ps_job_queue_add(&queue, &job) == PS_OK);
    PS_CHECK(strlen(queue.entries[0].name) == PS_FILENAME_MAX - 1);
    job.name[0] = '\0';
    PS_CHECK(ps_job_queue_add(&queue, &job) == PS_ERR_INVALID);

    ps_history_init(&history);
    memset(&done, 0, sizeof(done));
    memset(done.name, 'h', sizeof(done.name));
    done.name[PS_FILENAME_MAX - 1] = '\0';
    memset(done.status, 's', sizeof(done.status));
    done.status[PS_FILE_STATUS_MAX - 1] = '\0';
    PS_CHECK(ps_history_add(&history, &done) == PS_OK);
    PS_CHECK(strlen(history.entries[0].name) == PS_FILENAME_MAX - 1);
    PS_CHECK(strlen(history.entries[0].status) == PS_FILE_STATUS_MAX - 1);
    done.name[0] = '\0';
    PS_CHECK(ps_history_add(&history, &done) == PS_ERR_INVALID);
}

static void test_diag_failed_read(void) {
    ps_diag diag;
    pid_t pid;
    int status = 0;
    ps_diag_init(&diag);
    PS_CHECK(!ps_diag_read_proc(NULL));
    pid = fork();
    PS_CHECK(pid >= 0);
    if (pid < 0) {
        return;
    }
    if (pid == 0) {
        struct rlimit limit = {0, 0};
        ps_diag stale;
        bool ok;
        bool clean;
        if (setrlimit(RLIMIT_NOFILE, &limit) != 0) {
            _exit(2);
        }
        memset(&stale, 0, sizeof(stale));
        stale.rss_kib = 111;
        stale.hwm_kib = 222;
        stale.pss_kib = 333;
        stale.anon_kib = 444;
        stale.private_dirty_kib = 555;
        stale.proc_ok = true;
        ok = ps_diag_read_proc(&stale);
        clean = !ok && stale.rss_kib == 0 && stale.hwm_kib == 0 && stale.pss_kib == 0 &&
                stale.anon_kib == 0 && stale.private_dirty_kib == 0 && !stale.proc_ok;
        _exit(clean ? 0 : 1);
    }
    PS_CHECK(waitpid(pid, &status, 0) == pid);
    PS_CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0);
}

static void test_tiers(void) {
    const ps_tier_budget *tier = ps_tier_current();
    const ps_tier_budget *ultra = ps_tier_lookup(PS_TIER_ULTRA_ECO);
    const ps_tier_budget *eco = ps_tier_lookup(PS_TIER_ECO);
    const ps_tier_budget *balanced = ps_tier_lookup_name("balanced");
    const ps_tier_budget *pro = ps_tier_lookup(PS_TIER_PRO);
    PS_CHECK(tier != NULL);
    PS_CHECK(tier->tier == (ps_tier_t)PS_TIER_ID);
    PS_CHECK(strcmp(tier->name, PS_TIER_NAME) == 0);
    PS_CHECK(ultra != NULL && ultra->motion == PS_MOTION_OFF);
    PS_CHECK(eco != NULL && eco->motion == PS_MOTION_OFF);
    PS_CHECK(pro != NULL && pro->tls_allowed);
    PS_CHECK(balanced != NULL && balanced->target_rss_kib == 10239u);
    PS_CHECK(ps_tier_lookup_name("missing") == NULL);
    PS_CHECK(strcmp(ps_motion_policy_name(PS_MOTION_EXPRESSIVE), "expressive") == 0);
    PS_CHECK(ps_tier_has_tls() == (PS_TIER_ALLOWS_TLS != 0));
}

int main(void) {
    test_errors();
    test_states();
    test_snapshot();
    test_tiers();
    test_files_boundaries();
    test_diag_failed_read();
    return ps_test_report("core");
}
