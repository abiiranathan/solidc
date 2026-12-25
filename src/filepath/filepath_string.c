/**
 * @file filepath_string.c
 * @brief Pure string manipulation for file paths: separators, basename,
 *        dirname, extension, joining and splitting.
 *
 * Everything in this file is platform-independent: both '/' and '\\' are
 * accepted as separators on every platform so that foreign paths can be
 * reasoned about anywhere.
 */

#include "filepath_internal.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>

/** @brief Bounds-safe string copy used across the filepath module: copies src into dst, always
 * NUL-terminates, and never writes more than size bytes. @return Number of characters copied
 * (strnlen(src, size - 1)); 0 for NULL args or size == 0. */
size_t fp_strlcpy(char* dst, const char* src, size_t size) {
    if (!dst || !src || size == 0) {
        return 0;
    }
    size_t n = strnlen(src, size - 1);
    memcpy(dst, src, n);
    dst[n] = '\0';
    return n;
}

/** Finds the last path separator ('/' or '\\') in a path, or NULL. */
static const char* last_separator(const char* path) {
    const char* sep = strrchr(path, '/');
    if (!sep) {
        sep = strrchr(path, '\\');
    }
    return sep;
}

/** Copies a known-length string into dst (bounded), always NUL-terminating. */
static inline void fp_copy_n(char* dst, const char* src, size_t len, size_t size) {
    size_t n = len < size - 1 ? len : size - 1;
    memcpy(dst, src, n);
    dst[n] = '\0';
}

// Get basename of path
/** @brief Copies the basename of path (everything after the final '/' or '\\') into basename; empty
 * string if path ends with a separator or arguments are invalid. Accepts both separators on every
 * platform. */
void filepath_basename(const char* path, char* basename, size_t size) {
    if (!path || !basename || size == 0) {
        if (basename) basename[0] = '\0';
        return;
    }

    const char* base = last_separator(path);
    base = base ? base + 1 : path;
    size_t len = strlen(base);
    fp_copy_n(basename, base, len, size);
}

// Get dirname of path
/** @brief Copies the directory portion of path (everything before the final separator, without a
 * trailing separator) into dirname; empty string if path has no separator. */
void filepath_dirname(const char* path, char* dirname, size_t size) {
    if (!path || !dirname || size == 0) {
        if (dirname) dirname[0] = '\0';
        return;
    }

    const char* base = last_separator(path);
    if (!base) {
        dirname[0] = '\0';
    } else {
        fp_copy_n(dirname, path, (size_t)(base - path), size);
    }
}

/*
 * Returns the extension of the BASENAME, including the dot, or "" if the
 * basename has none.  Two subtleties handled here:
 *   - The search must start AFTER the last separator, otherwise
 *     "/path/to.dir/file" would report ".dir/file".
 *   - A leading dot in the basename marks a hidden file ("~/.bashrc"),
 *     not an extension, so ".bashrc" yields "".
 * Multi-part names behave as expected: "archive.tar.gz" -> ".gz".
 */
/** @brief Copies the extension of the basename, including the dot, into ext (empty string if there
 * is none). The search starts after the last separator, and a leading dot on a hidden file
 * (".bashrc") is not treated as an extension. */
void filepath_extension(const char* path, char* ext, size_t size) {
    if (!path || !ext || size == 0) {
        if (ext) ext[0] = '\0';
        return;
    }

    const char* base = last_separator(path);
    base = base ? base + 1 : path;

    const char* dot = strrchr(base, '.');
    if (!dot || dot == base) {
        ext[0] = '\0';
        return;
    }
    fp_copy_n(ext, dot, strlen(dot), size);
}

// Get filename without extension
/** @brief Copies the basename of path with its extension removed into name (truncated to fit size
 * if necessary). */
void filepath_nameonly(const char* path, char* name, size_t size) {
    if (!path || !name || size == 0) {
        if (name) name[0] = '\0';
        return;
    }

    const char* base = last_separator(path);
    base = base ? base + 1 : path;
    const char* dot = strrchr(base, '.');
    size_t source_len = dot ? (size_t)(dot - base) : strlen(base);
    fp_copy_n(name, base, source_len, size);
}

// Join paths
/** @brief Joins path1 and path2 with the platform separator ('\\' when path1 already uses
 * backslashes on Windows, '/' elsewhere). @return Heap-allocated joined path, or NULL on NULL args
 * or allocation failure (errno set). */
char* filepath_join(const char* path1, const char* path2) {
    if (!path1 || !path2) {
        errno = EINVAL;
        return NULL;
    }

    size_t len1 = strlen(path1);
    size_t len2 = strlen(path2);
    const char* sep = "/";
#ifdef _WIN32
    if (strchr(path1, '\\')) sep = "\\";
#endif
    size_t sep_len = 1;
    size_t total = len1 + sep_len + len2 + 1;
    char* joined = (char*)malloc(total);
    if (!joined) {
        errno = ENOMEM;
        return NULL;
    }
    char* w = joined;
    memcpy(w, path1, len1);
    w += len1;
    memcpy(w, sep, sep_len);
    w += sep_len;
    memcpy(w, path2, len2);
    w[len2] = '\0';
    return joined;
}

/** @brief Buffer variant of filepath_join(): writes the joined path into abspath, NUL-terminated.
 * @return true on success; false on invalid args or truncation (errno EINVAL/ENAMETOOLONG). */
bool filepath_join_buf(const char* path1, const char* path2, char* abspath, size_t len) {
    if (!path1 || !path2 || !abspath || len == 0) {
        if (abspath && len > 0) abspath[0] = '\0';
        errno = EINVAL;
        return false;
    }

    size_t len1 = strlen(path1);
    size_t len2 = strlen(path2);
    const char* sep = "/";
#ifdef _WIN32
    if (strchr(path1, '\\')) sep = "\\";
#endif
    // Need room for both strings, one separator, and the NUL terminator.
    if (len1 > SIZE_MAX - len2 - 2) {
        abspath[len - 1] = '\0';
        errno = ENAMETOOLONG;
        return false;
    }
    size_t total = len1 + 1 + len2;
    if (total + 1 > len) {
        abspath[len - 1] = '\0';
        errno = ENAMETOOLONG;
        return false;
    }
    char* w = abspath;
    memcpy(w, path1, len1);
    w += len1;
    w[0] = sep[0];
    w++;
    memcpy(w, path2, len2);
    w[len2] = '\0';
    return true;
}

// Split path into directory and filename
/** @brief Splits path at the last separator: dir gets the portion before it (no trailing separator)
 * and name the portion after; if there is no separator, dir is empty and name receives the whole
 * path. */
void filepath_split(const char* path, char* dir, char* name, size_t dir_size, size_t name_size) {
    if (!path || !dir || !name || dir_size == 0 || name_size == 0) {
        if (dir) dir[0] = '\0';
        if (name) name[0] = '\0';
        return;
    }

    const char* base = last_separator(path);

    if (!base) {
        dir[0] = '\0';
        fp_copy_n(name, path, strlen(path), name_size);
    } else {
        fp_copy_n(dir, path, (size_t)(base - path), dir_size);
        fp_copy_n(name, base + 1, strlen(base + 1), name_size);
    }
}
