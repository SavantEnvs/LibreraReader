/* A per-process scratch directory under $TMPDIR (default /tmp) for the input file and output. */
#ifndef LIBRERA_SCRATCH_H
#define LIBRERA_SCRATCH_H
#include <ftw.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static char scratch_dir[4096];

static const char *scratch(void)
{
    if (!scratch_dir[0]) {
        const char *t = getenv("TMPDIR");
        snprintf(scratch_dir, sizeof scratch_dir, "%s/librera-fuzz-XXXXXX", t && *t ? t : "/tmp");
        if (!mkdtemp(scratch_dir))
            abort();
    }
    return scratch_dir;
}

/* writes data to <scratch>/<name>; the path goes to out */
static void scratch_write(const char *name, const void *data, size_t len, char *out, size_t outlen)
{
    snprintf(out, outlen, "%s/%s", scratch(), name);
    FILE *f = fopen(out, "wb");
    if (!f)
        abort();
    if (len && fwrite(data, 1, len, f) != len)
        abort();
    fclose(f);
}

static int rm_entry(const char *p, const struct stat *s, int f, struct FTW *w)
{
    (void)s; (void)f; (void)w;
    return remove(p);
}

/* removes <scratch>/<name> and everything below it */
static void scratch_rm(const char *name)
{
    char p[4200];
    snprintf(p, sizeof p, "%s/%s", scratch(), name);
    nftw(p, rm_entry, 16, FTW_DEPTH | FTW_PHYS);
}
#endif
