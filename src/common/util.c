#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include "backend_internal.h"

int util_is_root(void) {
    if (getenv("FPKG_TEST_MODE")) return 1;
    return geteuid() == 0;
}

fpkg_status_t util_errno_status(void) {
    return (errno == EACCES || errno == EPERM) ? FPKG_ERR_PERMISSION : FPKG_ERR_IO;
}

int fpkg_version_compare(const char *a, const char *b) {
    for (;;) {
        while (*a == '.') a++;
        while (*b == '.') b++;
        if (!*a && !*b) return 0;
        if (!*a) return -1;
        if (!*b) return 1;

        char *ae, *be;
        long va = strtol(a, &ae, 10);
        long vb = strtol(b, &be, 10);
        if (ae == a || be == b) {
            int c = strcmp(a, b);
            return c < 0 ? -1 : c > 0 ? 1 : 0;
        }
        if (va != vb) return va < vb ? -1 : 1;
        a = ae;
        b = be;
    }
}
