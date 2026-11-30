CC = gcc
CFLAGS = -Wall -Wextra -O2 -std=c11 -D_DEFAULT_SOURCE -Iinclude -Isrc/backend -Isrc/common
VERSION = Fever-PKG

TARGET = FPKG

SRC = \
src/frontend/main.c \
src/frontend/cli.c \
src/frontend/ui.c \
src/backend/backend.c \
src/backend/install.c \
src/backend/remove.c \
src/backend/list.c \
src/backend/db.c \
src/backend/pkg.c \
src/backend/repo.c \
src/common/fs.c \
src/common/util.c \
src/common/logging.c \
src/common/json.c \
src/common/sha256.c \
src/common/tar.c \

all: $(TARGET)

$(TARGET): $(SRC)
	$(CC) $(CFLAGS) $(SRC) -o $(TARGET)

clean:
	rm -f $(TARGET) feverpkg *.o

.PHONY: all clean
