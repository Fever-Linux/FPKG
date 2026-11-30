#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <getopt.h>
#include "cli.h"
#include "ui.h"

int main(int argc, char **argv) {
    cli_opts_t opts = { 0 };
    int quiet = 0;
    int color_opt = -1;
    const char *color_when = NULL;
    int no_color = 0;

    static const struct option long_opts[] = {
        { "help",    no_argument,       0, 'h' },
        { "version", no_argument,       0, 'V' },
        { "yes",     no_argument,       0, 'y' },
        { "quiet",   no_argument,       0, 'q' },
        { "color",   optional_argument, 0, 'c' },
        { "no-color", no_argument,      0, 0 },
        { 0, 0, 0, 0 }
    };

    int c;
    while ((c = getopt_long(argc, argv, "hVyq", long_opts, NULL)) != -1) {
        switch (c) {
        case 'h': cli_help(NULL); return 0;
        case 'V': printf("FPKG %s\n", FPKG_VERSION); return 0;
        case 'y': opts.yes = 1; break;
        case 'q': quiet = 1; break;
        case 'c': color_opt = 1; color_when = optarg; break;
        case 0: no_color = 1; break;
        default: return 2;
        }
    }

    int color;
    if (no_color || getenv("NO_COLOR")) {
        color = 0;
    } else if (color_opt == 1) {
        color = !color_when
                || !strcmp(color_when, "auto")
                || !strcmp(color_when, "always");
        if (color_when && strcmp(color_when, "auto") && strcmp(color_when, "always") && strcmp(color_when, "never")) {
            fprintf(stderr, "FPKG: Error: invalid --color value: %s\n", color_when);
            return 2;
        }
    } else {
        color = isatty(STDOUT_FILENO) || isatty(STDERR_FILENO);
    }

    ui_opts_t ui = { color, quiet };
    ui_init(&ui);

    const char *db_root = getenv("FPKG_DB_ROOT");
    int verbose = getenv("FPKG_VERBOSE") ? 1 : 0;

    fpkg_ctx_t ctx;
    fpkg_status_t st = fpkg_init(&ctx, db_root, verbose);
    if (st != FPKG_OK) {
        ui_error("Could not initialize: %s", fpkg_strerror(st));
        return 1;
    }

    return cli_run(&ctx, &opts, argc - optind, &argv[optind]);
}
