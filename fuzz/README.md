# Fuzzing solidc

Clang/libFuzzer targets for the highest-value parsing, container, string and path
modules.  All targets are built with AddressSanitizer + UndefinedBehaviorSanitizer.

## Targets

| Target | Libraries exercised |
|---|---|
| `fuzz_csv` | CSV reader/writer (buffered parser, dialect switching, round-trip writer) |
| `fuzz_strings` | `cstr`, `str.h`, `strsim`, `str_to_num`, `unicode`, `hash` (CRC32 checked against bitwise reference) |
| `fuzz_containers` | `map`, `swiss_map`, `hashset`, `heap`, `trie` (operation sequences with invariant checks) |
| `fuzz_filepath` | `filepath` string helpers (`basename`, `dirname`, `extension`, `nameonly`, `split`, `join`, `join_buf`) |

## Run

```bash
# 30 seconds per target (default), into ./build-fuzz
fuzz/run_fuzz.sh

# custom seconds per target and build directory
fuzz/run_fuzz.sh 20 /tmp/solidc-fuzz-build
```

Seed corpora live in `fuzz/seeds/<target>/` and are copied into the generated
corpus before each run.  Crash artifacts are written next to the corpus with a
`crash-` prefix.

`fuzz_csv` intentionally prints parser diagnostics for malformed inputs; those
`ERROR:` lines are expected and not sanitizer failures.
