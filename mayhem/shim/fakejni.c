/*
 * A fake JNIEnv over plain heap objects, enough for Librera's JNI bridges to run in a fuzzer
 * or a test without a JVM. Every object lives until fj_reset(), which the harness calls after
 * each input, so nothing is kept from one input to the next. Out-of-range array accesses
 * abort (a real JVM would throw ArrayIndexOutOfBoundsException and the bridge would carry on
 * with garbage; here that is a bug worth a report).
 */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <jni.h>
#include <android/bitmap.h>
#include <android/log.h>

#include "fakejni.h"

enum kind { K_CLASS, K_STRING, K_ARRAY, K_OBJARRAY, K_BITMAP, K_OBJECT };

#define FJ_MAX_ARGS 8
struct _jobject {
    enum kind kind;
    jsize len;
    size_t esz;
    void *data;
    uint32_t w, h;
    /* K_OBJECT: the constructor's arguments, and the items add()ed to it (java.util.ArrayList) */
    int nargs;
    fj_value args[FJ_MAX_ARGS];
    jobject *items;
    jsize nitems, cap;
    struct _jobject *next;
};

static struct _jobject *objects;

static struct _jobject *new_obj(enum kind kind, jsize len, size_t esz)
{
    struct _jobject *o = calloc(1, sizeof *o);
    if (!o || len < 0)
        abort();
    o->kind = kind;
    o->len = len;
    o->esz = esz;
    o->data = calloc((size_t)len + 1, esz ? esz : 1);
    if (!o->data)
        abort();
    o->next = objects;
    objects = o;
    return o;
}

void fj_reset(void)
{
    while (objects) {
        struct _jobject *n = objects->next;
        free(objects->data);
        free(objects->items);
        free(objects);
        objects = n;
    }
}

static void check_region(jarray a, jsize start, jsize n, size_t esz)
{
    if (!a || a->kind != K_ARRAY || a->esz != esz || start < 0 || n < 0 || start > a->len || n > a->len - start) {
        fprintf(stderr, "fakejni: array region out of bounds\n");
        abort();
    }
}

static jclass FindClass(JNIEnv *e, const char *name) { (void)e; (void)name; return new_obj(K_CLASS, 0, 1); }
static jint ThrowNew(JNIEnv *e, jclass c, const char *m) { (void)e; (void)c; (void)m; return 0; }
static jboolean ExceptionCheck(JNIEnv *e) { (void)e; return JNI_FALSE; }
static void DeleteLocalRef(JNIEnv *e, jobject o) { (void)e; (void)o; }
static jclass GetObjectClass(JNIEnv *e, jobject o) { (void)o; return FindClass(e, ""); }
static const char *GetStringUTFChars(JNIEnv *e, jstring s, jboolean *copy)
{
    (void)e;
    if (copy)
        *copy = JNI_FALSE;
    return s ? (const char *)s->data : NULL;
}
static void ReleaseStringUTFChars(JNIEnv *e, jstring s, const char *c) { (void)e; (void)s; (void)c; }
static jstring NewStringUTF(JNIEnv *e, const char *s) { (void)e; return fj_string(s); }
static jsize GetArrayLength(JNIEnv *e, jarray a) { (void)e; return fj_length(a); }
static jobjectArray NewObjectArray(JNIEnv *e, jsize n, jclass c, jobject init)
{
    (void)e; (void)c;
    struct _jobject *o = new_obj(K_OBJARRAY, n, sizeof(jobject));
    for (jsize i = 0; i < n; i++)
        ((jobject *)o->data)[i] = init;
    return o;
}
static void check_index(jobjectArray a, jsize i)
{
    if (!a || a->kind != K_OBJARRAY || i < 0 || i >= a->len) {
        fprintf(stderr, "fakejni: object array index out of bounds\n");
        abort();
    }
}
static jobject GetObjectArrayElement(JNIEnv *e, jobjectArray a, jsize i) { (void)e; check_index(a, i); return ((jobject *)a->data)[i]; }
static void SetObjectArrayElement(JNIEnv *e, jobjectArray a, jsize i, jobject v) { (void)e; check_index(a, i); ((jobject *)a->data)[i] = v; }
static jbyteArray NewByteArray(JNIEnv *e, jsize n) { (void)e; return new_obj(K_ARRAY, n, sizeof(jbyte)); }
static jintArray NewIntArray(JNIEnv *e, jsize n) { (void)e; return new_obj(K_ARRAY, n, sizeof(jint)); }
static jlongArray NewLongArray(JNIEnv *e, jsize n) { (void)e; return new_obj(K_ARRAY, n, sizeof(jlong)); }

#define REGION(T, Name)                                                                     \
    static void Get##Name##ArrayRegion(JNIEnv *e, jarray a, jsize s, jsize n, T *buf)       \
    {                                                                                       \
        (void)e; check_region(a, s, n, sizeof(T));                                         \
        memcpy(buf, (T *)a->data + s, (size_t)n * sizeof(T));                              \
    }                                                                                       \
    static void Set##Name##ArrayRegion(JNIEnv *e, jarray a, jsize s, jsize n, const T *buf) \
    {                                                                                       \
        (void)e; check_region(a, s, n, sizeof(T));                                         \
        memcpy((T *)a->data + s, buf, (size_t)n * sizeof(T));                              \
    }
REGION(jbyte, Byte)
REGION(jint, Int)
REGION(jlong, Long)

/* Fields read back as 0 and writes are dropped: the bridges only use them to hand results
   (sizes, flags) back to Java objects the harness does not look at. */
static struct _jfieldID { int unused; } the_field;
static jfieldID GetFieldID(JNIEnv *e, jclass c, const char *n, const char *s) { (void)e; (void)c; (void)n; (void)s; return &the_field; }
static jint GetIntField(JNIEnv *e, jobject o, jfieldID f) { (void)e; (void)o; (void)f; return 0; }
static void SetIntField(JNIEnv *e, jobject o, jfieldID f, jint v) { (void)e; (void)o; (void)f; (void)v; }
static jfloat GetFloatField(JNIEnv *e, jobject o, jfieldID f) { (void)e; (void)o; (void)f; return 0; }

/* A method is its name and signature. They are interned for the life of the process (the
   bridges may cache a jmethodID), so that NewObject can record the constructor's arguments
   and CallBooleanMethod can do what ArrayList.add does; a method past the table's end gets
   the generic one, whose calls are dropped. */
struct _jmethodID { char name[32]; char sig[96]; };
static struct _jmethodID methods[64], the_method;
static int nmethods;
static jmethodID GetMethodID(JNIEnv *e, jclass c, const char *n, const char *s)
{
    (void)e; (void)c;
    for (int i = 0; i < nmethods; i++)
        if (!strcmp(methods[i].name, n) && !strcmp(methods[i].sig, s))
            return &methods[i];
    if (nmethods == (int)(sizeof methods / sizeof *methods) || strlen(n) >= sizeof the_method.name ||
        strlen(s) >= sizeof the_method.sig)
        return &the_method;
    strcpy(methods[nmethods].name, n);
    strcpy(methods[nmethods].sig, s);
    return &methods[nmethods++];
}
static jobject NewObject(JNIEnv *e, jclass c, jmethodID m, ...)
{
    (void)e; (void)c;
    struct _jobject *o = new_obj(K_OBJECT, 0, 1);
    va_list ap;
    va_start(ap, m);
    for (const char *p = m->sig + (m->sig[0] == '('); *p && *p != ')' && o->nargs < FJ_MAX_ARGS; p++) {
        fj_value *v = &o->args[o->nargs++];
        switch (*p) {
        case 'F': case 'D': v->f = va_arg(ap, double); break;
        case 'J': v->i = va_arg(ap, jlong); break;
        case 'Z': case 'B': case 'C': case 'S': case 'I': v->i = va_arg(ap, int); break;
        case '[': case 'L':
            while (*p == '[') p++;
            if (*p == 'L') while (*p && *p != ';') p++;
            v->l = va_arg(ap, jobject);
            break;
        default: o->nargs--; goto done; /* not a JNI type: stop reading */
        }
    }
done:
    va_end(ap);
    return o;
}
static jboolean CallBooleanMethod(JNIEnv *e, jobject o, jmethodID m, ...)
{
    (void)e;
    if (o && o->kind == K_OBJECT && !strcmp(m->name, "add") && !strcmp(m->sig, "(Ljava/lang/Object;)Z")) {
        va_list ap;
        va_start(ap, m);
        jobject item = va_arg(ap, jobject);
        va_end(ap);
        if (o->nitems == o->cap) {
            o->cap = o->cap ? o->cap * 2 : 16;
            o->items = realloc(o->items, (size_t)o->cap * sizeof *o->items);
            if (!o->items)
                abort();
        }
        o->items[o->nitems++] = item;
    }
    return JNI_TRUE;
}

static void *GetPrimitiveArrayCritical(JNIEnv *e, jarray a, jboolean *copy)
{
    (void)e;
    if (copy)
        *copy = JNI_FALSE;
    if (!a || a->kind != K_ARRAY) {
        fprintf(stderr, "fakejni: not a primitive array\n");
        abort();
    }
    return a->data;
}
static void ReleasePrimitiveArrayCritical(JNIEnv *e, jarray a, void *p, jint mode) { (void)e; (void)a; (void)p; (void)mode; }
static jfloat *GetFloatArrayElements(JNIEnv *e, jfloatArray a, jboolean *copy) { return GetPrimitiveArrayCritical(e, a, copy); }
static void ReleaseFloatArrayElements(JNIEnv *e, jfloatArray a, jfloat *p, jint mode) { (void)e; (void)a; (void)p; (void)mode; }
static jfloatArray NewFloatArray(JNIEnv *e, jsize n) { (void)e; return new_obj(K_ARRAY, n, sizeof(jfloat)); }

static void SetFloatField(JNIEnv *e, jobject o, jfieldID f, jfloat v) { (void)e; (void)o; (void)f; (void)v; }
static void SetObjectField(JNIEnv *e, jobject o, jfieldID f, jobject v) { (void)e; (void)o; (void)f; (void)v; }

static const struct JNINativeInterface_ table = {
    FindClass, ThrowNew, ExceptionCheck, DeleteLocalRef, GetObjectClass,
    GetStringUTFChars, ReleaseStringUTFChars, NewStringUTF, GetArrayLength,
    NewObjectArray, GetObjectArrayElement, SetObjectArrayElement,
    NewByteArray, NewIntArray, NewLongArray,
    GetByteArrayRegion, SetByteArrayRegion, GetIntArrayRegion, SetIntArrayRegion,
    GetLongArrayRegion, SetLongArrayRegion,
    GetFieldID, GetMethodID, GetIntField, SetIntField, GetFloatField, NewObject, CallBooleanMethod,
    GetPrimitiveArrayCritical, ReleasePrimitiveArrayCritical, GetFloatArrayElements,
    ReleaseFloatArrayElements, NewFloatArray, SetFloatField, SetObjectField,
};
static JNIEnv env = &table;

JNIEnv *fj_env(void) { return &env; }

jbyteArray fj_bytes(const void *data, size_t len)
{
    struct _jobject *o = new_obj(K_ARRAY, (jsize)len, 1);
    if (len)
        memcpy(o->data, data, len);
    return o;
}

jstring fj_string(const char *s)
{
    size_t n = strlen(s);
    struct _jobject *o = new_obj(K_STRING, (jsize)n, 1);
    memcpy(o->data, s, n);
    return o;
}

jobject fj_bitmap(uint32_t w, uint32_t h)
{
    struct _jobject *o = new_obj(K_BITMAP, (jsize)((size_t)w * h), 4);
    o->w = w;
    o->h = h;
    return o;
}

uint8_t *fj_bitmap_pixels(jobject b) { return b ? (uint8_t *)b->data : NULL; }
jsize fj_length(jarray a) { return a ? a->len : 0; }
jintArray fj_ints(jsize n) { return NewIntArray(&env, n); }
jfloatArray fj_floats(jsize n) { return NewFloatArray(&env, n); }
void *fj_data(jarray a) { return a ? a->data : NULL; }
int fj_nargs(jobject o) { return o && o->kind == K_OBJECT ? o->nargs : 0; }
fj_value fj_arg(jobject o, int i)
{
    if (i < 0 || i >= fj_nargs(o)) {
        fprintf(stderr, "fakejni: no constructor argument %d\n", i);
        abort();
    }
    return o->args[i];
}
jsize fj_list_size(jobject o) { return o && o->kind == K_OBJECT ? o->nitems : 0; }
jobject fj_list_get(jobject o, jsize i)
{
    if (i < 0 || i >= fj_list_size(o)) {
        fprintf(stderr, "fakejni: list index out of bounds\n");
        abort();
    }
    return o->items[i];
}

int AndroidBitmap_getInfo(JNIEnv *e, jobject b, AndroidBitmapInfo *info)
{
    (void)e;
    if (!b || b->kind != K_BITMAP)
        return ANDROID_BITMAP_RESULT_BAD_PARAMETER;
    info->width = b->w;
    info->height = b->h;
    info->stride = b->w * 4;
    info->format = ANDROID_BITMAP_FORMAT_RGBA_8888;
    info->flags = 0;
    return ANDROID_BITMAP_RESULT_SUCCESS;
}
int AndroidBitmap_lockPixels(JNIEnv *e, jobject b, void **addr)
{
    (void)e;
    if (!b || b->kind != K_BITMAP)
        return ANDROID_BITMAP_RESULT_BAD_PARAMETER;
    *addr = b->data;
    return ANDROID_BITMAP_RESULT_SUCCESS;
}
int AndroidBitmap_unlockPixels(JNIEnv *e, jobject b) { (void)e; (void)b; return ANDROID_BITMAP_RESULT_SUCCESS; }

int __android_log_vprint(int prio, const char *tag, const char *fmt, va_list ap)
{
    (void)prio; (void)tag; (void)fmt; (void)ap;
    return 0;
}
int __android_log_print(int prio, const char *tag, const char *fmt, ...)
{
    (void)prio; (void)tag; (void)fmt;
    return 0;
}
