# FeverPKG
FeverPKG is a Fever package manager that installs `.fpkg` packages. An `.fpkg` file is a tar archive containing an `fpkg.json` manifest plus a `payload/` directory with the files to install.

# How to use?
```
FPKG install <file.fpkg|<dir>|<package>

FPKG remove <package>

FPKG list

FPKG info <package>

FPKG fetch <package>

FPKG search [query]

FPKG show <package>

FPKG update

FPKG upgrade

FPKG help [command]

FPKG --help

FPKG --version
```
Commands that write to the package database (`install`, `remove`, `fetch`, `update`, `upgrade`) need root. `list`, `info`, `search`, `show` and `help` work as a normal user. For sandbox testing, point `FPKG_DB_ROOT` at a writable directory and set `FPKG_TEST_MODE=1`.

`install` accepts a built `.fpkg` archive, a package name from the repo, or a package directory. A package directory contains an `fpkg.json` manifest plus a `payload/` directory (the examples use `files/`) with the tree to install.
# Options
- `-y, --yes` - assume yes for prompts (e.g. `remove`)
- `-q, --quiet` - suppress informational output
- `--color[=WHEN]` - color output: `auto`, `always`, `never`
- `--no-color` - disable color output (same as `NO_COLOR=1`)
# Environment
- `FPKG_DB_ROOT` - custom database location (default `/var/lib/FPKG`)
- `FPKG_REPO` - package index file or URL (needed for `install <package>`, `fetch`, `update`, `upgrade`, `search`, `show`)
- `FPKG_TEST_MODE=1` - bypass the root check (for sandbox testing)
- `FPKG_VERBOSE=1` - enable debug logging
- `NO_COLOR=1` - disable color output
# How to install?
You are able to install FeverPKG on Fever Linux via running this command in your terminal:
```
git clone https://github.com/kenraaliskuutteri/FPKG.git
cd FeverPKG
make
```
The build produces the `FPKG` binary. Run it from the checkout with `./FPKG` or install it into your `PATH`.
Bash completion is available via:
```
source tools/completion.bash
```
Current version is not yet for use. (Testing Phase)
More options will be soon available.

# Contributing to FeverPKG
As we maintain our project Free & Open-source. We are allowing contributions to be made!
For those who may not know Contributions work. Let us explain shortly on how to make your very own contribution to FeverPKG

### Forking FeverPKG
To start creating your very own contribution, the very first thing you will wish to do is Fork the project, which you can do from the "Forks" button ontop of the description of the project. After forking, you may start on doing whatever you wished to do.  

### Sending in your contribution
A big step in this is to compile your own version of FeverPKG before contributing. As this can lead to less buggy releases. After you have succesfully made your own compilation of FeverPKG, making sure everything works. You will get to the next step. Pull requests. After everything is good in your opinion, you may create a pull request to push your version to the main branch of FeverPKG.

### After Pull requesting
After pull requesting. Your contribution may take time to be pushed to the main branch, as we first have to review all the changes, and test it for ourselves too. Happy contributing! ;)
