/*
 * TIFF images and TIFF books: drives Librera's NativeTiff JNI bridge (Builder/jni/librera_tiff.c)
 * over the vendored libtiff 4.7.2, both ways the app uses it (NativeTiff.java):
 *  - bytes: nativeSize, then nativeDecode into a bitmap of the size the app makes for a sample;
 *  - book:  nativeOpenFile -> nativePageCount -> nativePageSize/nativeDecodePage per page -> nativeClose.
 */
#include <stdint.h>
#include <string.h>
#include <jni.h>
#include "fakejni.h"
#include "scratch.h"

jintArray Java_com_foobnix_ext_NativeTiff_nativeSize(JNIEnv *, jclass, jbyteArray);
jboolean Java_com_foobnix_ext_NativeTiff_nativeDecode(JNIEnv *, jclass, jbyteArray, jint, jobject);
jlong Java_com_foobnix_ext_NativeTiff_nativeOpenFile(JNIEnv *, jclass, jbyteArray);
jint Java_com_foobnix_ext_NativeTiff_nativePageCount(JNIEnv *, jclass, jlong);
jintArray Java_com_foobnix_ext_NativeTiff_nativePageSize(JNIEnv *, jclass, jlong, jint);
jboolean Java_com_foobnix_ext_NativeTiff_nativeDecodePage(JNIEnv *, jclass, jlong, jint, jint, jobject);
void Java_com_foobnix_ext_NativeTiff_nativeClose(JNIEnv *, jclass, jlong);

#define MAX_PAGES 4
/* the app samples a page down to fit the screen; keep the bitmap within ~1M pixels */
#define MAX_PIXELS (1024 * 1024)

static jobject bitmap_for(jintArray size, jint *sample)
{
    if (fj_length(size) != 2)
        return NULL;
    jint *wh = fj_data(size);
    uint64_t w = (uint64_t)wh[0], h = (uint64_t)wh[1];
    uint64_t s = 1;
    while (((w + s - 1) / s) * ((h + s - 1) / s) > MAX_PIXELS)
        s *= 2;
    *sample = (jint)s;
    return fj_bitmap((uint32_t)((w + s - 1) / s), (uint32_t)((h + s - 1) / s));
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    JNIEnv *env = fj_env();
    jint sample;

    jbyteArray bytes = fj_bytes(data, size);
    jobject bm = bitmap_for(Java_com_foobnix_ext_NativeTiff_nativeSize(env, NULL, bytes), &sample);
    if (bm)
        Java_com_foobnix_ext_NativeTiff_nativeDecode(env, NULL, bytes, sample, bm);

    char path[4200];
    scratch_write("book.tif", data, size, path, sizeof path);
    jlong h = Java_com_foobnix_ext_NativeTiff_nativeOpenFile(env, NULL, fj_bytes(path, strlen(path)));
    if (h) {
        jint pages = Java_com_foobnix_ext_NativeTiff_nativePageCount(env, NULL, h);
        for (jint p = 0; p < pages && p < MAX_PAGES; p++) {
            jobject pb = bitmap_for(Java_com_foobnix_ext_NativeTiff_nativePageSize(env, NULL, h, p), &sample);
            if (pb)
                Java_com_foobnix_ext_NativeTiff_nativeDecodePage(env, NULL, h, p, sample, pb);
        }
        Java_com_foobnix_ext_NativeTiff_nativeClose(env, NULL, h);
    }
    fj_reset();
    return 0;
}
