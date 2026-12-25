#!/usr/bin/env python3
"""Summarize perf_logs/final_before and final_after (median of 3 runs)."""
import re
import statistics
from pathlib import Path

ROOT = Path(__file__).resolve().parent
BEFORE = ROOT / "final_before"
AFTER = ROOT / "final_after"
ROUNDS = (1, 2, 3)


def read(directory, bench, rnd):
    return (directory / f"{bench}.r{rnd}.log").read_text()


def med(values):
    return statistics.median(values)


def collect(bench, extract):
    """extract(text, rnd) -> dict of metric name -> float."""
    before = {r: extract(read(BEFORE, bench, r), r) for r in ROUNDS}
    after = {r: extract(read(AFTER, bench, r), r) for r in ROUNDS}
    keys = list(before[1].keys())
    out = {}
    for k in keys:
        out[k] = (med([before[r][k] for r in ROUNDS]), med([after[r][k] for r in ROUNDS]))
    return out


def add_table(rows, title, higher_is_better=False):
    lines = []
    lines.append(f"### {title}\n")
    lines.append("| Metric | Before | After | Change |")
    lines.append("|---|---:|---:|---:|")
    for label, b, a, unit in rows:
        if a == 0 or b == 0:
            change = "-"
        elif higher_is_better:
            pct = (a / b - 1.0) * 100.0
            change = f"+{pct:.1f}% higher" if pct >= 0 else f"{-pct:.1f}% lower"
        else:
            pct = (1.0 - a / b) * 100.0
            change = f"+{pct:.1f}% faster" if pct >= 0 else f"{-pct:.1f}% slower"
        lines.append(f"| {label} | {b:.2f} {unit} | {a:.2f} {unit} | {change} |")
    lines.append("")
    return "\n".join(lines)


tables = []

# ---- bench_arena ----
def extract_arena(txt, _r):
    d = {}
    for label, pat in [
        ("Single alloc median (64B warm)", r"Single-allocation latency.*?Median\s*:\s*([\d.]+) ns"),
        ("Dirty reset small", r"Small.*?dirty reset =\s*([\d.]+) ns"),
    ]:
        m = re.search(pat, txt, re.S)
        d[label] = float(m.group(1))
    # warm avg for Small/Mixed/Large: each table has Arena(warm) row; capture avg col (2nd numeric after min)
    warm = re.findall(r"Arena \(warm\)\s+║\s+([\d.]+)\s+║\s+([\d.]+)", txt)
    for name, (mn, avg) in zip(["Small", "Mixed", "Large"], warm):
        d[f"Arena warm avg ({name})"] = float(avg)
    return d


rows = []
for k, (b, a) in collect("bench_arena", extract_arena).items():
    rows.append((k, b, a, "µs" if "avg" in k else "ns"))
tables.append(add_table(rows, "Arena allocator (bench_arena)"))


# ---- hash_micro ----
def extract_hash(txt, _r):
    d = {}
    vals = re.findall(r"^(crc32-slice16|crc32c-hw/sw)\s+\d+ B\s+\d+ it\s+([\d.]+) ns/op", txt, re.M)
    # first two are 64B slice16, crc32c; capture 64 and 64KiB separately by order
    crc = re.findall(r"^crc32-slice16\s+(64|65536) B.*?([\d.]+) ns/op", txt, re.M)
    for sz, v in crc:
        d[f"CRC32 IEEE {sz}B"] = float(v)
    crc_c = re.findall(r"^crc32c-hw/sw\s+(64|65536) B.*?([\d.]+) ns/op", txt, re.M)
    for sz, v in crc_c:
        d[f"CRC32C {sz}B"] = float(v)
    m = re.search(r"^murmur3\s+64 B.*?([\d.]+) ns/op", txt, re.M)
    d["MurmurHash3 64B"] = float(m.group(1))
    m = re.search(r"^xxh32\s+64 B.*?([\d.]+) ns/op", txt, re.M)
    d["XXH32 64B"] = float(m.group(1))
    m = re.search(r"djb2\+fnv1a\s+avg\s+([\d.]+) ns", txt)
    d["djb2+fnv1a pair"] = float(m.group(1))
    return d


rows = [(k, b, a, "ns/op") for k, (b, a) in collect("hash_micro", extract_hash).items()]
tables.append(add_table(rows, "Hashing (hash_micro)"))

# ---- dynarray ----
def extract_dynarray(txt, _r):
    d = {}
    for line in txt.splitlines():
        m = re.match(r"^(4|8|24|64)\s+([\d.]+)ns\s+([\d.]+)ns\s+([\d.]+)ns\s+([\d.]+)ns\s+([\d.]+)ns", line)
        if m:
            es = m.group(1)
            for name, v in zip(["push", "pop", "get", "insert-mid", "swap-remove"], m.groups()[1:]):
                d[f"elem {es}B {name}"] = float(v)
    return d


rows = [(k, b, a, "ns") for k, (b, a) in collect("dynarray_micro", extract_dynarray).items()]
tables.append(add_table(rows, "Dynamic array (dynarray_micro)"))

# ---- heap ----
def extract_heap(txt, _r):
    d = {}
    for line in txt.splitlines():
        m = re.match(r"^(8|64)\s+([\d.]+)ns\s+([\d.]+)ns\s+([\d.]+)ns\s+([\d.]+)ns", line)
        if m:
            es = m.group(1)
            for name, v in zip(["push", "pop", "pushpop", "build"], m.groups()[1:]):
                d[f"elem {es}B {name}"] = float(v)
    return d


rows = [(k, b, a, "ns") for k, (b, a) in collect("heap_micro", extract_heap).items()]
tables.append(add_table(rows, "Binary heap (heap_micro)"))

# ---- map ----
def extract_map(txt, _r):
    d = {}
    for line in txt.splitlines():
        m = re.match(r"\s*(.+?)\s*:\s*([\d.]+) ns/op", line)
        if m:
            d[m.group(1).strip()] = float(m.group(2))
    return d


rows = [(k, b, a, "ns/op") for k, (b, a) in collect("map_micro", extract_map).items()]
tables.append(add_table(rows, "Robin Hood HashMap (map_micro)"))

# ---- swiss ----
def extract_swiss(txt, _r):
    d = {}
    for line in txt.splitlines():
        m = re.match(r"^(int set|int get hit|int get miss|int remove 1/2|int rnd set|int rnd get hit|mixed 50/25/25|str set 100k|str get 100k)\s+([\d.]+)ns\s+([\d.]+)ns", line)
        if m:
            d[m.group(1)] = float(m.group(3))
    return d


rows = [(k, b, a, "ns/op") for k, (b, a) in collect("swiss_micro", extract_swiss).items()]
tables.append(add_table(rows, "SwissMap (swiss_micro, Swiss column)"))

# ---- sort ----
def extract_sort(txt, _r):
    d = {}
    for m in re.finditer(r"^\s+(\S+)\s+qsort\s+([\d.]+)ns vs sol_sort_(\w+)\s+([\d.]+)ns", txt, re.M):
        pat, _q, ty, v = m.groups()
        d[f"sol_sort_{ty} {pat}"] = float(v)
    for m in re.finditer(r"^\s+(\S+)\s+(\S+)\s+qsort\s+([\d.]+)ns vs sol\s+([\d.]+)ns", txt, re.M):
        ty, pat, _q, v = m.groups()
        d[f"sol_qsort {ty} {pat}"] = float(v)
    return d


rows = [(k, b, a, "ns/elem") for k, (b, a) in collect("sort_micro", extract_sort).items()]
tables.append(add_table(rows, "Sorting (sort_micro)"))

# ---- csv ----
def extract_csv(txt, _r):
    d = {}
    m = re.search(r"parse\s*:\s*([\d.]+) ms", txt)
    d["parse 500k rows"] = float(m.group(1))
    m = re.search(r"write\s*:\s*([\d.]+) ms", txt)
    d["write 500k rows"] = float(m.group(1))
    return d


rows = [(k, b, a, "ms") for k, (b, a) in collect("csv_micro", extract_csv).items()]
tables.append(add_table(rows, "CSV parser/writer (csv_micro)"))

# ---- file ----
def extract_file(txt, _r):
    d = {}
    m = re.search(r"readall 128MB\s*:\s*([\d.]+) GB/s", txt)
    d["readall 128MB"] = float(m.group(1))
    m = re.search(r"copy\s+128MB\s*:\s*([\d.]+) GB/s", txt)
    d["copy 128MB"] = float(m.group(1))
    m = re.search(r"basename\+extension pair\s*:\s*([\d.]+) ns", txt)
    d["basename+extension pair"] = float(m.group(1))
    return d


f = collect("file_micro", extract_file)
throughput_rows = [(k, f[k][0], f[k][1], "GB/s") for k in ("readall 128MB", "copy 128MB")]
path_rows = [(k, f[k][0], f[k][1], "ns") for k in ("basename+extension pair",)]
tables.append(add_table(throughput_rows, "File throughput (file_micro -- higher is better)", higher_is_better=True))
tables.append(add_table(path_rows, "File path string ops (file_micro)"))

# ---- filepath walk ----
def extract_walk(txt, _r):
    d = {}
    # capture each section lines for lazy is_dir and count only
    for sec in ["Small tree", "Medium tree", "Large tree", "Flat dir"]:
        m = re.search(rf"--- {sec}.*?dir_walkx \(is_dir\):\s+[\d.]+ ms\s+([\d.]+) ns/entry", txt, re.S)
        if m:
            d[f"{sec} lazy is_dir"] = float(m.group(1))
        m = re.search(rf"--- {sec}.*?dir_walk \(eager\):\s+[\d.]+ ms\s+([\d.]+) ns/entry", txt, re.S)
        if m:
            d[f"{sec} eager"] = float(m.group(1))
    return d


rows = [(k, b, a, "ns/entry") for k, (b, a) in collect("filepath_walk_bench", extract_walk).items()]
tables.append(add_table(rows, "Directory walk (filepath_walk_bench)"))

# ---- strings ----
def extract_strings(txt, _r):
    d = {}
    for line in txt.splitlines():
        m = re.match(r"^(.+?)\s+([\d.]+) ns/op", line)
        if m:
            d[m.group(1).strip()] = float(m.group(2))
    return d


rows = [(k, b, a, "ns/op") for k, (b, a) in collect("strings_micro", extract_strings).items()]
tables.append(add_table(rows, "Strings / similarity / parsing / UTF-8 (strings_micro)"))

# ---- containers ----
def extract_containers(txt, _r):
    d = {}
    for line in txt.splitlines():
        m = re.match(r"^(.+?)\s+([\d.]+) ns/op", line)
        if m:
            d[m.group(1).strip()] = float(m.group(2))
    return d


rows = [(k, b, a, "ns/op") for k, (b, a) in collect("containers_micro", extract_containers).items()]
tables.append(add_table(rows, "Hashset / trie / lists / channels (containers_micro)"))

# ---- math ----
def extract_math(txt, _r):
    d = {}
    for line in txt.splitlines():
        m = re.match(r"^(.+?)\s+([\d.]+) ns/op", line)
        if m:
            d[m.group(1).strip()] = float(m.group(2))
    return d


rows = [(k, b, a, "ns/op") for k, (b, a) in collect("math_micro", extract_math).items()]
tables.append(add_table(rows, "Math / SIMD / matrices (math_micro)"))

# ---- threadpool_micro ----
def extract_tpm(txt, _r):
    d = {}
    for section, prefix in [("pingpong", "pingpong"), ("burst", "burst"), ("mproducers", "mproducers")]:
        idx = txt.find(f"== {section}")
        sub = txt[idx:]
        end = sub.find("\n== ", 5)
        if end != -1:
            sub = sub[:end]
        for w in ["1", "2", "4", "8"]:
            m = re.search(rf"workers={w} :\s*([\d.]+) ns", sub)
            if m:
                d[f"{prefix} workers={w}"] = float(m.group(1))
    for units in ["1", "16", "128", "1024"]:
        m = re.search(rf"^\s+{units}\s+\S+\s+([\d.]+)\s+([\d.]+)\s+([\d.]+)", txt, re.M)
        if m:
            d[f"granular units={units} 8T wall ms"] = float(m.group(3))
    return d


rows = []
for k, (b, a) in collect("threadpool_micro", extract_tpm).items():
    rows.append((k, b, a, "ms" if "wall" in k else "ns"))
tables.append(add_table(rows, "Threadpool micro (threadpool_micro)"))

# ---- threadpool_bench ----
def extract_tpb(txt, _r):
    d = {}
    for th in ["1", "2", "4", "8"]:
        m = re.search(rf"Testing with {th} thread.*?Run 1: ([\d.]+) tasks/sec", txt, re.S)
        if m:
            d[f"throughput {th}T"] = float(m.group(1))
    return d


rows = [(k, b, a, "tasks/s") for k, (b, a) in collect("threadpool_bench", extract_tpb).items()]
tables.append(add_table(rows, "Threadpool end-to-end throughput (threadpool_bench)", higher_is_better=True))

# ---- cache ----
def extract_cache(txt, _r):
    d = {}
    for name in ["ReadHeavy_90_10_InlineVal", "Balanced_50_50_InlineVal", "ReadHeavy_90_10_SlabVal"]:
        m = re.search(rf"{name}\s*: Completed 5000000 ops in ([\d.]+) seconds \(([\d.]+) ops/sec\)", txt)
        if m:
            d[name] = float(m.group(2))
    return d


rows = [(k, b, a, "ops/s") for k, (b, a) in collect("bench_cache", extract_cache).items()]
tables.append(add_table(rows, "Sharded cache throughput (bench_cache, 8 threads)", higher_is_better=True))

# ---- perf stats ----
perf_lines = []
for bench in [
    "bench_arena", "cache_micro", "csv_micro", "dynarray_micro", "file_micro",
    "filepath_walk_bench", "hash_micro", "heap_micro", "map_micro", "swiss_micro",
    "sort_micro", "strings_micro", "containers_micro", "math_micro",
    "threadpool_micro", "threadpool_bench",
]:
    # actual bench cache name is bench_cache
    if bench == "cache_micro":
        bench = "bench_cache"
    pb = BEFORE / f"perf_{bench}.stat"
    pa = AFTER / f"perf_{bench}.stat"
    if not pb.exists() or not pa.exists():
        continue
    def parse_stat(p):
        txt = p.read_text()
        vals = {}
        for key, pat in [
            ("cycles", r"([\d,]+)\s+cycles:u"),
            ("instructions", r"([\d,]+)\s+instructions:u"),
            ("branches", r"([\d,]+)\s+branches:u"),
            ("branch_misses", r"([\d,]+)\s+branch-misses:u"),
            ("cache_misses", r"([\d,]+)\s+cache-misses:u"),
            ("seconds", r"([\d.]+)\s+seconds time elapsed"),
        ]:
            m = re.search(pat, txt)
            if m:
                v = m.group(1).replace(",", "")
                vals[key] = float(v)
        return vals
    bs = parse_stat(pb)
    as_ = parse_stat(pa)
    if not bs or not as_:
        continue
    # use cycles and instructions ratios
    cyc = (bs.get("cycles", 0), as_.get("cycles", 0))
    ins = (bs.get("instructions", 0), as_.get("instructions", 0))
    sec = (bs.get("seconds", 0), as_.get("seconds", 0))
    perf_lines.append(f"| {bench} | {cyc[0]:,.0f} | {cyc[1]:,.0f} | {ins[0]:,.0f} | {ins[1]:,.0f} | {sec[0]:.3f} | {sec[1]:.3f} |")

# Write markdown
doc = []
doc.append("# solidc performance optimization log\n")
doc.append("""## Method

- **Baseline:** pristine `HEAD` (`b4b2009`) built in a temporary git worktree with the
  same `Release` flags (`-O3 -DNDEBUG -g`), same compiler, and the same benchmark sources.
- **After:** current working tree, same benchmark binaries and inputs.
- **Runs:** every benchmark was run three times before and three times after in alternating
  order. Single-threaded harnesses were pinned to CPU 2 with `taskset`; multithreaded
  harnesses (`bench_cache`, `threadpool_*`) ran unpinned. Tables report the median of the
  three runs (lower ns/op is better; higher GB/s / ops/s / tasks/s is better).
- **Perf:** `perf stat` was also run once before and once after for every harness; raw
  counter files are in `perf_logs/final_{before,after}/perf_*.stat` alongside all raw logs.
- `bench_arena`, `map_micro`, `swiss_micro`, `sort_micro`, `csv_micro`, `file_micro`,
  `filepath_walk_bench`, `threadpool_micro` and `threadpool_bench` were already present;
  `strings_micro`, `containers_micro`, and `math_micro` were added to cover the remaining
  library modules.

## Hotspot analysis notes (`perf record` / `perf annotate`)

- **CSV** (`csv_micro`, `-e cycles:u`): `parse_csv_line()` took ~38% and
  `csvwriter_write_row()` ~33% of sampled cycles.  The per-row `fgets()`/`strlen()`
  cycle and per-field quote rescan dominated parse; per-character `fputc()`/`fputs()`
  calls dominated write.  This drove the buffered line reader, single-pass quote
  detection, and buffered writer.
- **SwissMap** (`swiss_micro`): `swiss_get`/`swiss_set` were ~49% of samples.  Lookup
  requires a dependent `ctrl -> slot` load chain, which is why the identity-hashed Robin
  Hood map still wins on sequential integer keys, while string keys favor SwissMap.  The
  slot was reduced from 24 to 16 bytes; key lengths moved to a lazy side table that is
  never written for uniform-length keys, removing a cache-line touch on insert.
- **Cache** (`bench_cache`, 8 threads): `cache_get` (~30%), `cache_put` (~11%) and the
  inline `memcpy` value copy in libc (~24%) dominated; `__vdso_time` was only ~0.2%, so
  the vDSO time call is not worth a correctness-risky cached clock.  A specialized
  inline copy regressed the 512-byte Slab workload versus glibc memcpy and was reverted.
- **Arena** (`bench_arena`): warm allocation throughput already sits near the
  clock/timer measurement floor (single-allocation median ~17 ns includes the timer
  pair); the useful remaining work was the cached head-end field to keep dirty reset on
  the hot cache line.
- **Threadpool** (`threadpool_micro`): burst drain tail and concurrent-producer
  throughput were dominated by global-queue lock handoffs and redundant condvar
  broadcasts; increasing batch pull and suppressing broadcasts when no producer waits
  improved those paths while leaving compute-bound throughput intact.

## Summary tables (median of 3 paired runs)

""")
doc.append("\n".join(tables))
doc.append("## Perf counter snapshots (`perf stat`)\n")
doc.append("| Harness | cycles before | cycles after | instructions before | instructions after | elapsed s before | elapsed s after |")
doc.append("|---|---:|---:|---:|---:|---:|---:|")
doc.extend(perf_lines)
doc.append("\nRaw logs: `perf_logs/final_before/*.log`, `perf_logs/final_after/*.log`.\n")
doc.append("Raw perf stats: `perf_logs/final_before/perf_*.stat`, `perf_logs/final_after/perf_*.stat`.\n")
doc.append("""## Changes by library

- **arena** (`include/arena.h`, `src/arena.c`): cached `head_end` in the Arena hot struct
  and kept hot fields at the front so dirty `arena_reset()` no longer dereferences the
  head block.
- **hash** (`src/hash.c`): runtime-dispatched PCLMULQDQ folding for IEEE CRC-32 on x86
  (with a slice-by-16 table fallback and table tail), keeping bit-identical output for
  every length.
- **heap** (`src/heap.c`): sift-up/sift-down now cache data/scratch/comparator/size
  locals, move the replacement element straight through a hole, and `heap_push()` skips
  one redundant copy.
- **map** (`src/map.c`, `include/map.h`): 32-bit DIB metadata, precomputed load
  threshold (no float divide in `map_set()`), inline default xxhash dispatch, and
  built-in comparator-kind fast paths for the `MapConfig*` macros.
- **swiss_map** (`src/map_swiss.c`): compact 16-byte slots (`key,value`) with a parallel
  key-length side table that stays lazy/untouched for uniform-length key maps (the
  common case), materializing only when a differing key length is inserted.
- **hashset** (`include/hashset.h`): inline default FNV-1a and memcmp equality dispatch,
  integer threshold check instead of double division.
- **trie** (`src/trie.c`): SSE2 16-byte compare for multi-child heap nodes (5..16
  children) in `child_index`.
- **csvparser** (`src/csvparser.c`): buffered 64 KiB line reader replacing `fgets` per
  row, single-allocation row block, hybrid field parsing (no second quote scan unless a
  quote was seen), C-locale whitespace fast checks, fast `line_count` scanning, and a
  buffered CSV writer with chunked quoting.
- **file** (`src/file.c`): larger `copy_file_range()` chunks (16 MiB max) and
  `MADV_HUGEPAGE` hint for large `file_readall()` buffers.
- **filepath** (`src/filepath/filepath_posix.c`, `filepath_string.c`): hoisted path-prefix
  copy out of per-entry walk loops, lighter lazy attribute initialization, bounded-copy
  helpers replacing repeated `snprintf`/`strnlen` work in join/nameonly/extension/split.
- **strings** (`src/cstr.c`, `include/str.h`, `src/strsim.c`, `src/unicode.c`):
  SSE2 first+last-byte filter for `cstr_search`, `strstr` path for long C-string searches
  while keeping memchr scanning for short strings, sparse bigram table for Jaccard
  similarity (eliminates 512 KiB calloc), memchr+bitset Jaro-Winkler matching, uint32
  cosine frequency tables, SSE2 continuation-byte counting and ASCII-block skipping for
  UTF-8 validation/counting.
- **channels** (`src/channels.c`): waiter counters avoid signaling condition variables
  when nobody is waiting.
- **threadpool** (`src/threadpool.c`): `BATCH_SIZE` 64 -> 256 to reduce global-queue
  lock handoffs, and a producer wait counter avoids unconditional `not_full` broadcasts.
- **xtime** (`src/xtime.c`): use `tm_gmtoff` where available instead of a second
  `gmtime_r()` conversion for local offset.
- **flags** (`src/flags.c`): single-pass `TYPE_CHAR` length check.
- **math** (`include/linear_alg.h`): direct SIMD `fmat_batch_transform()` (one output
  allocation, no transpose temporaries) and cache-friendly restricted `fmat_mul()` loops.
- **cache** (`src/cache.c`): benchmarked and analyzed with `perf`; an experimental
  inline-copy specialization regressed the Slab scenario and was reverted (no net
  change; remaining table deltas for cache are run-to-run variance).
- **dynarray** (`include/dynarray.h`, `src/dynarray.c`): benchmarked; an experimental
  fast-copy switch regressed 64-byte pop/swap-remove and was reverted (no net change).
- **sort** (`src/sort.c`): profiled via `sort_micro`; the existing introsort + radix
  paths already beat glibc qsort by 1.2-39x across patterns, so no change was accepted.
- **list/slist** (`src/list.c`, `src/slist.c`): measured in `containers_micro`; changes
  are within allocator noise and no complexity issue was found.
- **str_to_num** (`src/str_to_num.c`): measured in `strings_micro`; integer decimal fast
  paths are already tight (~17-22 ns) and float parsing delegates to correctly-rounded
  `strtod`; no risky fast-float change was accepted.
- **file_sendfile_test**: fixed a pre-existing test deadlock by draining the client socket
  concurrently with the blocking `file_sendfile()` sends.

## Test status

`cd build && ctest --output-on-failure`: **40/40 tests passed**.
""")

(ROOT / "PERF_LOG.md").write_text("\n".join(doc))
print("wrote", ROOT / "PERF_LOG.md")
