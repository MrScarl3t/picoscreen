#include <math.h>
#include <stdio.h>
#include <string.h>

#include "core/ps_budget.h"
#include "core/ps_err.h"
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
    PS_CHECK(eco != NULL && eco->motion == PS_MOTION_ESSENTIAL);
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
    return ps_test_report("core");
}
