# mtop

**An interactive, lightweight Linux process memory monitor written in C++.**

`mtop` is a `top`-style process memory monitor inspired by [ps_mem](https://github.com/pixelb/ps_mem).

Unlike `ps_mem`, which produces a static text report, `mtop` provides a full interactive terminal user interface (TUI), making it easy to explore process memory usage in real time.  But it still has a "batch mode" with `-b` if you want to `grep` the output or similar.

It combines more meaningful memory accounting using PSS (Proportional Set Size) with an efficient, keyboard-driven interface familiar to users of `top`.

Written in modern C++, `mtop` is designed to be fast and lightweight, typically using only around **1 MiB of RAM**.

The name says it all: **memory top**.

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

- **Interactive TUI:** A proper terminal interface inspired by `top`, rather than a static stdout report.
- **Live process overview:** Explore process memory usage in an interactive, continuously updated display.
- **Meaningful memory accounting:** Uses PSS to account proportionally for shared memory.
- **Private and shared memory:** Separates memory usage into useful categories.
- **Huge page accounting:** Handles private and shared HugeTLB memory separately.
- **Proportional swap accounting:** Uses `SwapPss`.
- **Process aggregation:** Groups memory usage by executable.
- **Batch mode:** Supports non-interactive output for scripting.
- **Lightweight:** Approximately 1 MiB of runtime memory usage.
- **Fast:** Native C++ implementation with efficient `/proc` parsing and aggregation.


## Installation

### Arch Linux

`mtop` is available in the Arch User Repository (AUR) as **[`mtop-memory`](https://aur.archlinux.org/packages/mtop-memory)**.

Using an AUR helper:

```bash
yay -S mtop-memory
```

Or build and install manually:

```bash
git clone https://aur.archlinux.org/mtop-memory.git
cd mtop-memory
makepkg -si
```

### Other Linux distributions

You can build `mtop` from source using CMake. See the build instructions below.

## Performance and implementation

`mtop` is written in C++20 rather than Python.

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
- C++20-compatible compiler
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
