#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include "cli.h"
#include "ui.h"

static const cli_opts_t *g_opts;

static const char *cmd_usage(const char *cmd);

static int cmd_install(fpkg_ctx_t *ctx, int argc, char **argv) {
    if (argc < 1) { ui_error("usage: FPKG %s", cmd_usage("install")); return 2; }
    if (!g_opts->yes && !ui_confirm("Are you sure you wish to install package(s): %s?", argv[0])) {
        ui_info("Installation cancelled");
        return 0;
    }
    struct stat sb;
    int exists = stat(argv[0], &sb) == 0;
    fpkg_status_t st;
    if (exists && S_ISDIR(sb.st_mode))
        st = fpkg_install_dir(ctx, argv[0]);
    else if (exists && S_ISREG(sb.st_mode))
        st = fpkg_install_fpkg(ctx, argv[0]);
    else
        st = fpkg_install_pkg(ctx, argv[0]);
    if (st != FPKG_OK) {
        if (st == FPKG_ERR_NOT_FOUND)
            ui_error("Could not find %s package", argv[0]);
        else if (exists && S_ISDIR(sb.st_mode) && st == FPKG_ERR_INVALID_PACKAGE)
            ui_error("Could not install %s: not a package directory (missing fpkg.json or payload)", argv[0]);
        else
            ui_error("Could not install %s: %s", argv[0], fpkg_strerror(st));
        return 1;
    }
    ui_ok("Successfully installed: %s", argv[0]);
    return 0;
}

static int cmd_remove(fpkg_ctx_t *ctx, int argc, char **argv) {
    if (argc < 1) { ui_error("usage: FPKG %s", cmd_usage("remove")); return 2; }
    if (!fpkg_is_installed(ctx, argv[0])) {
        ui_error("Could not find %s package", argv[0]);
        return 1;
    }
    if (!g_opts->yes && !ui_confirm("Are you sure you wish to uninstall package(s): %s?", argv[0])) {
        ui_info("Uninstall cancelled");
        return 0;
    }
    fpkg_status_t st = fpkg_remove(ctx, argv[0]);
    if (st != FPKG_OK) {
        if (st == FPKG_ERR_NOT_FOUND)
            ui_error("Could not find %s package", argv[0]);
        else
            ui_error("Could not uninstall %s: %s", argv[0], fpkg_strerror(st));
        return 1;
    }
    ui_ok("Successfully uninstalled: %s", argv[0]);
    return 0;
}

static int cmd_list(fpkg_ctx_t *ctx, int argc, char **argv) {
    (void)argv;
    (void)argc;
    size_t n = 0;
    fpkg_status_t st = fpkg_list(ctx, NULL, 0, &n);
    if (st != FPKG_OK) { ui_error("Could not list packages: %s", fpkg_strerror(st)); return 1; }
    if (!n) { ui_info("No packages installed"); return 0; }

    fpkg_pkg_info_t *pkgs = malloc(sizeof(*pkgs) * n);
    if (!pkgs) { ui_error("Out of memory"); return 1; }
    st = fpkg_list(ctx, pkgs, n, &n);
    if (st != FPKG_OK) { free(pkgs); ui_error("Could not list packages: %s", fpkg_strerror(st)); return 1; }

    fpkg_repo_t repo;
    int have_repo = fpkg_repo_load(ctx, &repo) == FPKG_OK;

    if (!have_repo) {
        for (size_t i = 0; i < n; i++)
            ui_out("%s %s%s", pkgs[i].name, pkgs[i].version,
                   strcmp(pkgs[i].type, "native") ? " [appimage]" : "");
    } else {
        size_t rows = n * 4;
        const char **cells = malloc(sizeof(*cells) * rows);
        if (!cells) { free(pkgs); fpkg_repo_free(&repo); ui_error("Out of memory"); return 1; }
        size_t k = 0;
        for (size_t i = 0; i < n; i++) {
            cells[k++] = pkgs[i].name;
            cells[k++] = pkgs[i].version;
            const fpkg_repo_pkg_t *rp = fpkg_repo_find(&repo, pkgs[i].name);
            cells[k++] = (rp && fpkg_version_compare(rp->version, pkgs[i].version) > 0)
                         ? rp->version : "-";
            cells[k++] = pkgs[i].type[0] ? pkgs[i].type : "native";
        }
        ui_table(4, cells, n);
        free(cells);
        fpkg_repo_free(&repo);
    }
    fpkg_free_pkg_list(pkgs);
    return 0;
}

static int cmd_info(fpkg_ctx_t *ctx, int argc, char **argv) {
    if (argc < 1) { ui_error("usage: FPKG %s", cmd_usage("info")); return 2; }
    fpkg_pkg_info_t info;
    char **files;
    size_t count;
    fpkg_status_t st = fpkg_info(ctx, argv[0], &info, &files, &count);
    if (st != FPKG_OK) {
        if (st == FPKG_ERR_NOT_FOUND)
            ui_error("Could not find %s package", argv[0]);
        else
            ui_error("Could not show info for %s: %s", argv[0], fpkg_strerror(st));
        return 1;
    }
    ui_field("name", info.name);
    ui_field("version", info.version);
    ui_field("type", info.type[0] ? info.type : "native");
    ui_field("deps", info.deps[0] ? info.deps : "-");
    ui_field("checksum", info.checksum[0] ? info.checksum : "-");
    ui_fieldf("files", "%zu", count);
    for (size_t i = 0; i < count; i++)
        ui_out("  %s", files[i]);
    fpkg_free_filelist(files, count);
    return 0;
}

static int cmd_fetch(fpkg_ctx_t *ctx, int argc, char **argv) {
    if (argc < 1) { ui_error("usage: FPKG %s", cmd_usage("fetch")); return 2; }
    char path[600];
    fpkg_status_t st = fpkg_fetch(ctx, argv[0], path, sizeof(path));
    if (st != FPKG_OK) {
        if (st == FPKG_ERR_NOT_FOUND)
            ui_error("Could not find %s package", argv[0]);
        else
            ui_error("Could not fetch %s: %s", argv[0], fpkg_strerror(st));
        return 1;
    }
    ui_ok("Downloaded: %s", path);
    return 0;
}

static int cmd_search(fpkg_ctx_t *ctx, int argc, char **argv) {
    (void)argc;
    const char *q = argv[0];
    fpkg_repo_t repo;
    fpkg_status_t st = fpkg_repo_load(ctx, &repo);
    if (st != FPKG_OK) {
        if (!ctx->repo[0])
            ui_error("Could not search repository: %s (set FPKG_REPO)", fpkg_strerror(st));
        else
            ui_error("Could not search repository (%s): %s", ctx->repo, fpkg_strerror(st));
        return 1;
    }

    size_t cap = repo.count, k = 0;
    const fpkg_repo_pkg_t **match = malloc(sizeof(*match) * (cap ? cap : 1));
    if (!match) { fpkg_repo_free(&repo); ui_error("Out of memory"); return 1; }

    for (size_t i = 0; i < repo.count; i++) {
        if (!q || !q[0] || strcasestr(repo.pkgs[i].name, q))
            match[k++] = &repo.pkgs[i];
    }
    if (!k) { ui_info("No packages match"); free(match); fpkg_repo_free(&repo); return 0; }

    for (size_t i = 0; i < k; i++)
        ui_out("%s %s", match[i]->name, match[i]->version);
    free(match);
    fpkg_repo_free(&repo);
    return 0;
}

static int cmd_show(fpkg_ctx_t *ctx, int argc, char **argv) {
    if (argc < 1) { ui_error("usage: FPKG %s", cmd_usage("show")); return 2; }
    fpkg_repo_t repo;
    fpkg_status_t st = fpkg_repo_load(ctx, &repo);
    if (st != FPKG_OK) {
        if (!ctx->repo[0])
            ui_error("Could not load repository: %s (set FPKG_REPO)", fpkg_strerror(st));
        else
            ui_error("Could not load repository (%s): %s", ctx->repo, fpkg_strerror(st));
        return 1;
    }
    const fpkg_repo_pkg_t *rp = fpkg_repo_find(&repo, argv[0]);
    if (!rp) { ui_error("Could not find %s package", argv[0]); fpkg_repo_free(&repo); return 1; }
    ui_field("name", rp->name);
    ui_field("version", rp->version);
    ui_field("url", rp->url);
    ui_field("checksum", rp->checksum);
    fpkg_repo_free(&repo);
    return 0;
}

static int cmd_update(fpkg_ctx_t *ctx, int argc, char **argv) {
    (void)argc;
    (void)argv;
    size_t n = 0;
    fpkg_status_t st = fpkg_update(ctx, NULL, 0, &n);
    if (st != FPKG_OK) { ui_error("Could not check for updates: %s", fpkg_strerror(st)); return 1; }
    if (!n) { ui_ok("No updates available"); return 0; }

    fpkg_pkg_info_t *up = malloc(sizeof(*up) * n);
    if (!up) { ui_error("Out of memory"); return 1; }
    st = fpkg_update(ctx, up, n, &n);
    if (st != FPKG_OK) { free(up); ui_error("Could not check for updates: %s", fpkg_strerror(st)); return 1; }
    for (size_t i = 0; i < n; i++)
        ui_info("Update available: %s %s", up[i].name, up[i].version);
    fpkg_free_pkg_list(up);
    return 0;
}

static int cmd_upgrade(fpkg_ctx_t *ctx, int argc, char **argv) {
    (void)argc;
    (void)argv;
    fpkg_status_t st = fpkg_upgrade(ctx);
    if (st != FPKG_OK) { ui_error("Could not upgrade packages: %s", fpkg_strerror(st)); return 1; }
    ui_ok("All packages up to date");
    return 0;
}

static int cmd_help(fpkg_ctx_t *ctx, int argc, char **argv) {
    (void)ctx;
    cli_help(argc ? argv[0] : NULL);
    return 0;
}

typedef struct {
    const char *name;
    const char *usage;
    const char *desc;
    int min_args;
    int needs_db;
    int (*run)(fpkg_ctx_t *, int, char **);
} cli_cmd_t;

static const cli_cmd_t commands[] = {
    { "install", "install <file>.fpkg|<dir>|<package>", "install a local package or one from the repo", 1, 1, cmd_install },
    { "remove",  "remove <package>",              "remove an installed package", 1, 1, cmd_remove },
    { "list",    "list",                          "list installed packages", 0, 0, cmd_list },
    { "info",    "info <package>",                "show details of an installed package", 1, 0, cmd_info },
    { "fetch",   "fetch <package>",               "download a package into the cache", 1, 1, cmd_fetch },
    { "search",  "search [query]",                "search the repository", 0, 0, cmd_search },
    { "show",    "show <package>",                "show repo metadata for a package", 1, 0, cmd_show },
    { "update",  "update",                        "check for available updates", 0, 1, cmd_update },
    { "upgrade", "upgrade",                       "upgrade all installed packages", 0, 1, cmd_upgrade },
    { "help",    "help [command]",                "show help", 0, 0, cmd_help },
    { NULL, NULL, NULL, 0, 0, NULL }
};

static const char *cmd_usage(const char *cmd) {
    for (const cli_cmd_t *c = commands; c->name; c++)
        if (!strcmp(c->name, cmd)) return c->usage;
    return "";
}

void cli_help(const char *cmd) {
    if (cmd) {
        for (const cli_cmd_t *c = commands; c->name; c++) {
            if (!strcmp(c->name, cmd)) {
                ui_out("usage: FPKG %s", c->usage);
                ui_out("%s", c->desc);
                return;
            }
        }
        ui_error("No such command: %s", cmd);
        return;
    }
    printf(
        "FPKG %s\n"
        "Fever package manager for Fever Linux\n\n"
        "Usage: FPKG <command> [options] [args]\n\n"
        "Commands:\n",
        FPKG_VERSION);
    for (const cli_cmd_t *c = commands; c->name; c++)
        printf("  %-10s %s\n", c->name, c->desc);
    printf(
        "\nGlobal options:\n"
        "  -h, --help            show help\n"
        "  -V, --version         show version\n"
        "  -y, --yes             assume yes for prompts\n"
        "  -q, --quiet           suppress informational output\n"
        "      --color[=WHEN]    color output: auto, always, never\n"
        "      --no-color        disable color output\n"
        "\nEnvironment:\n"
        "  FPKG_DB_ROOT=/custom/db/root\n"
        "  FPKG_REPO=/path/to/repo.json or https://host/repo.json\n"
        "                        (default: " FPKG_DEFAULT_REPO ")\n"
        "  FPKG_TEST_MODE=1      bypass root check for sandbox testing\n"
        "  NO_COLOR=1            disable color output\n"
    );
}

int cli_run(fpkg_ctx_t *ctx, const cli_opts_t *opts, int argc, char **argv) {
    g_opts = opts;
    if (argc < 1) { cli_help(NULL); return 0; }
    for (const cli_cmd_t *c = commands; c->name; c++) {
        if (strcmp(c->name, argv[0])) continue;
        if (argc - 1 < c->min_args) {
            ui_error("usage: FPKG %s", c->usage);
            return 2;
        }
        if (c->needs_db) {
            fpkg_status_t st = fpkg_open_db(ctx);
            if (st != FPKG_OK) {
                ui_error("Could not initialize: %s", fpkg_strerror(st));
                return 1;
            }
        }
        return c->run(ctx, argc - 1, &argv[1]);
    }
    ui_error("Unknown command: %s", argv[0]);
    return 2;
}