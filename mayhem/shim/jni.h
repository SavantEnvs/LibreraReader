/*
 * Minimal JNI header for running Librera's JNI bridges off-device (fuzzing / tests).
 * Only the types and JNIEnv functions the bridges call are declared; fakejni.c implements
 * them over plain heap objects. The table layout is our own (everything that uses it is
 * compiled together), so it does not need to match the real JNINativeInterface_.
 */
#ifndef LIBRERA_FAKE_JNI_H
#define LIBRERA_FAKE_JNI_H
#include <stdarg.h>
#include <stdint.h>

#define JNIEXPORT __attribute__((visibility("default")))
#define JNICALL
#define JNI_FALSE 0
#define JNI_TRUE 1
#define JNI_OK 0
#define JNI_ERR (-1)
#define JNI_COMMIT 1
#define JNI_ABORT 2
#define JNI_VERSION_1_4 0x00010004

typedef uint8_t jboolean;
typedef int8_t jbyte;
typedef uint16_t jchar;
typedef int16_t jshort;
typedef int32_t jint;
typedef int64_t jlong;
typedef float jfloat;
typedef double jdouble;
typedef jint jsize;

typedef struct _jobject *jobject;
typedef jobject jclass;
typedef jobject jstring;
typedef jobject jarray;
typedef jarray jobjectArray;
typedef jarray jbyteArray;
typedef jarray jintArray;
typedef jarray jlongArray;
typedef jarray jfloatArray;
typedef jobject jthrowable;
typedef struct _jfieldID *jfieldID;
typedef struct _jmethodID *jmethodID;

struct JNINativeInterface_;
typedef struct _JavaVM *JavaVM;
typedef const struct JNINativeInterface_ *JNIEnv;

struct JNINativeInterface_ {
    jclass (*FindClass)(JNIEnv *, const char *);
    jint (*ThrowNew)(JNIEnv *, jclass, const char *);
    jboolean (*ExceptionCheck)(JNIEnv *);
    void (*DeleteLocalRef)(JNIEnv *, jobject);
    jclass (*GetObjectClass)(JNIEnv *, jobject);
    const char *(*GetStringUTFChars)(JNIEnv *, jstring, jboolean *);
    void (*ReleaseStringUTFChars)(JNIEnv *, jstring, const char *);
    jstring (*NewStringUTF)(JNIEnv *, const char *);
    jsize (*GetArrayLength)(JNIEnv *, jarray);
    jobjectArray (*NewObjectArray)(JNIEnv *, jsize, jclass, jobject);
    jobject (*GetObjectArrayElement)(JNIEnv *, jobjectArray, jsize);
    void (*SetObjectArrayElement)(JNIEnv *, jobjectArray, jsize, jobject);
    jbyteArray (*NewByteArray)(JNIEnv *, jsize);
    jintArray (*NewIntArray)(JNIEnv *, jsize);
    jlongArray (*NewLongArray)(JNIEnv *, jsize);
    void (*GetByteArrayRegion)(JNIEnv *, jbyteArray, jsize, jsize, jbyte *);
    void (*SetByteArrayRegion)(JNIEnv *, jbyteArray, jsize, jsize, const jbyte *);
    void (*GetIntArrayRegion)(JNIEnv *, jintArray, jsize, jsize, jint *);
    void (*SetIntArrayRegion)(JNIEnv *, jintArray, jsize, jsize, const jint *);
    void (*GetLongArrayRegion)(JNIEnv *, jlongArray, jsize, jsize, jlong *);
    void (*SetLongArrayRegion)(JNIEnv *, jlongArray, jsize, jsize, const jlong *);
    jfieldID (*GetFieldID)(JNIEnv *, jclass, const char *, const char *);
    jmethodID (*GetMethodID)(JNIEnv *, jclass, const char *, const char *);
    jint (*GetIntField)(JNIEnv *, jobject, jfieldID);
    void (*SetIntField)(JNIEnv *, jobject, jfieldID, jint);
    jfloat (*GetFloatField)(JNIEnv *, jobject, jfieldID);
    jobject (*NewObject)(JNIEnv *, jclass, jmethodID, ...);
    jboolean (*CallBooleanMethod)(JNIEnv *, jobject, jmethodID, ...);
    void *(*GetPrimitiveArrayCritical)(JNIEnv *, jarray, jboolean *);
    void (*ReleasePrimitiveArrayCritical)(JNIEnv *, jarray, void *, jint);
    jfloat *(*GetFloatArrayElements)(JNIEnv *, jfloatArray, jboolean *);
    void (*ReleaseFloatArrayElements)(JNIEnv *, jfloatArray, jfloat *, jint);
    jfloatArray (*NewFloatArray)(JNIEnv *, jsize);
    void (*SetFloatField)(JNIEnv *, jobject, jfieldID, jfloat);
    void (*SetObjectField)(JNIEnv *, jobject, jfieldID, jobject);
};

#endif
