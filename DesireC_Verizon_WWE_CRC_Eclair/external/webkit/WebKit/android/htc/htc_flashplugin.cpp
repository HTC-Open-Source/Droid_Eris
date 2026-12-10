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

#include <config.h>
#include "htc_flashplugin.h"

#include "AtomicString.h"
#include "Frame.h"
#include "FrameTree.h"
#include "FrameView.h"
#include <JNIHelp.h>
#include "KeyboardCodes.h"
#include "Node.h"
#include "Page.h"
#include "PlatformKeyboardEvent.h"
#include "PlatformString.h"
#include "PluginInfoStore.h"
#include "PluginWidgetAndroid.h"
#include "StringImpl.h"
#include "Text.h"
#include "WebCoreFrameBridge.h"
#include "WebFrameView.h"
#include <ui/KeycodeLabels.h>
#include "jni_utility.h"
#include <wtf/CurrentTime.h>
#include "PluginView.h"
#include "EditorClientAndroid.h"
#include "FrameLoaderClientAndroid.h"

#include "GraphicsJNI.h"
#include "SkCanvas.h"
#include "RenderObject.h"
#include "RenderWidget.h"
#include "HitTestResult.h"
#include "RenderLayer.h"

#if ENABLE(TOUCH_EVENTS) // Android
#include "PlatformTouchEvent.h"
#endif

#ifdef ANDROID_INSTRUMENT
#include "TimeCounter.h"
#endif

namespace android {
jfieldID    gHTCFlashPlugin;
jfieldID    gHTCFlashPluginField;
jfieldID    gWebViewCoreField;

#define GET_NATIVE_CLASS(env, obj) ((htcFlashPlugin*)env->GetIntField(obj, gHTCFlashPlugin))

struct htcFlashPlugin::JavaGlue {
    jobject     m_obj;
    jmethodID   m_fsPluginSendNotifyPreformRequest;
    jmethodID   m_fsPluginSendCallbackMessage;
    jmethodID   m_isFlashPlayerEnabled;
    jmethodID   m_setPluginErrorMsg;
    jmethodID   m_isProgressFinished;
    AutoJObject object(JNIEnv* env) {
        return getRealObject(env, m_obj);
    }
};

Mutex htcFlashPlugin::scrollOffsetMutex;

static jmethodID GetJMethod(JNIEnv* env, jclass clazz, const char name[], const char signature[])
{
    jmethodID m = env->GetMethodID(clazz, name, signature);
    LOG_ASSERT(m, "Could not find method %s", name);
    return m;
}

static jstring WebCoreStringToJString(JNIEnv *env, WebCore::String string)
{
    int length = string.length();
    if (!length)
        return 0;
    jstring ret = env->NewString((jchar *)string.characters(), length);
    env->DeleteLocalRef(ret);
    return ret;
}

htcFlashPlugin::htcFlashPlugin(JNIEnv* env, jobject javaFlashPlugin, jobject viewImpl)
{
    jclass clazz = env->GetObjectClass(javaFlashPlugin);
    m_javaGlue = new JavaGlue;
    m_javaGlue->m_obj = adoptGlobalRef(env, javaFlashPlugin);

    m_javaGlue->m_fsPluginSendCallbackMessage = GetJMethod(env, clazz, "fsPluginSendCallbackMessage", "(ILjava/lang/String;)V");

    m_javaGlue->m_setPluginErrorMsg = GetJMethod(env, clazz, "setPluginErrorMsg", "(I)V");

    m_javaGlue->m_isProgressFinished = GetJMethod(env, clazz, "isProgressFinished", "()Z");

    env->SetIntField(javaFlashPlugin, gHTCFlashPlugin, (jint)this);
    //store webcore object
    mWebCore = adoptGlobalRef(env, viewImpl);
    WebViewCore *pView = ((WebViewCore*)env->GetIntField(getRealObject(env, mWebCore).get(), gWebViewCoreField));
    m_isViewActive = true;
    m_visibleRect.setEmpty();
    m_sipVisible = false;
}


htcFlashPlugin::~htcFlashPlugin()
{
    if (m_javaGlue->m_obj) {
        JNIEnv* env = JSC::Bindings::getJNIEnv();
        env->DeleteGlobalRef(m_javaGlue->m_obj);
        m_javaGlue->m_obj = 0;
    }
    if (mWebCore) {
        JNIEnv* env = JSC::Bindings::getJNIEnv();
        env->DeleteGlobalRef(mWebCore);
        mWebCore = 0;
    }
    delete m_javaGlue;
}

WebViewCore *htcFlashPlugin::getWebViewCore()
{
    if(mWebCore != 0){
        JNIEnv* env = JSC::Bindings::getJNIEnv();
        WebViewCore *pView = ((WebViewCore*)env->GetIntField(getRealObject(env, mWebCore).get(), gWebViewCoreField));
        LOG_ASSERT(pView, "Could not find WebCore");
        return pView;
    }

    return NULL;
}

static void nativeCreate(JNIEnv *env, jobject obj, jobject viewImpl)
{
    htcFlashPlugin* flash = new htcFlashPlugin(env, obj, viewImpl);
}

static void nativeDestroy(JNIEnv *env, jobject obj)
{
    htcFlashPlugin* flash = GET_NATIVE_CLASS(env, obj);
    if(flash)
        delete flash;
}

htcFlashPlugin* htcFlashPlugin::getHTCFlashPlugin(WebViewCore* view)
{
    jobject webview =  view->getWebViewJavaObject();
    htcFlashPlugin *pThis = NULL;
    if(webview != 0){
        JNIEnv* env = JSC::Bindings::getJNIEnv();
        jobject flash = env->GetObjectField(webview, gHTCFlashPluginField);
        if(flash != 0)
        {
            pThis = GET_NATIVE_CLASS(env, flash);
            env->DeleteLocalRef(flash);
        } else {
            SkDebugf("[ERROR] getHTCFlashPlugin flash == 0");
        }
        env->DeleteLocalRef(webview);
    } else {
        SkDebugf("[ERROR] getHTCFlashPlugin webview == 0");
    }
    return pThis;
}

htcFlashPlugin* htcFlashPlugin::getHTCFlashPlugin(const WebCore::ScrollView* view)
{
    return getHTCFlashPlugin(WebViewCore::getWebViewCore(view));
}

static void PauseDoPlay(JNIEnv *env,
                                 jobject obj)
{
    htcFlashPlugin* Impl = GET_NATIVE_CLASS(env, obj);
    if(Impl != NULL)
        Impl->pauseDoPlay();
}

static void ResumeDoPlay(JNIEnv *env,
                                 jobject obj)
{
    htcFlashPlugin* Impl = GET_NATIVE_CLASS(env, obj);
    if(Impl != NULL)
        Impl->resumeDoPlay();
}

bool htcFlashPlugin::isProgressFinished() {
    JNIEnv* env = JSC::Bindings::getJNIEnv();
    jboolean result = env->CallBooleanMethod(m_javaGlue->object(env).get(), m_javaGlue->m_isProgressFinished);
    checkException(env);
    return result;
}

void htcFlashPlugin::pauseDoPlay()
{
    WebViewCore *viewImpl = getWebViewCore();
    if(viewImpl) {
        PluginWidgetAndroid** iter = viewImpl->plugins()->begin();
        PluginWidgetAndroid** stop = viewImpl->plugins()->end();

        for (; iter < stop; ++iter) {
            PluginWidgetAndroid* w = *iter;
            w->pauseDoPlay();
        }
    }

}

void htcFlashPlugin::resumeDoPlay()
{
    WebViewCore *viewImpl = getWebViewCore();
    if(viewImpl) {
        PluginWidgetAndroid** iter = viewImpl->plugins()->begin();
        PluginWidgetAndroid** stop = viewImpl->plugins()->end();

        for (; iter < stop; ++iter) {
            PluginWidgetAndroid* w = *iter;
            w->resumeDoPlay();
        }
    }
}

void htcFlashPlugin::setPluginErrorMsg(int errorType)
{
    JNIEnv* env = JSC::Bindings::getJNIEnv();
    env->CallVoidMethod(m_javaGlue->object(env).get(), m_javaGlue->m_setPluginErrorMsg, errorType);
    checkException(env);

}


static jint nativePluginGetView(JNIEnv *env, jobject obj, int posX, int posY)
{
    htcFlashPlugin* Impl = GET_NATIVE_CLASS(env, obj);
    return (jint) Impl->_pluginGetView(posX, posY);
}

static bool nativePluginNotifyDbTap(JNIEnv *env, jobject obj, int widget)
{
    htcFlashPlugin* Impl = GET_NATIVE_CLASS(env, obj);
    return Impl->_pluginNotifyDbTap(widget);
}

int htcFlashPlugin::_pluginGetView(int posX, int posY)
{
    WebViewCore *viewImpl = getWebViewCore();
    if(viewImpl) {
        WebCore::Frame* frame = viewImpl->mainFrame();
        if (frame) {
            WebCore::IntPoint point = WebCore::IntPoint(posX, posY);
            RenderLayer::m_bNeedupdateLayout = false;   // add by Johnny, for fix multi-touch issue
            WebCore::HitTestResult hitTestResult = frame->eventHandler()->hitTestResultAtPoint(point, false);
            RenderLayer::m_bNeedupdateLayout = true;   // add by Johnny, for fix multi-touch issue
            WebCore::Node* node = hitTestResult.innerNode();
            if (node) {
                SkDebugf("node found! node->renderer()->isWidget()=%d", node->renderer()->isWidget());
                RenderWidget* renderWidget = (node->renderer() && node->renderer()->isWidget()) ? static_cast<RenderWidget*>(node->renderer()) : 0;
                PluginView* pluginView = (renderWidget && renderWidget->widget()) ? static_cast<PluginView*>(renderWidget->widget()) : 0;
                PluginWidgetAndroid* widget = (pluginView != NULL) ? pluginView->platformPluginWidget() : 0;
                if (widget && widget->hitTest(posX, posY) == true)
                    return (int)widget;
            }
        }
    }
    SkDebugf("htcFlashPlugin::_pluginGetView return 0");
    return 0;
}


bool htcFlashPlugin::_pluginNotifyDbTap(int pluginWidget)
{
    WebViewCore *viewImpl = getWebViewCore();
    if(viewImpl) {
        PluginWidgetAndroid *widget = (PluginWidgetAndroid *)pluginWidget;
        return widget->notifyDbTap();
    }
    return false;
}

static jboolean nativePluginSetInputText(JNIEnv *env, jobject obj, jstring text, jint selStart, jint selEnd, jint textNav)
{
    htcFlashPlugin* Impl = GET_NATIVE_CLASS(env, obj);
    LOG_ASSERT(Impl, "Impl not set in %s", __FUNCTION__);
    WebCore::String textStr = to_string(env, text);
    return Impl->pluginSetInputText(textStr, selStart, selEnd, textNav);
}

bool htcFlashPlugin::pluginSetInputText(const WebCore::String &textStr, int selStart, int selEnd, int textNav) {
    if (m_request_text_plugin && textNav == m_textNav) {
        m_request_text_plugin->setInputText(textStr, selStart, selEnd);
        m_request_text_plugin = m_enableIME ? m_request_text_plugin : NULL;
        return true;
    }
    return false;
}

void htcFlashPlugin::fsPluginSendCallbackMessage(PluginWidgetAndroid* plugin, int value, const WebCore::String &text)
{
    m_request_text_plugin = plugin;
    JNIEnv* env = JSC::Bindings::getJNIEnv();
    jstring jTextStr = env->NewString((unsigned short *)text.characters(), text.length());
    env->CallVoidMethod(m_javaGlue->object(env).get(), m_javaGlue->m_fsPluginSendCallbackMessage, value, jTextStr);
    env->DeleteLocalRef(jTextStr);
    checkException(env);
}

static void PluginSetFocus(JNIEnv *env, jobject obj, jint node, jboolean focus, jboolean initiatedByBrowser, jint textNav)
{
    htcFlashPlugin* Impl = GET_NATIVE_CLASS(env, obj);
    LOG_ASSERT(Impl, "Impl not set in %s", __FUNCTION__);
    Impl->pluginSetFocus(node, focus, initiatedByBrowser, textNav);
}

void htcFlashPlugin::pluginSetFocus(int node, bool hasFocus, bool initiatedByBrowser, int textNav)
{
    WebCore::Node  *nodePtr = reinterpret_cast<WebCore::Node  *>(node);
    m_textNav = textNav;

    if (!hasFocus) {
        if (initiatedByBrowser)
            m_request_text_plugin->disableIME();
        m_request_text_plugin = NULL;
        m_enableIME = false;

    } else {

        m_enableIME = true;
        RenderWidget* renderWidget = (nodePtr->renderer() && nodePtr->renderer()->isWidget()) ? static_cast<RenderWidget*>(nodePtr->renderer()) : 0;
        PluginView* pluginView = (renderWidget && renderWidget->widget()) ? static_cast<PluginView*>(renderWidget->widget()) : 0;
        if (pluginView) {
            m_request_text_plugin = pluginView->platformPluginWidget();
        }
    }
}

static void PluginLeaveIME(JNIEnv *env, jobject obj, jint node)
{

    htcFlashPlugin* Impl = GET_NATIVE_CLASS(env, obj);
    LOG_ASSERT(Impl, "Impl not set in %s", __FUNCTION__);
    Impl->pluginLeaveIME(node);
}

void htcFlashPlugin::pluginLeaveIME(int node)
{
    WebCore::Node  *nodePtr = reinterpret_cast<WebCore::Node  *>(node);
    m_request_text_plugin->disableIME();
    m_request_text_plugin = NULL;
    m_enableIME = false;

}

static jobject GetPluginDocCoords(JNIEnv *env, jobject obj, jint node)
{
    htcFlashPlugin* Impl = GET_NATIVE_CLASS(env, obj);
    LOG_ASSERT(Impl, "Impl not set in %s", __FUNCTION__);

    WebCore::Node  *nodePtr = reinterpret_cast<WebCore::Node  *>(node);
    RenderWidget* renderWidget = (nodePtr->renderer() && nodePtr->renderer()->isWidget()) ? static_cast<RenderWidget*>(nodePtr->renderer()) : 0;
    PluginView* pluginView = (renderWidget && renderWidget->widget()) ? static_cast<PluginView*>(renderWidget->widget()) : 0;
    if (pluginView) {
        PluginWidgetAndroid* w = pluginView->platformPluginWidget();
        if (w) {
            SkIRect rect;
            rect.set(0, 0, 10, 10);
            w->localToDocumentCoords(&rect);            
            
            jclass pointClz = env->FindClass("android/graphics/Point");
            LOG_ASSERT(pointClz, "Unable to find class android/graphics/Point");
            jmethodID set = env->GetMethodID(pointClz, "set", "(II)V");
            jobject point = env->NewObject(pointClz, set, rect.fLeft, rect.fTop);


            return point;
        } 
    }
    return NULL;
}

void htcFlashPlugin::setVisibleRect(ANPRectI visibleDocRect) {
    m_visibleRect.set(visibleDocRect.left, visibleDocRect.top,
                         visibleDocRect.right, visibleDocRect.bottom);

}

static void SetSIPVisible(JNIEnv *env, jobject obj, jboolean visible) {
    htcFlashPlugin* Impl = GET_NATIVE_CLASS(env, obj);
    LOG_ASSERT(Impl, "Impl not set in %s", __FUNCTION__);
    Impl->setSIPVisible(visible);
}

void htcFlashPlugin::setSIPVisible(bool visible) {
    WebViewCore *viewImpl = getWebViewCore();
    if(viewImpl) {
        m_sipVisible = visible;

        if (!visible)
            viewImpl->sendPluginVisibleScreen();
    }
}
/*
 * JNI registration.
 */
static JNINativeMethod gMethods[] = {
        {"nativeCreate", "(Landroid/webkit/WebViewCore;)V", (void *)nativeCreate },
        { "nativeDestroy", "()V", (void*) nativeDestroy },
        { "nativePauseDoPlay", "()V", (void*) PauseDoPlay },
        { "nativeResumeDoPlay", "()V", (void*) ResumeDoPlay },
        { "nativePluginGetView", "(II)I", (void*) nativePluginGetView },
        { "nativePluginNotifyDbTap", "(I)Z", (void*) nativePluginNotifyDbTap },
        { "nativePluginSetInputText",   "(Ljava/lang/String;III)Z", (void*) nativePluginSetInputText },
        { "nativePluginSetFocus",   "(IZZI)V", (void*) PluginSetFocus },
        { "nativePluginLeaveIME",   "(I)V", (void*) PluginLeaveIME },
        { "nativeGetPluginDocCoords",   "(I)Landroid/graphics/Point;", (void*) GetPluginDocCoords },
        { "nativeSetSIPVisible",   "(Z)V", (void*) SetSIPVisible },
};

int register_htc_flashplugin(JNIEnv *env)
{
    jclass widget = env->FindClass("android/webkit/HTCFlashPlugin");
    LOG_ASSERT(widget,
            "Unable to find class android/webkit/HTCFlashPlugin");
    gHTCFlashPlugin = env->GetFieldID(widget, "mNativeClass", "I");
    LOG_ASSERT(gHTCFlashPlugin,
            "Unable to find android/webkit/HTCFlashPlugin.mNativeClass");

    jclass webview = env->FindClass("android/webkit/WebView");
    gHTCFlashPluginField = env->GetFieldID(webview,
            "mHTCFlashPlugin", "Landroid/webkit/HTCFlashPlugin;");
    LOG_ASSERT(gHTCFlashPluginField,
            "Unable to find android/webkit/WebView.mHTCFlashPlugin");

    jclass webcore = env->FindClass("android/webkit/WebViewCore");
    gWebViewCoreField = env->GetFieldID(webcore, "mNativeClass", "I");
    LOG_ASSERT(gWebViewCoreField,
            "Unable to find android/webkit/WebViewCore.mNativeClass");

    return jniRegisterNativeMethods(env,
                "android/webkit/HTCFlashPlugin", gMethods, NELEM(gMethods));
}
} //namespace android
