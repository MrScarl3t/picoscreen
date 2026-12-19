#include <stdio.h>
#include <string.h>

#include "app/ps_app_self_update.h"
#include "app/ps_app_self_update_manifest.h"

int main(int argc, char **argv) {
    static const char *isas[] = {"armv7", "aarch64", "mipsel", "x86_64"};
    static const char *tiers[] = {"ultra-eco", "eco", "balanced", "pro", "full", "full-custom"};
    char json[PS_UPDATE_MANIFEST_MAX + 1];
    if (argc != 2)
        return 1;
    FILE *f = fopen(argv[1], "rb");
    if (!f)
        return 1;
    size_t size = fread(json, 1, sizeof(json), f);
    int valid = !ferror(f) && feof(f) && size <= PS_UPDATE_MANIFEST_MAX;
    fclose(f);
    if (!valid)
        return 1;
    for (size_t i = 0; i < sizeof(isas) / sizeof(*isas); ++i) {
        for (size_t j = 0; j < sizeof(tiers) / sizeof(*tiers); ++j) {
            ps_app_self_update_release release;
            if (ps_app_self_update_parse(json, size, PS_UPDATE_CHANNEL_STABLE, isas[i], tiers[j],
                                         &release) != PS_OK ||
                strcmp(release.version, "0.0.2") != 0 || strlen(release.tar_sha256) != 64) {
                fprintf(stderr, "generated manifest rejected for %s/%s\n", isas[i], tiers[j]);
                return 1;
            }
        }
    }
    return 0;
}
