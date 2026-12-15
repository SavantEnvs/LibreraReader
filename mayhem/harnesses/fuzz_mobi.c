/*
 * MOBI/AZW/PRC books: drives Librera's LibMobi.convertToEpub JNI entry point
 * (Builder/jni/libmobi-0.12/tools/mobitool.c) over the vendored libmobi 0.12: load, metadata,
 * rawml parse and the EPUB writer, written to the scratch directory and removed after each input.
 */
#include <stdint.h>
#include <jni.h>
#include "fakejni.h"
#include "scratch.h"

int Java_com_foobnix_libmobi_LibMobi_convertToEpub(JNIEnv *, jclass, jstring, jstring);

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    JNIEnv *env = fj_env();
    char in[4200], out[4200];
    scratch_write("book.mobi", data, size, in, sizeof in);
    /* the JNI entry writes <dirname(out)>/<basename(out)>.epub, i.e. <scratch>/book.epub */
    snprintf(out, sizeof out, "%s/book", scratch());
    Java_com_foobnix_libmobi_LibMobi_convertToEpub(env, NULL, fj_string(in), fj_string(out));
    scratch_rm("book.epub");
    fj_reset();
    return 0;
}
