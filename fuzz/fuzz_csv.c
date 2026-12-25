#include <csvparser.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static char g_in_path[128];
static char g_out_path[128];

int LLVMFuzzerInitialize(int* argc, char*** argv) {
    (void)argc;
    (void)argv;
    long pid = (long)getpid();
    snprintf(g_in_path, sizeof g_in_path, "/tmp/solidc_fuzz_csv_%ld.csv", pid);
    snprintf(g_out_path, sizeof g_out_path, "/tmp/solidc_fuzz_csv_%ld_out.csv", pid);
    return 0;
}

int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size > 8192) return 0;

    FILE* f = fopen(g_in_path, "wb");
    if (!f) return 0;
    if (size > 0) (void)fwrite(data, 1, size, f);
    fclose(f);

    CsvReader* reader = csv_reader_new(g_in_path, 0);
    if (!reader) return 0;

    /* Vary the dialect deterministically using the first bytes when present. */
    if (size >= 3) {
        CsvReaderConfig cfg = csv_reader_getconfig(reader);
        cfg.delim = (char)data[0];
        cfg.quote = (char)data[1];
        cfg.comment = (char)data[2];
        if (cfg.delim == '\0' || cfg.quote == '\0' || cfg.comment == '\0') {
            cfg.delim = ',';
            cfg.quote = '"';
            cfg.comment = '#';
        }
        cfg.has_header = (data[0] & 1) != 0;
        cfg.skip_header = (data[1] & 1) != 0;
        csv_reader_setconfig(reader, cfg);
    }

    Row** rows = csv_reader_parse(reader);
    size_t nrows = csv_reader_numrows(reader);
    if (rows) {
        CsvWriter* writer = csvwriter_new(g_out_path);
        if (writer) {
            for (size_t i = 0; i < nrows && i < 2000; i++) {
                Row* r = rows[i];
                if (!r || r->count > 10000) continue;
                (void)csvwriter_write_row(writer, (const char**)r->fields, r->count);
            }
            csvwriter_free(writer);
        }
    }
    csv_reader_free(reader);
    return 0;
}
