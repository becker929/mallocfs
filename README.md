# mallocfs

> "I should write a file system"
>
> "Why, malloc exists"
>
> "Everything in RAM? At today's prices?"

mallocfs is a filesystem made of `malloc`. Every inode is a `malloc`'d struct. Every file is a `realloc`'d buffer. Persistence is handled by a 100 GB swapfile.

It is 100% memory-safe\* and zero-copy\*\*.

\* It is stored safely in memory.
\*\* After the copy.

Unfamiliar terms are defined in the [glossary](#glossary).

## Demo

```console
$ ./mallocfs /tmp/malloc
$ echo "durable" > /tmp/malloc/important.txt
$ cat /tmp/malloc/important.txt
durable
$ df -h /tmp/malloc
Filesystem      Size  Used Avail Use% Mounted on
mallocfs        4.0E     0  4.0E   0% /tmp/malloc
$ fusermount3 -u /tmp/malloc
$ ls /tmp/malloc
$
```

The 4.0 exabytes are hardcoded. Real capacity is your RAM plus your swap.

## Build

You need Linux, a C compiler, and FUSE 3 headers.

```sh
sudo apt install libfuse3-dev fuse3   # Debian/Ubuntu
make
make test
```

## Run

```sh
mkdir -p /tmp/malloc
./mallocfs /tmp/malloc
```

Add `-f` to keep it in the foreground. Unmount with `fusermount3 -u /tmp/malloc`. Unmounting deletes everything.

## Enterprise Persistence Tier

```sh
sudo ./enterprise-persistence.sh 100G
```

Read the script before you run it. It creates a swapfile at `/mallocfs.swap`. It also sets `vm.overcommit_memory=1` and `vm.swappiness=100`. Both settings are system-wide and last until reboot.

To undo it:

```sh
sudo swapoff /mallocfs.swap && sudo rm /mallocfs.swap
```

## Feature matrix

| Feature | ext4 | mallocfs |
|---|---|---|
| Journaling | yes | `fsync()` returns 0 |
| Crash recovery | yes | no |
| Directory index | HTree | linked list, O(1) insert |
| Free space | finite | 4 EiB (reported) |
| TRIM | yes | `free()` |
| Concurrency | yes | `-s` |
| Survives reboot | yes | no |
| Lines of code | tens of thousands | ~220 |

## Known limitations

- Unmounting, crashing, or the OOM killer acts as `rm -rf`.
- There are no symlinks, hard links, or extended attributes.
- Nothing checks permissions.
- It runs single-threaded.
- Do not store anything here that you want to see again.

## Is this useful?

No. Linux already ships `tmpfs`, which does this properly. Use that.

## License

MIT. See [LICENSE](LICENSE). The warranty disclaimer is sincere.

## Glossary

- **FUSE**: Filesystem in Userspace. It lets an ordinary program act as a filesystem.
- **inode**: The record a filesystem keeps for one file or directory.
- **malloc / realloc / free**: The C functions that request, resize, and return memory.
- **Swap**: Disk space the kernel uses when RAM runs out. It is slow.
- **Overcommit**: The kernel promising more memory than exists. Mode 1 means it never refuses.
- **Swappiness**: How eagerly the kernel moves memory to swap. The scale runs 0 to 200.
- **fsync**: A request to flush a file to stable storage. Here it does nothing.
- **Journaling**: Logging changes before making them, so a crash is recoverable.
- **OOM killer**: The kernel process that ends programs when memory is exhausted.
- **TRIM**: Telling a drive which blocks are no longer in use.
- **tmpfs**: The real in-memory filesystem built into Linux.
- **EiB**: Exbibyte. 2^60 bytes, about a million terabytes.
