#ifndef FPKG_CLI_H
#define FPKG_CLI_H

#include <fpkg/backend.h>

#define FPKG_VERSION "0.1.0"

typedef struct {
    int yes;
} cli_opts_t;

int cli_run(fpkg_ctx_t *ctx, const cli_opts_t *opts, int argc, char **argv);
void cli_help(const char *cmd);

#endif
