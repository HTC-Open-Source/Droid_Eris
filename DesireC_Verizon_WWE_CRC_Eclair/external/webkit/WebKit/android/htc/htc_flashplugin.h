/*
 * Copyright 2009, HTC Inc
 *
 * Redistribution and use in source and binary forms, with or without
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
#ifndef HTC_FLASHPLUGIN_H_
#define HTC_FLASHPLUGIN_H_

#include "WebViewCore.h"
#include "android_npapi.h"

namespace WebCore {
    class ScrollView;
    class String;
}

struct PluginWidgetAndroid;
class SkPicture;
class SkIRect;
class WebViewCore;

namespace android {
    class htcFlashPlugin {

        public:
            htcFlashPlugin(JNIEnv* env, jobject javaFlashPlugin, jobject viewImpl);
            ~htcFlashPlugin();

            // helper function
            static htcFlashPlugin* getHTCFlashPlugin(WebViewCore* view);
            static htcFlashPlugin* getHTCFlashPlugin(const WebCore::ScrollView* view);

            SkIRect getVisibleRect() {return m_visibleRect;}
            void setVisibleRect(ANPRectI rect);

            void sendNotifyPluginsProgressFinished();
            void pausePlugins();
            void resumePlugins();
            void interruptStopPlugins();
            void interruptResumePlugins();
            void pauseDoPlay();
            void resumeDoPlay();
            void sendVisibleRectToPlugin(int l, int t, int r, int b);
            WebCore::String pluginHitTest(int x, int y);
            bool isFlashPlayerEnabled();
            void updatePluginViewRect();
            bool isProgressFinished();
            void setPluginErrorMsg(int errorType);
            void doPlay();
            void stopPlugins(PluginWidgetAndroid *pExcept);

            // full screen playback
            int     _pluginGetView(int posX, int posY);
            bool    _pluginNotifyDbTap(int pluginWidget);

            void    _pluginSetViewSize(int view, int w, int h, bool bFSBegin);
            WebCore::IntRect _pluginGetViewRect(int view);
            bool    _pluginIsValid(int view);

            // mouse event
            void fsPluginTouchEvent(int x, int y, int eventType);
            void fsPluginSendNotifyPreformRequest();
            void fsPluginSendCallbackMessage(PluginWidgetAndroid* plugin, int value, const WebCore::String &text);

            void pluginDrawCanvas(SkCanvas* canvas, float scale, int scrollX, int scrollY);
            void pluginSetNewZoomScale(float scale);

            void pluginSetFocus(int node);
            void setScrollOffset(int dx, int dy, int r, int b);
            static Mutex scrollOffsetMutex;

            WebViewCore *getWebViewCore();

            bool m_isViewActive;
            bool isViewActive() { return m_isViewActive; }
            void setViewActive (bool active) { m_isViewActive = active; }

            bool pluginSetInputText(const WebCore::String &textStr, int selStart, int selEnd, int textNav);
            void pluginSetFocus(int node, bool focus, bool initiatedByBrowser, int textNav);
            void pluginLeaveIME(int node);
            bool isPluginIMEEnabled() { return m_enableIME;}
            bool isTextSipVisible() { return m_sipVisible;}
            void setSIPVisible(bool visible);
        private:
            SkIRect m_visibleRect;
            bool m_topTab;
            bool m_progressFinished;
            PluginWidgetAndroid* m_request_text_plugin;

            struct JavaGlue;
            struct JavaGlue*       m_javaGlue;

            bool m_enableIME;
            bool m_sipVisible;
            int  m_textNav;

            jobject mWebCore;
    };
}  // namespace android

#endif /* HTC_FLASHPLUGIN_H_ */
