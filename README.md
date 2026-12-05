# mallocfs

> "I should write a file system"
> "Why, malloc exists"
> "Everything in RAM? At today's prices?"

A FUSE filesystem where every inode is a `malloc`'d struct and every file is a `realloc`'d buffer.
Persistence is handled by a 100 GB swapfile. It is 100% memory-safe\* and zero-copy\*\*.

\* It is stored safely in memory.
\*\* After the copy.

## Build

Needs Linux, gcc, and FUSE 3 headers.

```sh
sudo apt install libfuse3-dev fuse3   # Debian/Ubuntu
make
```

## Run

```sh
mkdir -p /tmp/malloc
./mallocfs /tmp/malloc          # add -f to stay in the foreground
echo "durable" > /tmp/malloc/important.txt
df -h /tmp/malloc               # 4 EiB free. Trust me.
fusermount3 -u /tmp/malloc      # also deletes everything
```

## Enterprise Persistence Tier

```sh
sudo ./enterprise-persistence.sh 100G
```

This creates a swapfile, turns on `vm.overcommit_memory=1`, and sets swappiness to 100.
Those sysctls are system-wide and last until reboot. Read the script before running it.
Undo with `sudo swapoff /mallocfs.swap && sudo rm /mallocfs.swap`.

## Feature matrix

| Feature | ext4 | mallocfs |
|---|---|---|
| Journaling | yes | `fsync()` returns 0 |
| Crash recovery | yes | no crashes are recovered from |
| Directory index | HTree | linked list, O(1) insert |
| Free space | finite | 4 EiB (reported) |
| TRIM | yes | `free()` |
| Concurrency | yes | `-s` |
| Survives reboot | yes | lol |

## Known limitations

- Unmounting, crashing, or the OOM killer is `rm -rf`.
- No symlinks, hard links, xattrs, or permissions checks.
- Do not put anything here you want to see again.
