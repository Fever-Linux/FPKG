# How to fpkg: Converting `.tar` to `.fpkg`

An `.fpkg` package for FeverPKG is an uncompressed `.tar` archive containing two entries at its root:

```text
package-version.fpkg
├── fpkg.json       # Package manifest (name, version, prefix, dependencies)
└── payload/        # Filesystem tree installed onto "prefix" (usually "/")
```

---

## Method 1: Packaging from Source Code (`make` / `cmake` / `meson`)

Use `DESTDIR` during installation so the build system populates your `payload/` directory instead of installing files onto your host system.

### 1. Extract and Compile
```bash
tar -xf myapp-1.2.0.tar.xz
cd myapp-1.2.0
./configure --prefix=/usr
make -j\$(nproc)
```

### 2. Install into Staging `payload/`
```bash
mkdir -p /tmp/pkg-build/payload
make DESTDIR=/tmp/pkg-build/payload install
```

* **CMake:** `DESTDIR=/tmp/pkg-build/payload cmake --install build`
* **Meson:** `DESTDIR=/tmp/pkg-build/payload meson install -C build`

### 3. Create `fpkg.json`
```bash
cat << 'EOF' > /tmp/pkg-build/fpkg.json
{
  "name": "myapp",
  "version": "1.2.0",
  "prefix": "/",
  "deps": [],
  "description": "Short description of myapp"
}
EOF
```

### 4. Build the `.fpkg` Archive
```bash
tar -cf myapp-1.2.0.fpkg -C /tmp/pkg-build fpkg.json payload
```

---

## Method 2: Packaging a Prebuilt Binary Tarball

If you have a precompiled release tarball (such as `tool-linux-x86_64.tar.gz`) containing a standalone binary or prebuilt folders:

### 1. Extract Binary into `payload/usr/bin`
```bash
mkdir -p /tmp/pkg-build/payload/usr/bin
tar -xf tool-linux-x86_64.tar.gz -C /tmp/pkg-build/payload/usr/bin
chmod +x /tmp/pkg-build/payload/usr/bin/*
```

### 2. Create `fpkg.json` and Pack
```bash
cat << 'EOF' > /tmp/pkg-build/fpkg.json
{
  "name": "tool",
  "version": "1.0.0",
  "prefix": "/",
  "deps": [],
  "description": "Prebuilt CLI utility"
}
EOF

tar -cf tool-1.0.0.fpkg -C /tmp/pkg-build fpkg.json payload
```

---

## Verification & Testing

1. **Check the archive layout** (make sure `fpkg.json` and `payload/` are at the top level, not nested inside an extra directory):
   ```bash
   tar -tf myapp-1.2.0.fpkg | head -n 10
   ```
2. **Test local installation:**
   ```bash
   sudo FPKG install ./myapp-1.2.0.fpkg
   ```
3. **Submitting package:** Submit your finished file to the email address: keneraaliskuutteri@gmail.com. In the same email, make sure the title includes a [PACKAGE 64BIT] in the title, and provide a link to your git repository or any repository that you maintain your code in. This is to make sure that the code doesn't contain any suspicious items inside, such as malware.
