# FeverPKG Roadmap

## Current state (as of this doc)

Working:
- CLI: `install`, `remove`, `list`, `info`, `fetch`, `search`, `show`, `update`, `upgrade`, `help`, `--help`, `--version`
- Global options: `-y/--yes`, `-q/--quiet`, `--color[=WHEN]`, `--no-color`, `NO_COLOR`
- Frontend split into `main.c` (options + init), `cli.c` (command table + dispatch), `ui.c` (status/ok/warn/error tags, tables, confirm prompt, banner, color handling)
- Backend library: init, install, remove, list, info, update, upgrade, fetch, all backed by a flat-file db under `FPKG_DB_ROOT`
- Local installs from a `.fpkg` archive or from a package directory (`fpkg.json` + `payload/`, or `files/` in the examples)
- `.fpkg` format: tar archive containing `fpkg.json` (name, version, prefix, deps, optional payload checksum) + `payload/`
- In-tree tar reader (`src/common/tar.c`): ustar, GNU longname, PAX, symlinks/hardlinks, path-traversal rejection
- In-tree JSON parser (`src/common/json.c`) and SHA-256 (`src/common/sha256.c`)
- Repo/index support: local file or URL (`FPKG_REPO`), multi-version entries, `repo_download` picks the newest version, whole-fpkg sha256 verified after download
- Dependency resolution with depth guard; payload checksum verified at install time
- File conflict detection (own old files skipped), rollback on failure, temp dir cleanup
- `flock`-based locking serializes concurrent installs/removes

- `FPKG_TEST_MODE=1` bypasses the root check for sandbox testing

Not implemented:
- No package signing / signature verification (only sha256)
- No transactional upgrade of a single package (upgrade is install-new-filelist over old)
- `tools/completion.bash` is new; no zsh/fish completions yet
- `fpkg-tester` in the repo root is a stale prebuilt binary; `tools/fpkg_tester/fpkg_tester.cpp` cannot be rebuilt (missing tooling) and has a known bug

## Next steps, in order

### 1. Concurrency hardening
The one-off `init: I/O error` seen during the first concurrent-install race test was never reproduced, but worth revisiting: make `db_init`/lock creation atomic and add a stress test (`tools/` script that fires N parallel installs at the same clean db and asserts all exit clean).

### 2. Package signing
Add ed25519 signatures to the repo index and `.fpkg` manifests, verified before extraction. This extracts tarballs into system paths as root; sha256 only guarantees integrity, not authenticity.

### 3. Single-package upgrade (`upgrade <pkg>`)
`fpkg_upgrade` is all-or-nothing; support upgrading one package (with conflict re-check against everything else installed).

### 4. Package hosting
A static file host (GitHub Releases, plain nginx, S3) serving the index plus `.fpkg` files is enough for v1.0. A dynamic server only becomes necessary later for package submission or usage stats.

### 5. Base package set
Ship a handful of real packages (vim, etc.) through the new repo once hosting exists, as a real end-to-end test of the whole pipeline.

### 6. Fix or drop `fpkg-tester`
The prebuilt binary is stale and the source can't build in this environment. Either repair `tools/fpkg_tester/fpkg_tester.cpp` or remove both from the repo.
