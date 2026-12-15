/*
 * Functional test driver: runs Librera's JNI bridges (built with normal flags) on a known file
 * and prints what Java would get back, so mayhem/test.sh can diff it against golden output.
 *   jni_selftest archive <file>  - entry count, then per entry: index, name, size, FNV-1a of its bytes
 *   jni_selftest tiff <file>     - nativeSize + nativeDecode (bytes path), then the book path:
 *                                  page count, per page its size and FNV-1a of the decoded pixels
 *   jni_selftest mobi <file> <outbase> - convertToEpub's result and the size of <outbase>.epub
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <jni.h>
#include "fakejni.h"

jlong Java_com_foobnix_ext_NativeArchive_nativeOpen(JNIEnv *, jclass, jbyteArray);
jobjectArray Java_com_foobnix_ext_NativeArchive_nativeNames(JNIEnv *, jclass, jlong);
jlongArray Java_com_foobnix_ext_NativeArchive_nativeSizes(JNIEnv *, jclass, jlong);
jbyteArray Java_com_foobnix_ext_NativeArchive_nativeRead(JNIEnv *, jclass, jlong, jint);
void Java_com_foobnix_ext_NativeArchive_nativeClose(JNIEnv *, jclass, jlong);
jintArray Java_com_foobnix_ext_NativeTiff_nativeSize(JNIEnv *, jclass, jbyteArray);
jboolean Java_com_foobnix_ext_NativeTiff_nativeDecode(JNIEnv *, jclass, jbyteArray, jint, jobject);
jlong Java_com_foobnix_ext_NativeTiff_nativeOpenFile(JNIEnv *, jclass, jbyteArray);
jint Java_com_foobnix_ext_NativeTiff_nativePageCount(JNIEnv *, jclass, jlong);
jintArray Java_com_foobnix_ext_NativeTiff_nativePageSize(JNIEnv *, jclass, jlong, jint);
jboolean Java_com_foobnix_ext_NativeTiff_nativeDecodePage(JNIEnv *, jclass, jlong, jint, jint, jobject);
void Java_com_foobnix_ext_NativeTiff_nativeClose(JNIEnv *, jclass, jlong);
int Java_com_foobnix_libmobi_LibMobi_convertToEpub(JNIEnv *, jclass, jstring, jstring);

static uint32_t fnv(const void *p, size_t n)
{
    const uint8_t *b = p;
    uint32_t h = 2166136261u;
    while (n--)
        h = (h ^ *b++) * 16777619u;
    return h;
}

static unsigned char *slurp(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    if (!f) { perror(path); exit(2); }
    fseek(f, 0, SEEK_END);
    *len = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    unsigned char *d = malloc(*len + 1);
    if (fread(d, 1, *len, f) != *len) exit(2);
    fclose(f);
    return d;
}

static int archive(JNIEnv *env, const char *path)
{
    jlong h = Java_com_foobnix_ext_NativeArchive_nativeOpen(env, NULL, fj_bytes(path, strlen(path)));
    if (!h) { printf("open failed\n"); return 0; }
    jobjectArray names = Java_com_foobnix_ext_NativeArchive_nativeNames(env, NULL, h);
    jlongArray sizes = Java_com_foobnix_ext_NativeArchive_nativeSizes(env, NULL, h);
    jsize n = fj_length(sizes);
    printf("entries %d\n", n);
    for (jsize i = 0; i < n; i++) {
        jbyteArray name = ((jbyteArray *)fj_data(names))[i];
        jbyteArray data = Java_com_foobnix_ext_NativeArchive_nativeRead(env, NULL, h, i);
        printf("%d %.*s size=%lld read=%d fnv=%08x\n", i, (int)fj_length(name), name ? (char *)fj_data(name) : "",
               (long long)((jlong *)fj_data(sizes))[i], (int)fj_length(data), fnv(fj_data(data), (size_t)fj_length(data)));
    }
    /* going back to the first entry restarts the archive */
    jbyteArray again = Java_com_foobnix_ext_NativeArchive_nativeRead(env, NULL, h, 0);
    printf("reread 0 read=%d fnv=%08x\n", (int)fj_length(again), fnv(fj_data(again), (size_t)fj_length(again)));
    Java_com_foobnix_ext_NativeArchive_nativeClose(env, NULL, h);
    return 0;
}

static void decode_line(const char *what, jintArray size, int sample, jboolean (*dec)(jobject, int, void *), void *ctx)
{
    if (fj_length(size) != 2) { printf("%s size null\n", what); return; }
    jint *wh = fj_data(size);
    uint32_t w = (uint32_t)((wh[0] + sample - 1) / sample), h = (uint32_t)((wh[1] + sample - 1) / sample);
    jobject bm = fj_bitmap(w, h);
    jboolean ok = dec(bm, sample, ctx);
    printf("%s %dx%d sample=%d ok=%d fnv=%08x\n", what, wh[0], wh[1], sample, ok, fnv(fj_bitmap_pixels(bm), (size_t)w * h * 4));
}

struct bytes_ctx { JNIEnv *env; jbyteArray bytes; };
static jboolean dec_bytes(jobject bm, int sample, void *c)
{
    struct bytes_ctx *b = c;
    return Java_com_foobnix_ext_NativeTiff_nativeDecode(b->env, NULL, b->bytes, sample, bm);
}
struct page_ctx { JNIEnv *env; jlong h; jint page; };
static jboolean dec_page(jobject bm, int sample, void *c)
{
    struct page_ctx *p = c;
    return Java_com_foobnix_ext_NativeTiff_nativeDecodePage(p->env, NULL, p->h, p->page, sample, bm);
}

static int tiff(JNIEnv *env, const char *path)
{
    size_t len;
    unsigned char *d = slurp(path, &len);
    struct bytes_ctx b = { env, fj_bytes(d, len) };
    free(d);
    jintArray size = Java_com_foobnix_ext_NativeTiff_nativeSize(env, NULL, b.bytes);
    decode_line("bytes", size, 1, dec_bytes, &b);
    decode_line("bytes/2", size, 2, dec_bytes, &b);

    jlong h = Java_com_foobnix_ext_NativeTiff_nativeOpenFile(env, NULL, fj_bytes(path, strlen(path)));
    if (!h) { printf("book open failed\n"); return 0; }
    jint pages = Java_com_foobnix_ext_NativeTiff_nativePageCount(env, NULL, h);
    printf("pages %d\n", pages);
    for (jint p = 0; p < pages; p++) {
        struct page_ctx pc = { env, h, p };
        char what[32];
        snprintf(what, sizeof what, "page%d", p);
        decode_line(what, Java_com_foobnix_ext_NativeTiff_nativePageSize(env, NULL, h, p), 1, dec_page, &pc);
    }
    Java_com_foobnix_ext_NativeTiff_nativeClose(env, NULL, h);
    return 0;
}

static int mobi(JNIEnv *env, const char *path, const char *outbase)
{
    char epub[4096];
    struct stat st;
    int ret = Java_com_foobnix_libmobi_LibMobi_convertToEpub(env, NULL, fj_string(path), fj_string(outbase));
    snprintf(epub, sizeof epub, "%s.epub", outbase);
    fflush(stdout);
    printf("convert ret=%d epub=%s\n", ret, stat(epub, &st) == 0 && st.st_size > 0 ? "yes" : "no");
    return 0;
}

int main(int argc, char **argv)
{
    JNIEnv *env = fj_env();
    if (argc >= 3 && !strcmp(argv[1], "archive")) return archive(env, argv[2]);
    if (argc >= 3 && !strcmp(argv[1], "tiff")) return tiff(env, argv[2]);
    if (argc >= 4 && !strcmp(argv[1], "mobi")) return mobi(env, argv[2], argv[3]);
    fprintf(stderr, "usage: %s archive|tiff <file> | mobi <file> <outbase>\n", argv[0]);
    return 2;
}
