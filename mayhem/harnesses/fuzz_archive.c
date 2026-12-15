/*
 * Comic archives (.cbz/.cbr): drives Librera's NativeArchive JNI bridge (Builder/jni/librera_archive.c)
 * over the vendored libarchive 3.8.10 ZIP/RAR/RAR5 readers, in the order NativeArchive.java uses it:
 * open by path -> names -> sizes -> read entries -> close.
 */
#include <stdint.h>
#include <string.h>
#include <jni.h>
#include "fakejni.h"
#include "scratch.h"

jlong Java_com_foobnix_ext_NativeArchive_nativeOpen(JNIEnv *, jclass, jbyteArray);
jobjectArray Java_com_foobnix_ext_NativeArchive_nativeNames(JNIEnv *, jclass, jlong);
jlongArray Java_com_foobnix_ext_NativeArchive_nativeSizes(JNIEnv *, jclass, jlong);
jbyteArray Java_com_foobnix_ext_NativeArchive_nativeRead(JNIEnv *, jclass, jlong, jint);
void Java_com_foobnix_ext_NativeArchive_nativeClose(JNIEnv *, jclass, jlong);

#define MAX_ENTRIES 64

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    JNIEnv *env = fj_env();
    char path[4200];
    scratch_write("book.cbz", data, size, path, sizeof path);

    jlong h = Java_com_foobnix_ext_NativeArchive_nativeOpen(env, NULL, fj_bytes(path, strlen(path)));
    if (h) {
        jobjectArray names = Java_com_foobnix_ext_NativeArchive_nativeNames(env, NULL, h);
        jlongArray sizes = Java_com_foobnix_ext_NativeArchive_nativeSizes(env, NULL, h);
        jsize n = fj_length(sizes);
        (void)names;
        /* the app reads pages in order, and may go back to the first */
        for (jsize i = 0; i < n && i < MAX_ENTRIES; i++)
            Java_com_foobnix_ext_NativeArchive_nativeRead(env, NULL, h, i);
        if (n > 1)
            Java_com_foobnix_ext_NativeArchive_nativeRead(env, NULL, h, 0);
        Java_com_foobnix_ext_NativeArchive_nativeClose(env, NULL, h);
    }
    fj_reset();
    return 0;
}
