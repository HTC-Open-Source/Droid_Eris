/*
 Copyright 2009, HTC Inc

 Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 *  * Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 *  * Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS ``AS IS'' AND ANY
 * EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
 * CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
 * EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
 * PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
 * PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
 * OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
 * OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

#ifndef HTC_WEBCORE_H_
#define HTC_WEBCORE_H_

#include "HTMLNames.h"
#include "HTMLElement.h"
#include "HTMLInputElement.h"
#include "EventHandler.h"
#include "HitTestResult.h"

namespace android {
    class htcWebCore {
    private:
        static bool isTextImageNode(WebCore::Node *pNode);
        static bool isFlashLiteNode(JNIEnv *env, jobject obj, WebCore::Node *pNode);
        static bool isTextImageFlashLiteNode(JNIEnv *env, jobject obj, WebCore::Node *pNode);

    public:
        static jobject nativeGetNodeRect(JNIEnv *env, jobject obj, int pointer, bool absolute, int defaultTextWidth);
        static jint nativeSmartTouchUp(JNIEnv *env, jobject obj, int x, int y);
        static int GetScopeNode(JNIEnv *env, jobject obj, int pointer);
        static jstring nativeSaveImage(JNIEnv *env, jobject obj, jint x, jint y, jstring path, bool getExtension);
        static bool nativeisImageNode(JNIEnv *env, jobject obj, int pointer);
        static bool nativeisTextNode(JNIEnv *env, jobject obj, int pointer);
        static void nativeSetSkiaFontCacheSize(JNIEnv *env, jobject obj, jlong lCacheSize_Byte);
        static jint nativeFindParagraphBound(JNIEnv *env, jobject obj, int x, int y, bool onlyTextNode, jobject rect);
        static jobject nativeSelectParagraphText(JNIEnv *env, jobject obj, int startNodePtr, int endNodePtr, jobject jSelectRect);
        static jint nativeGetHeaderRect(JNIEnv *env, jobject obj, jobject rect);
        static jint nativeGetGDInputBoxRect(JNIEnv *env, jobject obj, jobject rect);

        static bool nativeHasRssFeed(JNIEnv *env, jobject obj);
        static jobject nativeGetRssFeed(JNIEnv *env, jobject obj);
    };
}  // namespace android

#endif /* HTC_WEBCORE_H_ */
