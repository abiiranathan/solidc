#include <cstr.h>
#include <hash.h>
#include <str.h>
#include <str_to_num.h>
#include <strsim.h>
#include <unicode.h>

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t crc32_ref(const void* key, size_t len) {
    const unsigned char* data = (const unsigned char*)key;
    uint32_t crc = 0xFFFFFFFFu;
    while (len--) {
        crc ^= *data++;
        for (int k = 0; k < 8; k++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}

static const char* naive_memmem(const char* h, size_t hl, const char* n, size_t nl) {
    if (nl == 0) return h;
    if (hl < nl) return NULL;
    for (size_t i = 0; i + nl <= hl; i++) {
        if (memcmp(h + i, n, nl) == 0) return h + i;
    }
    return NULL;
}

static size_t naive_count(const char* h, size_t hl, const char* n, size_t nl) {
    if (nl == 0 || nl > hl) return 0;
    size_t count = 0;
    size_t i = 0;
    while (i + nl <= hl) {
        if (memcmp(h + i, n, nl) == 0) {
            count++;
            i += nl;
        } else {
            i++;
        }
    }
    return count;
}

static int naive_rfind(const char* h, size_t hl, const char* n, size_t nl) {
    if (nl == 0) return (int)hl;
    if (nl > hl) return CSTR_NPOS;
    int last = CSTR_NPOS;
    for (size_t i = 0; i + nl <= hl; i++) {
        if (memcmp(h + i, n, nl) == 0) last = (int)i;
    }
    return last;
}

static bool ref_valid_utf8(const char* s) {
    const unsigned char* p = (const unsigned char*)s;
    while (*p) {
        unsigned char b = *p;
        if ((b & 0x80) == 0) {
            p++;
        } else if ((b & 0xE0) == 0xC0) {
            if ((p[1] & 0xC0) != 0x80) return false;
            uint32_t cp = ((uint32_t)(b & 0x1F) << 6) | (p[1] & 0x3F);
            if (cp < 0x80) return false;
            p += 2;
        } else if ((b & 0xF0) == 0xE0) {
            if ((p[1] & 0xC0) != 0x80 || (p[2] & 0xC0) != 0x80) return false;
            uint32_t cp =
                ((uint32_t)(b & 0x0F) << 12) | ((uint32_t)(p[1] & 0x3F) << 6) | (p[2] & 0x3F);
            if (cp < 0x800 || (cp >= 0xD800 && cp <= 0xDFFF)) return false;
            p += 3;
        } else if ((b & 0xF8) == 0xF0) {
            if ((p[1] & 0xC0) != 0x80 || (p[2] & 0xC0) != 0x80 || (p[3] & 0xC0) != 0x80)
                return false;
            uint32_t cp = ((uint32_t)(b & 0x07) << 18) | ((uint32_t)(p[1] & 0x3F) << 12) |
                          ((uint32_t)(p[2] & 0x3F) << 6) | (p[3] & 0x3F);
            if (cp < 0x10000 || cp > 0x10FFFF) return false;
            p += 4;
        } else {
            return false;
        }
    }
    return true;
}

int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size > 8192) return 0;

    size_t half = size / 2;
    const char* h = (const char*)data;
    const char* n = (const char*)data + half;
    size_t hl = half;
    size_t nl = size - half;

    /* cstr search (supports embedded NUL bytes in haystack/needle). */
    cstr* cs = cstr_new_len(h, hl);
    if (cs) {
        cstr_view nv = cstr_view_from_len(n, nl);
        const char* expect = naive_memmem(h, hl, n, nl);
        int pos = cstr_find_view(cs, nv);
        if (expect == NULL) {
            if (pos != CSTR_NPOS) abort();
        } else if (pos != (int)(expect - h)) {
            abort();
        }
        size_t cnt = cstr_count_substr_view(cs, nv);
        if (cnt != naive_count(h, hl, n, nl)) abort();
        int rf = cstr_rfind_view(cs, nv);
        if (rf != naive_rfind(h, hl, n, nl)) abort();
        cstr_free(cs);
    }

    /* str.h C-string search. */
    char* sh = (char*)malloc(hl + 1);
    char* sn = (char*)malloc(nl + 1);
    if (sh && sn) {
        memcpy(sh, h, hl);
        sh[hl] = '\0';
        memcpy(sn, n, nl);
        sn[nl] = '\0';
        const char* es = strstr(sh, sn);
        int got = str_find(sh, sn);
        if (es == NULL) {
            if (got != -1) abort();
        } else if (got != (int)(es - sh)) {
            abort();
        }
        size_t hlen = strlen(sh), nlen = strlen(sn);
        size_t expected_count = naive_count(sh, hlen, sn, nlen);
        if (str_count_substr(sh, sn) != expected_count) abort();
        if (str_contains(sh, sn) != (es != NULL)) abort();
        if (str_starts_with(sh, sn) != (strncmp(sh, sn, strlen(sn)) == 0)) abort();
        size_t slen = strlen(sn), total_len = strlen(sh);
        bool ends = slen <= total_len && memcmp(sh + total_len - slen, sn, slen) == 0;
        if (str_ends_with(sh, sn) != ends) abort();

        /* Trimming / case / split helpers on copies. */
        size_t cap = (hl + 1) * 4 + 64;
        char* work = (char*)malloc(cap);
        if (work) {
            memcpy(work, sh, hl + 1);
            str_trim(work);
            char* snake = str_to_snakecase(sh);
            free(snake);
            char** parts = NULL;
            size_t count = 0;
            parts = str_split(work, ",", &count);
            str_free_split(parts);
            free(work);
        }
    }
    free(sh);
    free(sn);

    /* In-place cstr case/trim operations. */
    {
        cstr* s = cstr_new_len(h, hl);
        if (s) {
            cstr_lower(s);
            cstr_upper(s);
            cstr_trim(s);
            cstr_snakecase(s);
            cstr_camelcase(s);
            cstr_pascalcase(s);
            cstr_reverse_inplace(s);
            cstr_free(s);
        }
    }

    /* Unicode functions. */
    char* ubuf = (char*)malloc(hl + 1);
    if (ubuf) {
        memcpy(ubuf, h, hl);
        ubuf[hl] = '\0';
        size_t blen = strlen(ubuf);
        size_t ref_cp = 0;
        for (size_t i = 0; i < blen; i++) {
            if (((unsigned char)ubuf[i] & 0xC0) != 0x80) ref_cp++;
        }
        if (utf8_count_codepoints(ubuf) != ref_cp) abort();
        if (is_valid_utf8(ubuf) != ref_valid_utf8(ubuf)) abort();
        size_t work_len = blen * 4 + 64;
        char* work = (char*)calloc(1, work_len);
        if (work) {
            memcpy(work, ubuf, blen + 1);
            utf8_tolower(work);
            memcpy(work, ubuf, blen + 1);
            utf8_toupper(work);
            memcpy(work, ubuf, blen + 1);
            utf8_trim(work);
            memcpy(work, ubuf, blen + 1);
            (void)utf8_valid_byte_count(work);
            free(work);
        }
        free(ubuf);
    }

    /* Similarity functions on two short halves. */
    {
        size_t la = hl > 96 ? 96 : hl;
        size_t lb = nl > 96 ? 96 : nl;
        char a[97], b[97];
        memcpy(a, h, la);
        a[la] = '\0';
        memcpy(b, n, lb);
        b[lb] = '\0';
        size_t dist = 0;
        double sim = 0.0;
        (void)strsim_levenshtein(a, b, &dist);
        (void)strsim_damerau_levenshtein(a, b, &dist);
        (void)strsim_jaro_winkler(a, b, &sim);
        (void)strsim_cosine(a, b, &sim);
        (void)strsim_jaccard_bigram(a, b, &sim);
    }

    /* Numeric parsing. */
    {
        char* ns = (char*)malloc(nl + 1);
        if (ns) {
            memcpy(ns, n, nl);
            ns[nl] = '\0';
            int64_t i64 = 0;
            int32_t i32 = 0;
            double d = 0.0;
            bool bo = false;
            (void)str_to_i64(ns, &i64);
            (void)str_to_i32(ns, &i32);
            (void)str_to_double(ns, &d);
            (void)str_to_bool(ns, &bo);
            free(ns);
        }
    }

    /* Hash functions, including CRC32 bit-identity across all lengths. */
    {
        uint32_t crc = solidc_crc32_hash(data, size);
        if (crc != crc32_ref(data, size)) abort();
        (void)solidc_crc32c_hash(data, size);
        (void)solidc_murmur_hash((const char*)data, (uint32_t)size, 0);
        (void)solidc_XXH32(data, size, 0);
        char* zbuf = (char*)malloc(size + 1);
        if (zbuf) {
            memcpy(zbuf, data, size);
            zbuf[size] = '\0';
            (void)solidc_djb2_hash(zbuf);
            (void)solidc_fnv1a_hash(zbuf);
            (void)solidc_fnv1a_hash64(zbuf);
            (void)solidc_djb2a_hash(zbuf);
            (void)solidc_elf_hash(zbuf);
            (void)solidc_sdbm_hash(zbuf);
            free(zbuf);
        }
    }
    return 0;
}
