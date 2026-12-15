/*
 * Books MuPDF opens (built as fuzz_pdf, fuzz_epub, fuzz_fb2, fuzz_html, fuzz_cbz, fuzz_xps and
 * fuzz_svg: BOOK_NAME picks the file name, and MuPDF picks the format by its extension, as for a
 * book the app opens; fuzz_image, built with IMAGE_BOOK, takes the extension of a single-image
 * book from the first input byte and the image from the rest): drives Librera's MuPDF JNI glue (Builder/jni/libmupdf_librera_1_28_6.c) over MuPDF
 * 1.28.6 with Librera's patched files overlaid (pdf-xref.c, html/css/epub, xml, unzip, fonts, images, openjpeg), in the
 * order MuPdfDocument/MuPdfOutline/MuPdfPage/MuPdfLinks.java call it: open -> getPageCount ->
 * getMeta -> outline open/walk/free -> per page: open, bounds, annotations, links, text, render,
 * free -> document free. For PDF, outline free before document free and getAnnotationsInternal are the
 * paths upstream's crash fixes aef3927 and 718686a changed.
 */
#include <stdint.h>
#include <string.h>
#include <jni.h>
#include "fakejni.h"
#include "scratch.h"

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
jobjectArray P(MuPdfPage_text116)(JNIEnv *, jobject, jlong, jlong);
void P(MuPdfPage_renderPage)(JNIEnv *, jobject, jlong, jlong, jintArray, jfloatArray, jintArray, jint, jint, jint);
jlong P(MuPdfLinks_getFirstPageLink)(JNIEnv *, jclass, jlong, jlong);
jlong P(MuPdfLinks_getNextPageLink)(JNIEnv *, jclass, jlong);
jint P(MuPdfLinks_getPageLinkType)(JNIEnv *, jclass, jlong, jlong);
jstring P(MuPdfLinks_getPageLinkUrl)(JNIEnv *, jclass, jlong);
jint P(MuPdfLinks_getPageLinkTargetPage)(JNIEnv *, jclass, jlong, jlong);

#ifndef BOOK_NAME
#define BOOK_NAME "book.pdf"
#endif
#ifdef IMAGE_BOOK
/* the single images Librera opens through MuPDF's image document handler (muimg.c) */
static const char *const IMAGE_EXTS[] = { "png", "jpg", "webp", "jp2", "gif", "bmp", "tif", "pnm", "jb2", "psd", "jxr" };
#endif
#define MAX_PAGES 3
#define MAX_OUTLINE 256
#define MAX_LINKS 64
#define RENDER 128 /* the rendered tile is at most RENDER x RENDER */

static int outline_seen;

static void walk_outline(JNIEnv *env, jlong doc, jlong item, int depth)
{
    for (; item && outline_seen < MAX_OUTLINE && depth < 32; item = P(MuPdfOutline_getNext)(env, NULL, item)) {
        outline_seen++;
        P(MuPdfOutline_getTitle)(env, NULL, doc, item);
        walk_outline(env, doc, P(MuPdfOutline_getChild)(env, NULL, item), depth + 1);
    }
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    JNIEnv *env = fj_env();
    char path[4200];
#ifdef IMAGE_BOOK
    if (size < 1)
        return -1;
    char name[32];
    snprintf(name, sizeof name, "book.%s", IMAGE_EXTS[data[0] % (sizeof IMAGE_EXTS / sizeof *IMAGE_EXTS)]);
    data++, size--;
    scratch_write(name, data, size, path, sizeof path);
#else
    scratch_write(BOOK_NAME, data, size, path, sizeof path);
#endif

    /* the arguments the app passes for a book with the default settings */
    jlong doc = P(MuPdfDocument_open)(env, NULL, 64, 0, fj_string(path), fj_string(""),
                                      fj_string("body{margin:1em}"), 1, 1.0f, 8, fj_string(""), 0);
    if (!doc) {
        fj_reset();
        return 0;
    }
    jint pages = P(MuPdfDocument_getPageCount)(env, NULL, doc, 600, 800, 16);
    P(MuPdfDocument_getMeta)(env, NULL, doc, fj_string("info:Title"));
    P(MuPdfDocument_getMeta)(env, NULL, doc, fj_string("info:Author"));

    outline_seen = 0;
    walk_outline(env, doc, P(MuPdfOutline_open)(env, NULL, doc), 0);
    P(MuPdfOutline_free)(env, NULL, doc);

    /* MuPdfDocument.java opens page n as MuPdfPage.open(doc, n + 1): the glue's page numbers are 1-based */
    for (jint p = 1; p <= pages && p <= MAX_PAGES; p++) {
        jlong page = P(MuPdfPage_open)(env, NULL, doc, p);
        if (!page)
            continue;
        jfloatArray bounds = fj_floats(4);
        P(MuPdfPage_getBounds)(env, NULL, doc, page, bounds);
        P(MuPdfPage_getAnnotationsInternal)(env, NULL, doc, page, NULL);

        int n = 0;
        for (jlong l = P(MuPdfLinks_getFirstPageLink)(env, NULL, doc, page); l && n < MAX_LINKS;
             l = P(MuPdfLinks_getNextPageLink)(env, NULL, l), n++) {
            /* as MuPdfLinks.java: type 1 is an external link (its URL), 0 an internal one (its page) */
            jint type = P(MuPdfLinks_getPageLinkType)(env, NULL, doc, l);
            if (type == 1)
                P(MuPdfLinks_getPageLinkUrl)(env, NULL, l);
            else if (type == 0)
                P(MuPdfLinks_getPageLinkTargetPage)(env, NULL, doc, l);
        }
        P(MuPdfPage_text116)(env, NULL, doc, page);

        /* fit the page into a RENDER x RENDER tile, as the app scales a page to the view */
        float *b = fj_data(bounds);
        float w = b[2] - b[0], h = b[3] - b[1];
        float scale = 1.0f;
        if (w > 0 && h > 0) {
            float sw = RENDER / w, sh = RENDER / h;
            scale = sw < sh ? sw : sh;
        }
        jintArray viewbox = fj_ints(4);
        jint *vb = fj_data(viewbox);
        vb[2] = RENDER;
        vb[3] = RENDER;
        jfloatArray matrix = fj_floats(6);
        float *m = fj_data(matrix);
        m[0] = scale; m[3] = scale; m[4] = -b[0] * scale; m[5] = -b[1] * scale;
        P(MuPdfPage_renderPage)(env, NULL, doc, page, viewbox, matrix, fj_ints(RENDER * RENDER), -1, -1, -1);
        P(MuPdfPage_free)(env, NULL, doc, page);
    }
    P(MuPdfDocument_free)(env, NULL, doc);
    fj_reset();
    return 0;
}
