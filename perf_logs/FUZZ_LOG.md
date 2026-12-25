# solidc fuzz log

Toolchain: `clang 23.1.5`, `-fsanitize=address,undefined,fuzzer`
(see `fuzz/run_fuzz.sh` and `fuzz/` harnesses).

## Final verification run (25 s per target)

| Target | Executions | Exec/s | Corpus units added | Peak RSS | Result |
|---|---:|---:|---:|---:|---|
| `fuzz_csv` | 430,808 | 16,569 | 255 | 210 MB | clean |
| `fuzz_strings` | 91,839 | 3,532 | 164 | 407 MB | clean |
| `fuzz_containers` | 88,853 | 3,417 | 113 | 170 MB | clean |
| `fuzz_filepath` | 60,331 | 2,320 | 1 | 455 MB | clean |

No sanitizer findings or crash artifacts remain.  (`fuzz_csv` writes expected
parser diagnostics containing the word `ERROR:` to stderr for malformed CSV; those
are library diagnostics, not sanitizer failures.)

## Findings fixed during fuzzing

1. **CSV blank-line count / row initialization mismatch** (`src/csvparser.c`)
   - Trigger: a line containing vertical-tab/form-feed whitespace (`\v`, `\f`).
   - `line_count()` only classified space/tab/CR as blank, while the parser's
     `csv_isspace()` trimmer skipped the line.  The returned `Row**` contained an
     uninitialized row that callers could dereference.
   - Fix: `line_count()` now uses the same `csv_isspace()` predicate as the parser,
     and `csv_reader_parse()` / `csv_reader_parse_async()` record the actual number
     of parsed rows defensively.
   - Regression test added in `tests/csvparser_test.c`.

2. **`cstr_snakecase()` SSO expansion heap overflow** (`src/cstr.c`)
   - Trigger: a short SSO string (<= 15 bytes) whose snake_case result grows past
     the inline buffer because underscores are inserted.
   - The scratch result was `memcpy`'d back without calling `cstr_ensure_cap()`.
   - Fix: grow the `cstr` before copying; guard the doubled-size calculation on
     32-bit `size_t`.
   - Regression test added in `tests/cstr_test.c`.

3. **Harness corrections** (not library bugs): NUL-terminate input before calling
   C-string hash APIs in `fuzz_strings`, and reset the expected-presence bitmask
   between independent container maps in `fuzz_containers`.
