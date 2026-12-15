/*
 * Functional test driver for Librera's MuPDF JNI glue (Builder/jni/libmupdf_librera_1_28_6.c over
 * MuPDF 1.28.6 with Librera's ~mupdf-1.28.6 overlay, built with normal flags). It prints what Java
 * would get back so mayhem/test.sh can diff it against golden output. A separate binary from
 * jni_selftest because MuPDF's bundled libjpeg and the system libjpeg libtiff uses clash.
 *   mupdf_selftest <file> - the MuPDF glue, in the order fuzz_mupdf.c (and the app) calls it:
 *                                  open, page count, title/author, the outline titles (indented by
 *                                  level) then outline free, and per page its bounds, annotations
 *                                  (type, rect, contents), links (URL or target page), text, and
 *                                  the counts of white, black and other pixels of a 128x128 render
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <jni.h>
#include "fakejni.h"

#define P(name) Java_org_ebookdroid_droids_mupdf_codec_##name
jlong P(MuPdfDocument_open)(JNIEnv *, jclass, jint, jint, jstring, jstring, jstring, jint, jfloat, jint, jstring, jint);
void P(MuPdfDocument_free)(JNIEnv *, jclass, jlong);
jint P(MuPdfDocument_getPageCount)(JNIEnv *, jclass, jlong, jint, jint, jint);
jstring P(MuPdfDocument_getMeta)(JNIEnv *, jclass, jlong, jstring);
jlong P(MuPdfOutline_open)(JNIEnv *, jclass, jlong);
void P(MuPdfOutline_free)(JNIEnv *, jclass, jlong);
jstring P(MuPdfOutline_getTitle)(JNIEnv *, jclass, jlong, jlong);
jlong P(MuPdfOutline_getNext)(JNIEnv *, jclass, jlong);
jlong P(MuPdfOutline_getChild)(JNIEnv *, jclass, jlong);
jlong P(MuPdfPage_open)(JNIEnv *, jclass, jlong, jint);
void P(MuPdfPage_free)(JNIEnv *, jclass, jlong, jlong);
void P(MuPdfPage_getBounds)(JNIEnv *, jclass, jlong, jlong, jfloatArray);
jobjectArray P(MuPdfPage_getAnnotationsInternal)(JNIEnv *, jobject, jlong, jlong, jobjectArray);
jobject P(MuPdfPage_text116)(JNIEnv *, jobject, jlong, jlong);
void P(MuPdfPage_renderPage)(JNIEnv *, jobject, jlong, jlong, jintArray, jfloatArray, jintArray, jint, jint, jint);
jlong P(MuPdfLinks_getFirstPageLink)(JNIEnv *, jclass, jlong, jlong);
jlong P(MuPdfLinks_getNextPageLink)(JNIEnv *, jclass, jlong);
jint P(MuPdfLinks_getPageLinkType)(JNIEnv *, jclass, jlong, jlong);
jstring P(MuPdfLinks_getPageLinkUrl)(JNIEnv *, jclass, jlong);
jint P(MuPdfLinks_getPageLinkTargetPage)(JNIEnv *, jclass, jlong, jlong);

static const char *jstr(jstring s, char *buf, size_t n)
{
    if (!s)
        return "(null)";
    snprintf(buf, n, "%.*s", (int)fj_length(s), (const char *)fj_data(s));
    return buf;
}

static void mupdf_outline(JNIEnv *env, jlong doc, jlong item, int depth)
{
    char buf[512];
    for (; item && depth < 32; item = P(MuPdfOutline_getNext)(env, NULL, item)) {
        printf("outline %*s%s\n", 2 * depth, "", jstr(P(MuPdfOutline_getTitle)(env, NULL, doc, item), buf, sizeof buf));
        mupdf_outline(env, doc, P(MuPdfOutline_getChild)(env, NULL, item), depth + 1);
    }
}

#define RENDER 128
static int mupdf(JNIEnv *env, const char *path)
{
    char buf[2048];
    /* the arguments the app passes for a book with the default settings, as fuzz_mupdf.c */
    jlong doc = P(MuPdfDocument_open)(env, NULL, 64, 0, fj_string(path), fj_string(""),
                                      fj_string("body{margin:1em}"), 1, 1.0f, 8, fj_string(""), 0);
    if (!doc) { printf("open failed\n"); return 0; }
    jint pages = P(MuPdfDocument_getPageCount)(env, NULL, doc, 600, 800, 16);
    printf("pages %d\n", pages);
    printf("title %s\n", jstr(P(MuPdfDocument_getMeta)(env, NULL, doc, fj_string("info:Title")), buf, sizeof buf));
    printf("author %s\n", jstr(P(MuPdfDocument_getMeta)(env, NULL, doc, fj_string("info:Author")), buf, sizeof buf));
    mupdf_outline(env, doc, P(MuPdfOutline_open)(env, NULL, doc), 0);
    P(MuPdfOutline_free)(env, NULL, doc);
    printf("outline freed\n");

    /* MuPdfDocument.java opens page n as MuPdfPage.open(doc, n + 1): the glue's page numbers are 1-based */
    for (jint p = 1; p <= pages && p <= 4; p++) {
        jlong page = P(MuPdfPage_open)(env, NULL, doc, p);
        if (!page) { printf("page %d open failed\n", p); continue; }
        jfloatArray bounds = fj_floats(4);
        P(MuPdfPage_getBounds)(env, NULL, doc, page, bounds);
        float *b = fj_data(bounds);
        printf("page %d bounds %.1f %.1f %.1f %.1f\n", p, b[0], b[1], b[2], b[3]);

        jobjectArray annots = P(MuPdfPage_getAnnotationsInternal)(env, NULL, doc, page, NULL);
        printf("page %d annotations %s%d\n", p, annots ? "" : "null ", (int)fj_length(annots));
        for (jsize i = 0; i < fj_length(annots); i++) {
            jobject a = ((jobject *)fj_data(annots))[i];
            if (fj_nargs(a) != 6) { printf("  annotation %d: bad object\n", i); continue; }
            jbyteArray text = fj_arg(a, 5).l;
            printf("  annotation type=%lld rect=%.1f,%.1f,%.1f,%.1f contents=%.*s\n", fj_arg(a, 4).i, fj_arg(a, 0).f,
                   fj_arg(a, 1).f, fj_arg(a, 2).f, fj_arg(a, 3).f, (int)fj_length(text), text ? (char *)fj_data(text) : "");
        }

        int n = 0;
        for (jlong l = P(MuPdfLinks_getFirstPageLink)(env, NULL, doc, page); l && n < 64;
             l = P(MuPdfLinks_getNextPageLink)(env, NULL, l), n++) {
            jint type = P(MuPdfLinks_getPageLinkType)(env, NULL, doc, l);
            /* as MuPdfLinks.java: type 1 is an external link (its URL), 0 an internal one (its page) */
            if (type == 1)
                printf("  link url %s\n", jstr(P(MuPdfLinks_getPageLinkUrl)(env, NULL, l), buf, sizeof buf));
            else if (type == 0)
                printf("  link page %d\n", P(MuPdfLinks_getPageLinkTargetPage)(env, NULL, doc, l));
            else
                printf("  link type=%d\n", type);
        }

        /* the page text: TextChar(x0, y0, x1, y1, c) per character, a space after each line */
        jobject chars = P(MuPdfPage_text116)(env, NULL, doc, page);
        size_t k = 0;
        for (jsize i = 0; i < fj_list_size(chars) && k + 8 < sizeof buf; i++) {
            jobject c = fj_list_get(chars, i);
            long long ch = fj_nargs(c) == 5 ? fj_arg(c, 4).i : '?';
            if (ch >= 0x20 && ch < 0x7f)
                buf[k++] = (char)ch;
            else
                k += (size_t)snprintf(buf + k, sizeof buf - k, "\\u%04llx", ch);
        }
        buf[k] = 0;
        printf("  text %s\"%s\"\n", chars ? "" : "null ", buf);

        /* render it into a RENDER x RENDER tile, as fuzz_mupdf.c */
        float w = b[2] - b[0], h = b[3] - b[1], scale = 1.0f;
        if (w > 0 && h > 0)
            scale = RENDER / w < RENDER / h ? RENDER / w : RENDER / h;
        jintArray viewbox = fj_ints(4);
        jint *vb = fj_data(viewbox);
        vb[2] = RENDER;
        vb[3] = RENDER;
        jfloatArray matrix = fj_floats(6);
        float *m = fj_data(matrix);
        m[0] = scale; m[3] = scale; m[4] = -b[0] * scale; m[5] = -b[1] * scale;
        jintArray pixels = fj_ints(RENDER * RENDER);
        P(MuPdfPage_renderPage)(env, NULL, doc, page, viewbox, matrix, pixels, -1, -1, -1);
        int white = 0, black = 0;
        for (int i = 0; i < RENDER * RENDER; i++) {
            uint32_t px = ((uint32_t *)fj_data(pixels))[i] & 0xffffff;
            white += px == 0xffffff;
            black += px == 0;
        }
        printf("  render white=%d black=%d other=%d\n", white, black, RENDER * RENDER - white - black);
        P(MuPdfPage_free)(env, NULL, doc, page);
    }
    P(MuPdfDocument_free)(env, NULL, doc);
    printf("closed\n");
    return 0;
}

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "usage: %s <book>\n", argv[0]);
        return 2;
    }
    return mupdf(fj_env(), argv[1]);
}
