CFLAGS ?= -O2 -Wall -Wextra

mallocfs: mallocfs.c
	$(CC) $(CFLAGS) $< -o $@ $(shell pkg-config --cflags --libs fuse3)

test: mallocfs
	./test.sh ./mallocfs

clean:
	rm -f mallocfs

.PHONY: test clean
