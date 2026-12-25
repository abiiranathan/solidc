# solidc performance optimization log

## Method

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


### Arena allocator (bench_arena)

| Metric | Before | After | Change |
|---|---:|---:|---:|
| Single alloc median (64B warm) | 17.00 ns | 17.00 ns | +0.0% faster |
| Dirty reset small | 19.22 ns | 18.31 ns | +4.7% faster |
| Arena warm avg (Small) | 24.82 µs | 24.72 µs | +0.4% faster |
| Arena warm avg (Mixed) | 26.38 µs | 25.67 µs | +2.7% faster |
| Arena warm avg (Large) | 30.86 µs | 30.63 µs | +0.7% faster |

### Hashing (hash_micro)

| Metric | Before | After | Change |
|---|---:|---:|---:|
| CRC32 IEEE 64B | 26.30 ns/op | 9.90 ns/op | +62.4% faster |
| CRC32 IEEE 65536B | 26305.20 ns/op | 3239.50 ns/op | +87.7% faster |
| CRC32C 64B | 6.50 ns/op | 6.40 ns/op | +1.5% faster |
| CRC32C 65536B | 6529.30 ns/op | 6662.30 ns/op | 2.0% slower |
| MurmurHash3 64B | 32.60 ns/op | 32.90 ns/op | 0.9% slower |
| XXH32 64B | 14.20 ns/op | 14.20 ns/op | +0.0% faster |
| djb2+fnv1a pair | 3.40 ns/op | 3.50 ns/op | 2.9% slower |

### Dynamic array (dynarray_micro)

| Metric | Before | After | Change |
|---|---:|---:|---:|
| elem 4B push | 14.10 ns | 13.50 ns | +4.3% faster |
| elem 4B pop | 5.30 ns | 4.90 ns | +7.5% faster |
| elem 4B get | 1.50 ns | 1.50 ns | +0.0% faster |
| elem 4B insert-mid | 23955.60 ns | 24230.40 ns | 1.1% slower |
| elem 4B swap-remove | 3.50 ns | 3.70 ns | 5.7% slower |
| elem 8B push | 14.80 ns | 14.90 ns | 0.7% slower |
| elem 8B pop | 4.70 ns | 4.70 ns | +0.0% faster |
| elem 8B get | 1.40 ns | 1.60 ns | 14.3% slower |
| elem 8B insert-mid | 47461.90 ns | 47697.50 ns | 0.5% slower |
| elem 8B swap-remove | 3.40 ns | 3.50 ns | 2.9% slower |
| elem 24B push | 18.50 ns | 19.20 ns | 3.8% slower |
| elem 24B pop | 5.80 ns | 5.80 ns | +0.0% faster |
| elem 24B get | 1.50 ns | 1.50 ns | +0.0% faster |
| elem 24B insert-mid | 162306.30 ns | 167533.20 ns | 3.2% slower |
| elem 24B swap-remove | 3.20 ns | 3.20 ns | +0.0% faster |
| elem 64B push | 29.50 ns | 29.60 ns | 0.3% slower |
| elem 64B pop | 9.50 ns | 10.40 ns | 9.5% slower |
| elem 64B get | 1.50 ns | 1.40 ns | +6.7% faster |
| elem 64B insert-mid | 942021.90 ns | 936250.30 ns | +0.6% faster |
| elem 64B swap-remove | 5.90 ns | 6.00 ns | 1.7% slower |

### Binary heap (heap_micro)

| Metric | Before | After | Change |
|---|---:|---:|---:|
| elem 8B push | 15.00 ns | 12.80 ns | +14.7% faster |
| elem 8B pop | 178.60 ns | 170.20 ns | +4.7% faster |
| elem 8B pushpop | 191.10 ns | 182.60 ns | +4.4% faster |
| elem 8B build | 19.90 ns | 16.30 ns | +18.1% faster |
| elem 64B push | 33.50 ns | 30.20 ns | +9.9% faster |
| elem 64B pop | 210.50 ns | 188.80 ns | +10.3% faster |
| elem 64B pushpop | 221.70 ns | 193.50 ns | +12.7% faster |
| elem 64B build | 59.10 ns | 49.90 ns | +15.6% faster |

### Robin Hood HashMap (map_micro)

| Metric | Before | After | Change |
|---|---:|---:|---:|
| int set | 47.60 ns/op | 42.60 ns/op | +10.5% faster |
| int get (hit) | 11.50 ns/op | 11.60 ns/op | 0.9% slower |
| int get (miss) | 10.60 ns/op | 9.10 ns/op | +14.2% faster |
| int remove 1/2 | 15.20 ns/op | 14.20 ns/op | +6.6% faster |
| mixed 50/25/25 | 55.80 ns/op | 48.80 ns/op | +12.5% faster |
| str set 100k | 77.40 ns/op | 64.30 ns/op | +16.9% faster |
| str get 100k | 78.30 ns/op | 79.10 ns/op | 1.0% slower |

### SwissMap (swiss_micro, Swiss column)

| Metric | Before | After | Change |
|---|---:|---:|---:|
| int set | 169.50 ns/op | 161.30 ns/op | +4.8% faster |
| int get hit | 156.40 ns/op | 156.90 ns/op | 0.3% slower |
| int get miss | 70.40 ns/op | 55.10 ns/op | +21.7% faster |
| int remove 1/2 | 190.70 ns/op | 172.10 ns/op | +9.8% faster |
| int rnd set | 223.50 ns/op | 172.80 ns/op | +22.7% faster |
| int rnd get hit | 168.00 ns/op | 165.40 ns/op | +1.5% faster |
| mixed 50/25/25 | 157.80 ns/op | 110.60 ns/op | +29.9% faster |
| str set 100k | 76.70 ns/op | 74.40 ns/op | +3.0% faster |
| str get 100k | 75.60 ns/op | 71.00 ns/op | +6.1% faster |

### Sorting (sort_micro)

| Metric | Before | After | Change |
|---|---:|---:|---:|
| sol_sort_i32 random | 8.61 ns/elem | 8.39 ns/elem | +2.6% faster |
| sol_sort_i32 sorted | 1.56 ns/elem | 1.49 ns/elem | +4.5% faster |
| sol_sort_i32 reverse | 1.12 ns/elem | 1.12 ns/elem | +0.0% faster |
| sol_sort_i32 all-equal | 1.66 ns/elem | 1.60 ns/elem | +3.6% faster |
| sol_sort_i32 few-uniq | 4.02 ns/elem | 4.08 ns/elem | 1.5% slower |
| sol_sort_i64 random | 21.33 ns/elem | 20.67 ns/elem | +3.1% faster |
| sol_sort_i64 sorted | 1.18 ns/elem | 1.13 ns/elem | +4.2% faster |
| sol_sort_i64 reverse | 1.49 ns/elem | 1.55 ns/elem | 4.0% slower |
| sol_sort_i64 all-equal | 1.18 ns/elem | 1.23 ns/elem | 4.2% slower |
| sol_sort_i64 few-uniq | 7.85 ns/elem | 7.94 ns/elem | 1.1% slower |
| sol_sort_f64 random | 17.64 ns/elem | 16.76 ns/elem | +5.0% faster |
| sol_sort_f64 sorted | 1.96 ns/elem | 2.05 ns/elem | 4.6% slower |
| sol_sort_f64 reverse | 2.21 ns/elem | 2.07 ns/elem | +6.3% faster |
| sol_sort_f64 all-equal | 1.90 ns/elem | 1.88 ns/elem | +1.1% faster |
| sol_sort_f64 few-uniq | 10.53 ns/elem | 9.98 ns/elem | +5.2% faster |
| sol_qsort i32 random | 138.82 ns/elem | 137.37 ns/elem | +1.0% faster |
| sol_qsort i32 sorted | 2.16 ns/elem | 2.06 ns/elem | +4.6% faster |
| sol_qsort i32 reverse | 2.27 ns/elem | 2.31 ns/elem | 1.8% slower |
| sol_qsort i32 all-equal | 2.02 ns/elem | 2.06 ns/elem | 2.0% slower |
| sol_qsort i32 few-uniq | 17.49 ns/elem | 17.72 ns/elem | 1.3% slower |
| sol_qsort f64 random | 152.83 ns/elem | 153.14 ns/elem | 0.2% slower |
| sol_qsort f64 sorted | 2.42 ns/elem | 2.41 ns/elem | +0.4% faster |
| sol_qsort f64 reverse | 2.81 ns/elem | 2.64 ns/elem | +6.0% faster |
| sol_qsort f64 all-equal | 2.43 ns/elem | 2.39 ns/elem | +1.6% faster |
| sol_qsort f64 few-uniq | 19.73 ns/elem | 19.17 ns/elem | +2.8% faster |

### CSV parser/writer (csv_micro)

| Metric | Before | After | Change |
|---|---:|---:|---:|
| parse 500k rows | 333.60 ms | 220.30 ms | +34.0% faster |
| write 500k rows | 289.20 ms | 151.60 ms | +47.6% faster |

### File throughput (file_micro -- higher is better)

| Metric | Before | After | Change |
|---|---:|---:|---:|
| readall 128MB | 2.34 GB/s | 2.34 GB/s | +0.0% higher |
| copy 128MB | 3.22 GB/s | 3.29 GB/s | +2.2% higher |

### File path string ops (file_micro)

| Metric | Before | After | Change |
|---|---:|---:|---:|
| basename+extension pair | 34.00 ns | 28.40 ns | +16.5% faster |

### Directory walk (filepath_walk_bench)

| Metric | Before | After | Change |
|---|---:|---:|---:|
| Small tree lazy is_dir | 118.00 ns/entry | 117.00 ns/entry | +0.8% faster |
| Small tree eager | 556.00 ns/entry | 556.00 ns/entry | +0.0% faster |
| Medium tree lazy is_dir | 75.00 ns/entry | 73.00 ns/entry | +2.7% faster |
| Medium tree eager | 516.00 ns/entry | 511.00 ns/entry | +1.0% faster |
| Large tree lazy is_dir | 95.00 ns/entry | 95.00 ns/entry | +0.0% faster |
| Large tree eager | 654.00 ns/entry | 655.00 ns/entry | 0.2% slower |
| Flat dir lazy is_dir | 40.00 ns/entry | 38.00 ns/entry | +5.0% faster |
| Flat dir eager | 536.00 ns/entry | 529.00 ns/entry | +1.3% faster |

### Strings / similarity / parsing / UTF-8 (strings_micro)

| Metric | Before | After | Change |
|---|---:|---:|---:|
| append_char (1..2M) | 4.29 ns/op | 3.93 ns/op | +8.4% faster |
| append_len 16B | 11.47 ns/op | 11.48 ns/op | 0.1% slower |
| cstr_find (needle@480) | 111.29 ns/op | 43.11 ns/op | +61.3% faster |
| cstr_replace_all | 1086.73 ns/op | 988.94 ns/op | +9.0% faster |
| cstr_lower 4KB | 550.07 ns/op | 547.06 ns/op | +0.5% faster |
| cstr_trim | 35.02 ns/op | 36.20 ns/op | 3.4% slower |
| str_find (needle@480) | 113.96 ns/op | 40.66 ns/op | +64.3% faster |
| str_trim | 18.42 ns/op | 19.15 ns/op | 4.0% slower |
| str_split 8 parts | 211.35 ns/op | 203.73 ns/op | +3.6% faster |
| str_replace_all | 44.83 ns/op | 45.04 ns/op | 0.5% slower |
| levenshtein ~43B | 229.88 ns/op | 227.13 ns/op | +1.2% faster |
| jaro_winkler ~82B | 3462.40 ns/op | 1265.49 ns/op | +63.5% faster |
| cosine ~82B | 393.12 ns/op | 367.26 ns/op | +6.6% faster |
| jaccard_bigram ~82B | 76525.06 ns/op | 401.90 ns/op | +99.5% faster |
| damerau_levenshtein 26B | 2338.86 ns/op | 2309.49 ns/op | +1.3% faster |
| str_to_i64 | 21.77 ns/op | 21.56 ns/op | +1.0% faster |
| str_to_i32 | 17.93 ns/op | 17.94 ns/op | 0.1% slower |
| str_to_double | 147.13 ns/op | 144.64 ns/op | +1.7% faster |
| str_to_bool | 9.11 ns/op | 9.07 ns/op | +0.4% faster |
| utf8_count_codepoints 256B | 198.37 ns/op | 56.48 ns/op | +71.5% faster |
| utf8_count_codepoints utf8 | 172.02 ns/op | 49.47 ns/op | +71.2% faster |
| is_valid_utf8 256B ascii | 170.52 ns/op | 15.69 ns/op | +90.8% faster |
| is_valid_utf8 mixed utf8 | 190.34 ns/op | 188.42 ns/op | +1.0% faster |
| utf8_toupper+lower mixed | 960.63 ns/op | 965.95 ns/op | 0.6% slower |

### Hashset / trie / lists / channels (containers_micro)

| Metric | Before | After | Change |
|---|---:|---:|---:|
| add 1M ints | 38.32 ns/op | 36.04 ns/op | +5.9% faster |
| contains hit | 30.41 ns/op | 25.11 ns/op | +17.4% faster |
| contains miss | 43.63 ns/op | 30.94 ns/op | +29.1% faster |
| remove half | 43.85 ns/op | 36.88 ns/op | +15.9% faster |
| insert 100k words | 96.12 ns/op | 80.77 ns/op | +16.0% faster |
| search hit 100k x10 | 83.60 ns/op | 42.65 ns/op | +49.0% faster |
| starts_with 100k x5 | 17.22 ns/op | 15.63 ns/op | +9.2% faster |
| list push_back+pop_back | 8.18 ns/op | 8.70 ns/op | 6.4% slower |
| slist push_front+pop_front | 10.65 ns/op | 10.04 ns/op | +5.7% faster |
| chan_send+recv (single thread) | 20.36 ns/op | 18.38 ns/op | +9.7% faster |
| chan_try_send empty | 40.45 ns/op | 34.10 ns/op | +15.7% faster |

### Math / SIMD / matrices (math_micro)

| Metric | Before | After | Change |
|---|---:|---:|---:|
| vec3_dot | 1.18 ns/op | 1.10 ns/op | +6.8% faster |
| vec3_cross | 1.01 ns/op | 1.05 ns/op | 4.0% slower |
| vec3_normalize_fast | 12.69 ns/op | 12.59 ns/op | +0.8% faster |
| vec4_dot | 0.96 ns/op | 1.02 ns/op | 6.2% slower |
| mat4_mul | 4.35 ns/op | 4.34 ns/op | +0.2% faster |
| mat4_mul_vec4 | 4.65 ns/op | 4.42 ns/op | +4.9% faster |
| fmat_mul 96x96 | 157176.23 ns/op | 145033.29 ns/op | +7.7% faster |
| fmat_batch_transform 4096 | 30381.05 ns/op | 10086.52 ns/op | +66.8% faster |
| simd_ascii_upper 4KB | 323.95 ns/op | 328.32 ns/op | 1.3% slower |

### Threadpool micro (threadpool_micro)

| Metric | Before | After | Change |
|---|---:|---:|---:|
| pingpong workers=1 | 342.00 ns | 321.00 ns | +6.1% faster |
| pingpong workers=2 | 435.00 ns | 397.00 ns | +8.7% faster |
| pingpong workers=4 | 539.00 ns | 542.00 ns | 0.6% slower |
| pingpong workers=8 | 1707.00 ns | 1472.00 ns | +13.8% faster |
| burst workers=1 | 897216.00 ns | 855748.00 ns | +4.6% faster |
| burst workers=2 | 1039946.00 ns | 1009352.00 ns | +2.9% faster |
| burst workers=4 | 1040476.00 ns | 744435.00 ns | +28.5% faster |
| burst workers=8 | 951806.00 ns | 670648.00 ns | +29.5% faster |
| mproducers workers=2 | 41.90 ns | 22.50 ns | +46.3% faster |
| mproducers workers=4 | 35.00 ns | 18.20 ns | +48.0% faster |
| mproducers workers=8 | 29.30 ns | 15.30 ns | +47.8% faster |
| granular units=1 8T wall ms | 42.85 ms | 27.43 ms | +36.0% faster |
| granular units=16 8T wall ms | 129.28 ms | 115.86 ms | +10.4% faster |
| granular units=128 8T wall ms | 113.95 ms | 107.51 ms | +5.7% faster |
| granular units=1024 8T wall ms | 100.85 ms | 102.31 ms | 1.4% slower |

### Threadpool end-to-end throughput (threadpool_bench)

| Metric | Before | After | Change |
|---|---:|---:|---:|
| throughput 1T | 284122.49 tasks/s | 291669.50 tasks/s | +2.7% higher |
| throughput 2T | 541792.30 tasks/s | 563270.31 tasks/s | +4.0% higher |
| throughput 4T | 1005407.02 tasks/s | 1032773.38 tasks/s | +2.7% higher |
| throughput 8T | 1624590.14 tasks/s | 1646039.81 tasks/s | +1.3% higher |

### Sharded cache throughput (bench_cache, 8 threads)

| Metric | Before | After | Change |
|---|---:|---:|---:|
| ReadHeavy_90_10_InlineVal | 23553206.27 ops/s | 23436144.51 ops/s | 0.5% lower |
| Balanced_50_50_InlineVal | 19748469.35 ops/s | 19153665.56 ops/s | 3.0% lower |
| ReadHeavy_90_10_SlabVal | 13431065.25 ops/s | 14161113.64 ops/s | +5.4% higher |

## Perf counter snapshots (`perf stat`)

| Harness | cycles before | cycles after | instructions before | instructions after | elapsed s before | elapsed s after |
|---|---:|---:|---:|---:|---:|---:|
| bench_arena | 14,611,166,233 | 14,478,671,473 | 26,146,651,132 | 26,145,436,967 | 6.391 | 6.265 |
| bench_cache | 22,129,038,597 | 21,862,163,257 | 12,480,083,905 | 12,481,021,521 | 2.283 | 2.289 |
| csv_micro | 5,959,916,685 | 3,451,700,161 | 17,823,971,318 | 10,657,895,383 | 2.218 | 1.346 |
| dynarray_micro | 82,222,005,500 | 81,546,517,746 | 38,585,559,416 | 38,585,560,638 | 23.197 | 23.218 |
| file_micro | 1,095,901,588 | 927,598,606 | 2,775,346,454 | 2,324,938,359 | 0.992 | 0.935 |
| filepath_walk_bench | 121,949,556 | 120,640,205 | 160,977,068 | 145,665,705 | 0.443 | 0.449 |
| hash_micro | 2,186,059,969 | 1,722,668,183 | 4,196,370,324 | 2,751,771,019 | 0.600 | 0.462 |
| heap_micro | 1,386,154,552 | 1,284,547,738 | 3,127,730,409 | 2,688,297,702 | 0.484 | 0.438 |
| map_micro | 835,176,162 | 788,710,605 | 1,532,768,816 | 1,529,830,777 | 0.348 | 0.320 |
| swiss_micro | 4,603,960,210 | 4,559,977,649 | 2,669,289,794 | 2,719,977,590 | 1.337 | 1.315 |
| sort_micro | 6,496,031,707 | 6,497,424,259 | 12,304,306,157 | 12,304,306,327 | 2.080 | 2.072 |
| strings_micro | 139,850,290,249 | 7,393,630,133 | 421,229,359,237 | 21,589,528,760 | 41.734 | 2.321 |
| containers_micro | 1,059,819,606 | 783,757,568 | 1,703,732,591 | 1,513,397,072 | 0.334 | 0.252 |
| math_micro | 424,099,666 | 410,108,984 | 1,058,028,843 | 1,050,984,172 | 0.127 | 0.121 |
| threadpool_micro | 107,788,304,692 | 106,629,578,688 | 145,844,848,803 | 145,462,669,395 | 17.548 | 16.410 |
| threadpool_bench | 53,329,517,215 | 53,300,685,471 | 60,454,597,072 | 60,413,936,725 | 7.224 | 7.672 |

Raw logs: `perf_logs/final_before/*.log`, `perf_logs/final_after/*.log`.

Raw perf stats: `perf_logs/final_before/perf_*.stat`, `perf_logs/final_after/perf_*.stat`.

## Changes by library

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
