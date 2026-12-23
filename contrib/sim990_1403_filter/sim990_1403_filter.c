/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 Frederico Carlos Wilhelms
 * Proposed optional prt1403 adapter; not a native SIM990 device driver.
 * Assistance: Academia Co-scientist / Academia.edu, GPT-6.1 Sol,
 * remote headless Linux. See SIM990.md and LICENSE.
 */
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RECORD_LIMIT (1024u * 1024u)

static int emit(int byte)
{
    return putchar(byte) == EOF ? -1 : 0;
}

static int render_record(const unsigned char *record, size_t length,
                         bool *pending_separator, bool native_plain)
{
    static const unsigned char end_marker[] = {12, 12, 12, 12, 12, 12};
    bool end = !native_plain && length == sizeof end_marker &&
               memcmp(record, end_marker, sizeof end_marker) == 0;

    if (!end && (length == 0 || (record[0] != ' ' && record[0] != 11 && !(native_plain && record[0] == 12)))) {
        fputs("sim990_1403_filter: invalid control record\n", stderr);
        return 2;
    }
    /* Delay the last FS: a terminal end marker must not invent another file.
     * Repeated markers still preserve deliberately empty intervening reports. */
    if (*pending_separator && emit(28) != 0)
        return 1;
    *pending_separator = end;
    if (end)
        return 0;

    if ((record[0] == 11 || (native_plain && record[0] == 12)) && emit(12) != 0)
        return 1;
    for (size_t i = 1; i < length; ++i) {
        /* This is a derived printable-ASCII view, NEVER the raw capture.
         * In particular, payload FF/FS/EM must not become renderer controls. */
        int byte = record[i] >= 32 && record[i] <= 126 ? record[i] : ' ';
        if (emit(byte) != 0)
            return 1;
    }
    return emit('\n') == 0 ? 0 : 1;
}

int main(int argc, char **argv)
{
    unsigned char *record;
    size_t length = 0;
    bool pending_separator = false;
    bool native_plain = argc == 2 && strcmp(argv[1], "--native-plain") == 0;
    int byte, result = 0;

    if (argc == 2 && strcmp(argv[1], "--help") == 0) {
        puts("Usage: sim990_1403_filter [--native-plain] < capture.wire > derived.lst\n"
             "Convert optional SIM990 v1 LF-delimited control records:\n"
             "  SPACE + payload + LF: ordinary line\n"
             "  VT + payload + LF:    page advance, then line\n"
             "  six FF + LF:          end report (reserved record)\n"
             "--native-plain: also accept FF in column1; NEVER infer report ends,\n"
             "including six FF records. Use for manifest native-plain/1 only.\n"
             "Output uses prt1403 FF/FS controls; payload is printable ASCII.\n"
             "Keep the original wire file. Not a spooler or recovery tool.");
        return 0;
    }
    if (argc != 1 && !native_plain) {
        fputs("sim990_1403_filter: use --help; input/output use stdin/stdout\n", stderr);
        return 2;
    }
    record = malloc(RECORD_LIMIT);
    if (record == NULL) {
        fputs("sim990_1403_filter: unable to allocate record buffer\n", stderr);
        return 1;
    }
    while ((byte = getchar()) != EOF) {
        if (byte == '\n') {
            result = render_record(record, length, &pending_separator, native_plain);
            length = 0;
            if (result != 0)
                break;
        } else {
            if (length == RECORD_LIMIT) {
                fputs("sim990_1403_filter: record exceeds 1 MiB\n", stderr);
                result = 2;
                break;
            }
            record[length++] = (unsigned char)byte;
        }
    }
    if (result == 0 && ferror(stdin)) {
        fputs("sim990_1403_filter: input read failed\n", stderr);
        result = 1;
    }
    if (result == 0 && length != 0) {
        fputs("sim990_1403_filter: incomplete control record at EOF\n", stderr);
        result = 2;
    }
    if (fflush(stdout) == EOF || ferror(stdout)) {
        fputs("sim990_1403_filter: output write failed\n", stderr);
        result = 1;
    }
    free(record);
    return result;
}
