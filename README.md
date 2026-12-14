# mtop

**A fast, lightweight Linux process memory monitor written in C++.**

`mtop` is a process memory monitoring utility inspired by [ps_mem](https://github.com/pixelb/ps_mem).

It provides a more meaningful view of how much physical memory processes actually consume by accounting for shared memory, rather than relying solely on Resident Set Size (RSS).

Written in modern C++, `mtop` aims to deliver the accuracy and usefulness of `ps_mem` with significantly better execution speed and a much smaller memory footprint. It also provides an iteractive TUI which looks and behaves like `top`, hence the name. 

The program itself typically uses only around **1 MiB of RAM**.

## Why mtop?

Traditional process monitors often report memory usage using RSS (Resident Set Size). However, RSS can be misleading when multiple processes share memory.

For example, several applications may load the same shared library. RSS counts those shared pages in every process, making the apparent total memory consumption larger than the physical memory actually used.

`ps_mem` addresses this problem by distinguishing private and shared memory and using proportional accounting where supported by the Linux kernel.

`mtop` follows the same general approach, but is implemented in C++ with an emphasis on speed, low memory overhead and efficient process aggregation.

## Memory accounting

Linux exposes detailed process memory statistics through the `/proc` filesystem.

The most useful measurements for understanding real process memory consumption are:

- **Private memory:** Memory belonging exclusively to a process. This includes private anonymous and file-backed pages.
- **Shared memory:** Resident memory shared with other processes.
- **PSS (Proportional Set Size):** Shared memory divided proportionally between the processes that use it.

For example, if two processes share a 10 MiB memory region, each is attributed 5 MiB of that region in its PSS.

This makes PSS a much more useful measure of actual memory consumption than RSS when trying to understand how much memory applications collectively consume.

`mtop` reads `smaps_rollup` for each process to obtain these statistics. It uses PSS to derive the shared portion of memory and accounts separately for huge pages that are not included in the kernel's PSS figure.

It also reads `SwapPss` to provide proportional swap accounting.

## Features

- Interactive, top-like terminal interface.
- Aggregates memory usage by executable.
- Reports private and shared memory separately.
- Uses PSS for proportional shared-memory accounting.
- Handles private and shared HugeTLB memory separately.
- Uses proportional swap accounting through `SwapPss`.
- Batch mode for non-interactive use.
- Lightweight implementation with a typical memory footprint of approximately 1 MiB.

## Performance and implementation

`mtop` is written in C++26 rather than Python.

The implementation is designed to minimise overhead when enumerating processes and parsing kernel memory statistics.

Some of the techniques used include:

- Direct access to `/proc`, without spawning external processes.
- Efficient parsing of `smaps_rollup` using string views.
- Minimal temporary string allocation.
- Fixed-size buffers for reading process information.
- Compile-time hashing for efficient recognition of memory-statistic fields.
- Efficient hash-based aggregation of processes.
- A lightweight terminal interface.

The result is a utility designed to be fast and unobtrusive, even when monitoring systems with many running processes.

## Usage

Start the interactive monitor:

```bash
mtop
```

For complete process visibility, run with root privileges:

```bash
sudo mtop
```

Run once and exit (batch mode):

```bash
mtop --batch
```

Or:

```bash
mtop -b
```

Press `q` to quit the interactive interface.

Use `--help` to see the available command-line options:

```bash
mtop --help
```

## Permissions

`mtop` reads process information from the Linux `/proc` filesystem.

Access to process information is subject to the system's permissions and security configuration. Without sufficient privileges, some processes may not be visible or their memory statistics may not be accessible.

Running as root provides the most complete view.

## Building from source

### Requirements

- Linux
- C++26-compatible compiler
- CMake 3.16 or later
- Git
- Build tools

The build currently uses CMake FetchContent to retrieve its third-party dependencies:

- [CLI11](https://github.com/CLIUtils/CLI11)
- [fmt](https://github.com/fmtlib/fmt)
- [unordered_dense](https://github.com/martinus/unordered_dense)
- [termbox2](https://github.com/termbox/termbox2)

### Build

Clone the repository:

```bash
git clone https://github.com/oschonrock/mtop.git
cd mtop
```

Configure and compile:

```bash
cmake -B build -S . -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
```

The resulting executable is:

```bash
./build/mtop
```

## Inspiration

`mtop` is inspired by [ps_mem](https://github.com/pixelb/ps_mem), by Pádraig Brady.

The project builds on the same important insight: understanding real application memory consumption requires accounting for shared memory, rather than simply adding up the RSS values of individual processes.

`mtop` is an independent C++ implementation with its own approach to process enumeration, memory-statistic parsing, aggregation and terminal presentation.

## Licence

See [LICENSE](LICENSE).
