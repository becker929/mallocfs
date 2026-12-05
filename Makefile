CFLAGS ?= -O2 -Wall -Wextra

mallocfs: mallocfs.c
	$(CC) $(CFLAGS) $< -o $@ $(shell pkg-config --cflags --libs fuse3)

clean:
	rm -f mallocfs
