/**
 * @file csvparser.h
 * @brief CSV Parser Library: Provides functions for parsing CSV (Comma-Separated Values) data.
 *
 **/
#ifndef __CSV_PARSER_H__
#define __CSV_PARSER_H__

#include <stdbool.h>
#include <stddef.h>

// C++ compatibility
#ifdef __cplusplus
extern "C" {
#endif

#ifndef _GNU_SOURCE
    #define _GNU_SOURCE 1
#endif

#ifndef CSV_ARENA_BLOCK_SIZE
    #define CSV_ARENA_BLOCK_SIZE (1 << 20)
#endif

#ifndef MAX_FIELD_SIZE
    // Maximum size of the csv line.
    #define MAX_FIELD_SIZE 1024
#endif

// static assert to ensure MAX_FIELD_SIZE is reasonable for stack allocation
#if MAX_FIELD_SIZE > 4096
    #error "MAX_FIELD_SIZE is too large for stack allocation. Please reduce it to 4096 or less."
#endif

/**
 * @brief Opaque structure representing a CSV parser.
 * Create a new CSV parser with csv_reader_new and free it with
 * csv_reader_free. Use csv_reader_parse to parse the CSV data and retrieve all
 * the rows at once. Use csv_reader_parse_async to parse the CSV data and pass
 * each processed row back in a callback. Use csv_reader_getnumrows to get the
 * number of rows in the CSV data. Use csv_reader_setdelim to set the
 * delimiter character for CSV fields.
 *
 * You can redefine before including header the MAX_FIELD_SIZE macro to
 * change the maximum size of the csv line and the CSV_ARENA_BLOCK_SIZE macro
 * to change the size of the arena block.
 */
typedef struct CsvReader CsvReader;

/**
 * @brief Structure representing a CSV row.
 */
typedef struct {
    char** fields;  ///< Array of fields in each row.
    size_t count;   ///< Number of fields in each row.
} Row;

// Async callback for processed rows.
typedef void (*CsvRowCallback)(size_t row_index, Row* row);

/**
 * @brief Create a new CSV reader associated with a filename.
 *
 * This function initializes a new CSV reader and associates it with the
 * given filename.
 *
 * @param filename The filename of the CSV file to parse.
 * @param arena_memory The maximum size of the memory for the parser arena. Pass 0 to use the default
 * or override with -DCSV_ARENA_BLOCK_SIZE.
 * @return A pointer to the created CsvReader, or NULL on failure.
 */
CsvReader* csv_reader_new(const char* filename, size_t arena_memory);

/**
 * @brief Parse the CSV data and retrieve all the rows at once.
 *
 * This function parses the CSV data and returns all the rows as an array of
 * CsvRow structure.
 *
 * The parser file descriptor and stream will automatically be closed.
 * Note that this function allocates an array of all items on the heap
 * that you must free with csv_parser_free.
 *
 * @param reader A pointer to the CsvReader.
 * @return A pointer to the next CsvRow, or NULL if there are no more rows or
 * an error occurs.
 */
Row** csv_reader_parse(CsvReader* reader);

/**
 * @brief Parse the CSV data and pass each processed row back in a callback.
 * Return true from the callback to stop early.
 * The parser file descriptor and stream will automatically be closed.
 *
 * If alloc_max is 0, the parser will allocate all rows at once;
 * otherwise it will allocate alloc_max rows.
 *
 * @param reader A pointer to the CsvReader.
 * @param alloc_max The maximum number of rows to allocate at once.
 * @return void.
 */
void csv_reader_parse_async(CsvReader* reader, CsvRowCallback callback, size_t alloc_max);

/**
 * @brief Get the number of rows in the CSV data.
 *
 * This function returns the total number of rows in the CSV data,
 * excluding empty lines and comments.
 *
 * @param reader A pointer to the CsvReader.
 * @return The number of rows.
 */
size_t csv_reader_numrows(const CsvReader* reader);

/**
 * @brief Free memory used by the CsvReader and CsvRow structures.
 *
 * This function releases the memory used by the CsvReader and any CsvRow
 * structures created with it.
 *
 * @param reader A pointer to the CsvReader.
 */
void csv_reader_free(CsvReader* reader);

/** @brief Parser configuration for CsvReader. */
struct CsvReaderConfig {
    char delim;       /**< Field delimiter (default ','). */
    char quote;       /**< Quote character (default '"'). */
    char comment;     /**< Line-comment character (0 disables). */
    bool has_header;  /**< True when the first row is a header. */
    bool skip_header; /**< True to omit the header row from parsed output. */
};

/** @brief Writer configuration for CsvWriter. */
struct CsvWriterConfig {
    char delim;      /**< Delimiter character (default ','). */
    char quote;      /**< Quote character (default '"'). */
    char newline;    /**< Record terminator (default '\n'). */
    bool quote_all;  /**< Quote every field, not only those that need it. */
    bool flush;      /**< Flush the stream after writing each row. */
    bool append;     /**< Append to an existing file instead of truncating it. */
    bool first_row;  /**< Whether the next row is the first one written. */
};

typedef struct CsvReaderConfig CsvReaderConfig;
typedef struct CsvWriterConfig CsvWriterConfig;

/**
 * @brief Replaces the active reader configuration.
 * @param reader Reader to configure. NULL is a safe no-op.
 * @param config New configuration. Zero-valued @c delim/@c quote/@c comment
 *        keep their current values; header flags are copied verbatim.
 */
void csv_reader_setconfig(CsvReader* reader, CsvReaderConfig config);

/**
 * @brief Returns a copy of the reader's active configuration.
 * @param reader Reader to query.
 * @return Current configuration, or a zero-initialized config when
 *         @p reader is NULL.
 */
CsvReaderConfig csv_reader_getconfig(CsvReader* reader);

/**
 * @brief Example writer usage.
 *
 * @code
 * CsvWriter* writer = csvwriter_new("test.csv");
 * if (!writer) {
 *     printf("Error creating CSV writer\n");
 *     return;
 * }
 *
 * csvwriter_write_row(writer, (const char*[]){"name", "age"}, 2);
 * csvwriter_write_row(writer, (const char*[]){"Alice", "25"}, 2);
 * csvwriter_write_row(writer, (const char*[]){"Bob", "30"}, 2);
 * csvwriter_write_row(writer, (const char*[]){"Charlie", "35"}, 2);
 *
 * csvwriter_free(writer);
 * @endcode
 */
typedef struct CsvWriter CsvWriter;

#define CsvWriterConfigure(writer, ...)                               \
    csvwriter_setconfig(writer, (CsvWriterConfig){.delim = ',',       \
                                                  .quote = '"',       \
                                                  .newline = '\n',    \
                                                  .quote_all = false, \
                                                  .flush = false,     \
                                                  .first_row = false, \
                                                  __VA_ARGS__})

/**
 * @brief Creates a CSV writer for @p filename.
 * @param filename Output path.
 * @return New writer, or NULL on invalid arguments or file-open failure.
 * @note Release with csvwriter_free().
 */
CsvWriter* csvwriter_new(const char* filename);

/**
 * @brief Applies a writer configuration.
 * @param writer Writer to configure. NULL is a safe no-op.
 * @param config New configuration; zero-valued @c delim/@c quote keep their
 *        current values. Only @c delim, @c quote, @c quote_all, and @c flush
 *        are applied.
 */
void csvwriter_setconfig(CsvWriter* writer, CsvWriterConfig config);

/**
 * @brief Writes one CSV record.
 * @param writer Writer to write to.
 * @param fields Array of @p numfields NUL-terminated field strings.
 * @param numfields Number of fields in @p fields.
 * @return true on success; false on invalid arguments or write failure.
 */
bool csvwriter_write_row(CsvWriter* writer, const char** fields, size_t numfields);

/**
 * @brief Flushes, closes, and frees a writer.
 * @param writer Writer to free. NULL is a safe no-op.
 */
void csvwriter_free(CsvWriter* writer);

#ifdef __cplusplus
}
#endif

#endif /* __CSV_PARSER_H__ */
