# Variable-Size Cache Manager

A C cache simulation backed by one fixed memory pool. `PUT` reserves space for a key and requested size; `GET` reports a hit or miss. The allocator supports first-fit and best-fit placement, while victim selection supports FIFO and clock replacement.

## Build and run

Requires a C compiler with POSIX threads, Make, and the original `cachelab` scaffold, including `cachelab.h`, driver, index/policy helpers, Makefile, and traces. Save the implementation files as `pool.c` and `cache.c`. From the project root:

```sh
make
./cachelab 1024 test_tr/basic.trace 1 -a first -e fifo
./cachelab 1024 test_tr/clock_test.trace 1 -a first -e clock
./cachelab 1024 test_tr/basic.trace 4 -a best -e fifo
```

Arguments are pool bytes, trace path, client count (1–8), allocation policy (`first` or `best`), and eviction policy (`fifo` or `clock`). Both policy flags are required by the supplied driver. One client executes requests in trace order; multiple clients can execute them in a different order.

Provided checks:

```sh
make pool-check
make check
make clean
```
The expected output for ```make check``` will be:
```sh
./tests/pool_check
pool checks passed
python3 tests/check.py
cache checks passed
```

The original build dependencies and traces were not supplied for local execution of this revision; no passing suite or policy benchmark is claimed.

## Architecture

- **`pool.c`:** an address-ordered embedded list describes free and allocated blocks. Searches choose a fitting block; splitting aligns the next header and retains a remainder only if it can form a valid block. Freeing merges with a free successor and predecessor.
- **`cache.c`:** GET looks up a key, updates counters, and sets the reference bit on a hit. PUT rejects impossible sizes before removing an existing value, then retries allocation after evicting victims until space is available.
- **Provided index and policy list:** connect keys to pool allocations and maintain insertion order plus the persistent clock hand. FIFO selects the oldest insertion; clock clears reference bits and advances until it finds an unreferenced candidate.

Occupancy tracks requested payload bytes, excluding headers and unused block capacity. Payload bytes are reserved, not populated with real object data. A GET miss does not fetch or allocate an object.

## My implementation vs. starter scaffold

| My implementation | Provided starter |
| --- | --- |
| `pool.c`: first-fit, best-fit, splitting, allocation, and free/coalescing logic. | Pool initialization, alignment/pointer helpers, inspection, and teardown. |
| `cache.c`: FIFO/clock selection and GET/PUT handlers, including updates and eviction retries. | Event output, `evict_one`, types, parsing, index/policy helpers, driver, thread synchronization, final statistics, build rules, and checks. |

The provided worker protects each complete request; these handlers contain no lock calls.
