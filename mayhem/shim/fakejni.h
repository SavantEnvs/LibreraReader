/* Helpers the harnesses use to make Java objects for the fake JNIEnv (see jni.h). */
#ifndef LIBRERA_FAKEJNI_H
#define LIBRERA_FAKEJNI_H
#include <stddef.h>
#include <stdint.h>
#include <jni.h>

JNIEnv *fj_env(void);
jbyteArray fj_bytes(const void *data, size_t len);
jstring fj_string(const char *s);
jobject fj_bitmap(uint32_t width, uint32_t height);
/* the RGBA pixels of a bitmap, width*height*4 bytes */
uint8_t *fj_bitmap_pixels(jobject bitmap);
jintArray fj_ints(jsize n);
jfloatArray fj_floats(jsize n);
/* element count and storage of a primitive or object array; NULL for NULL */
jsize fj_length(jarray a);
void *fj_data(jarray a);
/* an object made by NewObject: its constructor's arguments, read by the signature given to
   GetMethodID (F/D as f, integers as i, objects and arrays as l), and, for a java.util.ArrayList,
   the items added to it; 0 for anything else */
typedef union { double f; long long i; jobject l; } fj_value;
int fj_nargs(jobject o);
fj_value fj_arg(jobject o, int i);
jsize fj_list_size(jobject list);
jobject fj_list_get(jobject list, jsize i);
/* frees every object made since the last reset: call once per input */
void fj_reset(void);
#endif
