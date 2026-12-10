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

#define LOG_TAG "HTCWEBCORE"

#include <config.h>
#include <JNIHelp.h>
#include <jni.h>
#include "htc_webcore.h"
#include "WebViewCore.h"
#include "RenderObject.h"
#include "CacheBuilder.h"
#include "HTMLNames.h"
#include "HitTestResult.h"
#include "EventHandler.h"
#include "Frame.h"
#include "Text.h"
#include "RenderText.h"
#include "InlineTextBox.h"

#include "FrameLoaderClientAndroid.h"
#include "NodeRenderStyle.h"
#include "CString.h"
#include "RenderImage.h"
#include "CachedImage.h"
#include "RenderStyle.h"
#include "StyleCachedImage.h"
#include "StyleImage.h"
#include "HTMLAreaElement.h"
#include "HTMLImageElement.h"
#include <SkImageDecoder.h>
#include <SkStream.h>

#include "SkFontHost.h"
#include "RenderLayer.h"

#include "FrameView.h"

#include "HTMLHeadElement.h"
#include "HTMLLinkElement.h"


namespace android {

#ifdef GET_NATIVE_VIEW
#undef GET_NATIVE_VIEW
#endif

jfieldID gWebViewCoreID;
jfieldID gNativeWebViewCoreID;

struct JavaGlue {
      jfieldID    m_rectLeft;
      jfieldID    m_rectTop;
      jmethodID   m_rectWidth;
      jmethodID   m_rectHeight;
      jmethodID   m_rectSet;
      jmethodID   m_rectInit;
      jclass        m_rectClass;

      jmethodID   m_pointSet;
      jmethodID   m_selectInfoSet;
} m_javaGlue;

//obj should be WebViewCore java object
#define GET_NATIVE_VIEW(env, obj) ((WebViewCore*)env->GetIntField(obj, gNativeWebViewCoreID))

//----------------------------------------------------------------------
// Native JNI methods
//----------------------------------------------------------------------
static jstring WebCoreStringToJString(JNIEnv *env, WebCore::String string)
{
    int length = string.length();
    if (0 == length)
        return 0;
    jstring ret = env->NewString((jchar *)string.characters(), length);
    env->DeleteLocalRef(ret);
    return ret;
}

//----------------------------------------------------------------------
// for HTC webcore glue
//--------------------------------------------------------------------
static WebCore::Node *findBlockLevelNode(WebCore::Node *node);
jobject htcWebCore::nativeGetNodeRect(JNIEnv *env, jobject obj, int pointer, bool absolute, int defaultTextWidth)
{
    WebCore::Node *pNode = NULL;
    if (pointer == 0)
        return 0;
    else {
        pNode = reinterpret_cast<WebCore::Node *>(pointer);
    }

    if (pNode == NULL || pNode->attached() == 0)  // check for node is dettached.
        return NULL;

    WebCore::RenderObject* renderer = pNode->renderer();


    if (renderer && !renderer->isRenderBlock() && !renderer->isRenderImage() && !(renderer->isTextField() || renderer->isTextArea())) {
        WebCore::Node *pBlock = findBlockLevelNode(pNode);
        if(pBlock != NULL)
            renderer = pBlock->renderer();
    }

    if (renderer) {
        const int MARGIN_PADDING = 3;
        int globalOffsetX, globalOffsetY;
        CacheBuilder::GetGlobalOffset(pNode, &globalOffsetX, &globalOffsetY);

        WebCore::IntRect bound = renderer->absoluteBoundingBoxRect();
        bound.move(globalOffsetX, globalOffsetY);

        jclass rectClass = m_javaGlue.m_rectClass;
        jmethodID init = m_javaGlue.m_rectInit;
        jobject rect = NULL;
        if(absolute) {
            rect= env->NewObject(rectClass, init, bound.x(), bound.y(),  bound.right(), bound.bottom());
        } else if ((renderer->isTextField() || renderer->isTextArea()) ) {
            const int TEXT_SCALE_WIDTH = defaultTextWidth;
            rect = env->NewObject(rectClass, init, bound.x(), bound.y(), bound.x()+TEXT_SCALE_WIDTH, bound.bottom());
        } else if(renderer->isText() || (pNode->renderer() && pNode->renderer()->isText()) ) {
            const int TEXT_SCALE_WIDTH = defaultTextWidth;
            rect =  env->NewObject(rectClass, init, bound.x(), bound.y(), bound.x()+TEXT_SCALE_WIDTH, bound.bottom());
        } else {
            rect = env->NewObject(rectClass, init, bound.x(), bound.y(), bound.right(), bound.bottom());
        }

        return rect;
    }

    return NULL;
}

static bool nativeisImageNode(JNIEnv *env, jobject obj, int x, int y)
{
    jobject webcore = env->GetObjectField(obj, gWebViewCoreID);

    WebViewCore* viewImpl = GET_NATIVE_VIEW(env, webcore);
    if(viewImpl == NULL)
        return false;

    WebCore::Frame* mFrame = viewImpl->mainFrame();
    if(mFrame == NULL)
        return false;

    WebCore::IntPoint point = WebCore::IntPoint(x, y);
    RenderLayer::m_bNeedupdateLayout = false;
    WebCore::HitTestResult result = mFrame->eventHandler()->hitTestResultAtPoint(point, false);
    RenderLayer::m_bNeedupdateLayout = true;

    return 0 != result.image();
}

bool htcWebCore::nativeisImageNode(JNIEnv *env, jobject obj, int pointer)
{
    WebCore::Node *pNode = NULL;
    if (pointer == 0)
        return 0;
    else
        pNode = reinterpret_cast<WebCore::Node *>(pointer);

    if (pNode == NULL || pNode->renderer() == NULL || pNode->attached() == 0)
        return false;

    if (pNode->renderer()->isImage())
        return true;

    return false;
}

bool htcWebCore::nativeisTextNode(JNIEnv *env, jobject obj, int pointer)
{
    WebCore::Node *pNode = NULL;
    if (pointer == 0)
        return 0;
    else
        pNode = reinterpret_cast<WebCore::Node *>(pointer);

    if (pNode == NULL || pNode->renderer() == NULL || pNode->attached() == 0)
        return false;

    if (pNode->renderer()->isText())
        return true;

    return false;
}

bool htcWebCore::isTextImageFlashLiteNode(JNIEnv *env, jobject obj, WebCore::Node *pNode)
{
    return (isFlashLiteNode(env, obj, pNode) || isTextImageNode(pNode));
}

bool htcWebCore::isFlashLiteNode(JNIEnv *env, jobject obj, WebCore::Node *pNode)
{
    return false;
}

bool htcWebCore::isTextImageNode(WebCore::Node *pNode)
{
    if (pNode == NULL || pNode->renderer() == NULL || pNode->attached() == 0)
        return false;

    if (pNode->renderer()->isImage() || pNode->renderer()->isText() ||
        (pNode->hasTagName(WebCore::HTMLNames::inputTag) &&
                            ((WebCore::HTMLInputElement*)pNode)->isTextField() ) ||
                            pNode->hasTagName(WebCore::HTMLNames::textareaTag) )
        return true;

    return false;
}

jint htcWebCore::nativeSmartTouchUp(JNIEnv *env, jobject obj, int x, int y)
{
    jobject webcore = env->GetObjectField(obj, gWebViewCoreID);
    if(webcore == NULL)
        return NULL;

    WebViewCore* viewImpl= GET_NATIVE_VIEW(env, webcore);
    if (viewImpl == NULL)
        return NULL;

    int size = 16;

    WebCore::IntPoint point = WebCore::IntPoint(x, y);
    WebCore::IntPoint pointTemp = WebCore::IntPoint(x, y);
    WebCore::EventHandler* handler = ((WebCore::Frame *)viewImpl->mainFrame())->eventHandler();

    WebCore::Node* focusNode = NULL;
    WebCore::Node* focusNodeTemp = NULL;
    bool bFindNearNode = false;

    RenderLayer::m_bNeedupdateLayout = false;
    WebCore::HitTestResult result = handler->hitTestResultAtPoint(point, false);
    RenderLayer::m_bNeedupdateLayout = true;
    focusNode = result.URLElement();

    if (focusNode && isTextImageFlashLiteNode(env, obj, focusNode))
    {
        bFindNearNode = true;
    }
    else
    {
        for(int j=0; j<8; j++)  // hit test for 8 corner
        {
            switch(j)
            {
            case 0:         // top left
            {
                pointTemp.setX(point.x()-size);
                pointTemp.setY(point.y()-size);
                break;
            }
            case 1:     // center left
            {
                pointTemp.setX(point.x()-size);
                pointTemp.setY(point.y());
                break;
            }
            case 2:     // bottom left
            {
                pointTemp.setX(point.x()-size);
                pointTemp.setY(point.y()+size);
                break;
            }
            case 3:     // top center
            {
                pointTemp.setX(point.x());
                pointTemp.setY(point.y()-size);
                break;
            }
            case 4:     // bottom center
            {
                pointTemp.setX(point.x());
                pointTemp.setY(point.y()+size);
                break;
            }
            case 5:     // top right
            {
                pointTemp.setX(point.x()+size);
                pointTemp.setY(point.y()-size);
                break;
            }
            case 6:     // center right
            {
                pointTemp.setX(point.x()+size);
                pointTemp.setY(point.y());
                break;
            }
            case 7:     // bottom right
            {
                pointTemp.setX(point.x()+size);
                pointTemp.setY(point.y()+size);
                break;
            }
            default :   //never been here
                break;
            }

            RenderLayer::m_bNeedupdateLayout = false;
            WebCore::HitTestResult resultTemp = handler->hitTestResultAtPoint(pointTemp, true);
            RenderLayer::m_bNeedupdateLayout = true;
            focusNodeTemp = resultTemp.innerNode();

            if (focusNodeTemp == NULL || focusNodeTemp->attached() == 0)
                continue;

            if (isTextImageFlashLiteNode(env, obj, focusNodeTemp))
            {
                bFindNearNode = true;
                focusNode = focusNodeTemp;
                focusNodeTemp = NULL;
                break;
            }
            else if (!focusNode && (focusNodeTemp != NULL && focusNodeTemp->attached() != 0))
                focusNode = focusNodeTemp;
        }
    }

    // not image or text or text field node
    if(focusNode && !bFindNearNode )
    {
        focusNode = findBlockLevelNode(focusNode);
    }

    // nothing hit or hit on body or html
    if (!focusNode)
    {
        return NULL;
    }

    return (jint)focusNode;
}

int htcWebCore::GetScopeNode(JNIEnv *env, jobject obj, int pointer)
{
    WebCore::Node *pNode = NULL;

    pNode = reinterpret_cast<WebCore::Node *>(pointer);

    if (pNode == NULL)
        return NULL;

    const int SCOPE_RANGE = 160;
    while(pNode)
    {
        WebCore::Node *pBlock = findBlockLevelNode(pNode);

        if(pBlock != NULL)
        {
            WebCore::RenderObject* renderer = pNode->renderer();
            WebCore::IntRect bound = renderer->absoluteBoundingBoxRect();
            if(bound.height() < SCOPE_RANGE)
                pNode = pBlock->parentNode();
            else
                return (int)pBlock;
        }
        else
            break;
    }

    // we can't find any scope node
    return pointer;
}

jstring htcWebCore::nativeSaveImage(JNIEnv *env, jobject obj, jint x, jint y, jstring path, bool getExtension)
{
    jobject webcore = env->GetObjectField(obj, gWebViewCoreID);
    if(webcore == NULL)
        return NULL;

    WebViewCore* viewImpl = GET_NATIVE_VIEW(env, webcore);
    if(viewImpl == NULL)
        return NULL;

    if (NULL == path)
        return NULL;
    int length = env->GetStringLength(path);
    if (0 == length)
        return NULL;
    const jchar* pathChars = env->GetStringChars(path, NULL);

    if (NULL == pathChars)
        return NULL;
    WebCore::String pathString  = WebCore::String((const UChar*) pathChars, length);
    env->ReleaseStringChars(path, pathChars);

    WebCore::IntPoint point(x,y);
    WebCore::Frame* mFrame = viewImpl->mainFrame();
    WebCore::HitTestResult result = mFrame->eventHandler()->hitTestResultAtPoint(point, false);
    WebCore::Node* node = result.innerNode();

    const WebCore::CachedImage* image = NULL;

    if (node == NULL || node->hasTagName(WebCore::HTMLNames::imgTag) == false) {
        if(node == NULL)
            return NULL;

        //for area node
        if(node->hasTagName(WebCore::HTMLNames::areaTag)) {
            CacheBuilder& builder = FrameLoaderClientAndroid::get(mFrame)->getCacheBuilder();
            bool valid = builder.validNode(mFrame, mFrame, node);
            if (valid) {
                const WebCore::HTMLAreaElement* area = static_cast<const WebCore::HTMLAreaElement*>(node);
            }
        } else {
            // if node is not image type, try to get background url, ex.css tag
            WebCore::RenderStyle* rs = node->renderStyle();
            if(rs != NULL && rs->hasBackground()) {
                WebCore::StyleImage* simage = rs->backgroundImage();
                if(simage != NULL) {
                    if(simage->isCachedImage()) {
                        WebCore::StyleCachedImage* scimage = static_cast<WebCore::StyleCachedImage*>(simage);
                        image = scimage->cachedImage();
                    }
                }
            }
        }
    } else {
        WebCore::HTMLImageElement* img = static_cast<WebCore::HTMLImageElement*>(node);
        image = img->cachedImage();
    }
    
    if(image == NULL)
        return NULL;

    const WebCore::CachedResource* res = static_cast<const WebCore::CachedResource*>(image);
    WebCore::SharedBuffer* const buffer = res->data();

    const char* rawdata = buffer->data();
    int size = buffer->size();


    WebCore::String extension = ".";

    if(getExtension)
    {
        SkMemoryStream stream(rawdata, size, false);
        SkImageDecoder* codec = SkImageDecoder::Factory(&stream);
        SkImageDecoder::Format format = codec->getFormat();
        if(format == SkImageDecoder::kBMP_Format) {
            extension.append("bmp");
        }
        else if(format == SkImageDecoder::kGIF_Format) {
            extension.append("gif");
        }
        else if(format == SkImageDecoder::kICO_Format) {
            extension.append("ico");
        }
        else if(format == SkImageDecoder::kJPEG_Format) {
            extension.append("jpg");
        }
        else if(format == SkImageDecoder::kPNG_Format) {
            extension.append("png");
        }
        else if(format == SkImageDecoder::kWBMP_Format) {
            extension.append("wbmp");
        }
        if(extension.length() > 1) {
            pathString.append(extension);
        }
    }

    FILE *fp;
    fp = fopen(pathString.utf8().data(), "w");
    int wcount = fwrite (rawdata , 1 , size , fp);
    fclose(fp);
    if(wcount == size)
        return WebCoreStringToJString(env, extension);
    else
        return NULL;
}

static int findTextBoxIndex(WebCore::Node* node, const WebCore::IntPoint& pt)
{
    if (!node->isTextNode()) {
        return -2; // error
    }
    WebCore::RenderText* renderText = (WebCore::RenderText*) node->renderer();
    if (!renderText) {
        return -3; // error
    }
    FloatPoint absPt = renderText->localToAbsolute();
    WebCore::InlineTextBox *textBox = renderText->firstTextBox();
    int globalX, globalY;
    CacheBuilder::GetGlobalOffset(node, &globalX, &globalY);
    int x = pt.x() - globalX;
    int y = pt.y() - globalY;
    do {
        int textBoxStart = textBox->start();
        int textBoxEnd = textBoxStart + textBox->len();
        if (textBoxEnd <= textBoxStart)
            continue;
        WebCore::IntRect bounds = textBox->selectionRect(absPt.x(), absPt.y(),
            textBoxStart, textBoxEnd);
        if (!bounds.contains(x, y))
            continue;
        int offset = textBox->offsetForPosition(x - absPt.x());
        return textBox->start() + offset;
    } while ((textBox = textBox->nextTextBox()));
    return -1; // couldn't find point, may have walked off end
}

static void initIDs(JNIEnv *env) {
    jclass clz = env->FindClass("android/graphics/Rect");
    LOG_ASSERT(clz, "Unable to find class android/graphics/Rect");

    m_javaGlue.m_rectClass = clz;
    m_javaGlue.m_rectLeft = env->GetFieldID(clz, "left", "I");
    m_javaGlue.m_rectTop = env->GetFieldID(clz, "top", "I");
    m_javaGlue.m_rectWidth = env->GetMethodID(clz, "width", "()I");
    m_javaGlue.m_rectHeight = env->GetMethodID(clz, "height", "()I");
    m_javaGlue.m_rectSet = env->GetMethodID(clz, "set", "(IIII)V");
    m_javaGlue.m_rectInit = env->GetMethodID(clz, "<init>", "(IIII)V");

    clz = env->FindClass("android/graphics/Point");
    LOG_ASSERT(clz, "Unable to find class android/graphics/Point");
    m_javaGlue.m_pointSet = env->GetMethodID(clz, "set", "(II)V");

    clz = env->FindClass("android/webkit/WebView$SelectionUnitInfo");
    LOG_ASSERT(clz, "Unable to find class android/webkit/WebView$SelectionUnitInfo");
    m_javaGlue.m_selectInfoSet = env->GetMethodID(clz, "set", "(IIIIIII)V");
}

static inline bool isPunctuation(UChar c)
{
    return WTF::Unicode::category(c) & (0
        | WTF::Unicode::Punctuation_Dash
        | WTF::Unicode::Punctuation_Open
        | WTF::Unicode::Punctuation_Close
        | WTF::Unicode::Punctuation_Connector
        | WTF::Unicode::Punctuation_Other
        | WTF::Unicode::Punctuation_InitialQuote
        | WTF::Unicode::Punctuation_FinalQuote
    );
}

static inline bool isCJK(UChar c) {
    return ((unsigned int)c>=0x3000 && (unsigned int)c<=0x9FFF);
}

static inline bool isSeparator(UChar c)
{
    return WTF::Unicode::category(c) & (0
        | WTF::Unicode::Separator_Space
        | WTF::Unicode::Separator_Line
        | WTF::Unicode::Separator_Paragraph
    );
}

static IntRect getContentRect(Node* node) {
    if(!node)
        return IntRect();

    return node->renderBox()? node->renderBox()->absoluteContentBox():node->getRect();
}

static WebCore::Node* findBoxNode(WebCore::Node* childNode) {
    WebCore::Node* boxNode = childNode;
    WebCore::RenderObject* boxRender;
    while(boxNode) {
        boxRender = boxNode->renderer();
        if(!boxRender) {
            return NULL;
        }

        if(boxRender->isBlockFlow()){
            WebCore::IntRect boxflowBound = boxNode->getRect();
        }

        if(boxRender->isBlockFlow())
            break;

        boxNode = boxNode->parentNode();
    }

    if(!boxNode) {
        return NULL;
    } else
        return boxNode;
}

#define _USE_BOXNODE 0

/**
 * x: touch x pos
 * y: touch y pos
 * rect: store text bound
 * point: store text unit start & end index
 */
jint/*jobject*/ nativeFindTextBound(JNIEnv *env, jobject obj, int x, int y, jobject selectInfo, bool isWordBased) {

    jobject webcore = env->GetObjectField(obj, gWebViewCoreID);
    if(webcore == NULL)
        return NULL;

    WebViewCore* viewImpl = GET_NATIVE_VIEW(env, webcore);
    if(viewImpl == NULL)
        return NULL;

    WebCore::Frame* mFrame = viewImpl->mainFrame();
    if(mFrame == NULL)
        return NULL;

    //TODO: use select last position, not touch position, OK FROM JAVA
    WebCore::IntPoint hitPt = WebCore::IntPoint(x , y);

    RenderLayer::m_bNeedupdateLayout = false;
    WebCore::HitTestResult hitTestResult = mFrame->eventHandler()->hitTestResultAtPoint(hitPt, false, true);
    RenderLayer::m_bNeedupdateLayout = true;

    WebCore::Node* node = hitTestResult.innerNode();// get text of current hit point//position.node();//

    if(!node || !node->isTextNode() || node->getRect().isEmpty()) {
        return NULL;
    }

    // get string of node
    WebCore::Text* textNode = static_cast<WebCore::Text*>(node);
    WebCore::StringImpl* string = textNode->string();
    if (!string->length()) {
        return NULL;
    }

#if _USE_BOXNODE
    WebCore::Node* boxNode = findBoxNode(node);//node;

    if(!boxNode) {
        return NULL;
    }
#endif

    int globalOffsetX, globalOffsetY;
    CacheBuilder::GetGlobalOffset(node, &globalOffsetX, &globalOffsetY);

    WebCore::RenderText* renderText = (WebCore::RenderText*)node->renderer();

#if _USE_BOXNODE
    WebCore::IntRect boxBound = boxNode->getRect();
#endif

    // transfer hit position to string index, may be wrong
    int hitIndex = findTextBoxIndex(node, hitPt);
    UChar cc = string->characters()[hitIndex];

    int pos;
    WebCore::InlineTextBox *textBox = renderText->findNextInlineTextBox(hitIndex, pos);

  // skip separators
    while(isSeparator(cc) && hitIndex-1 >= textBox->start()) {
        hitIndex--;
        cc = string->characters()[hitIndex];
    }

  // fix index is not in found textBox, usually on line start or end
    if(hitIndex > textBox->end()) {
        if(textBox->nextTextBox())
        textBox=textBox->nextTextBox();
        else//workaround
            hitIndex=textBox->end();
    }
    else if(hitIndex < textBox->start()) {
        if(textBox->prevTextBox())
        textBox=textBox->prevTextBox();
        else//workaround
            hitIndex=textBox->start();
    }

    //TODO: set flag for character base selection
    bool bCJK = isCJK(cc) || isPunctuation(cc) || !isWordBased;//cc>=0x3000 && cc<=0x9FFF;

    int boundEnd = hitIndex+1;
    if(!bCJK) {
        int len = textBox->end()+1;
        for(; boundEnd<len; boundEnd++) {
            cc = string->characters()[boundEnd];
            if(isCJK(cc) || isSeparator(cc) || isPunctuation(cc)) {
                break;
            }
        }
    }

    int boundStart = hitIndex-1;
    if(!bCJK) {
        int len = textBox->start();
        for (; boundStart >= len; --boundStart) {
            cc = string->characters()[boundStart];
            if(isCJK(cc) || isSeparator(cc) || isPunctuation(cc)) {
                break;
            }
        }
        boundStart++;
    }
    else
        boundStart+=1;

#if !_USE_BOXNODE
    FloatPoint absPt = renderText->localToAbsolute();
    WebCore::IntRect testNewBound = 
            textBox->selectionRect(absPt.x(), absPt.y(),
             boundStart, boundEnd);
    if(bCJK) {
        if(!testNewBound.contains(hitPt)) {
            if(hitPt.x() > testNewBound.x()) {
                boundStart++;
                boundEnd++;
            } else {
                boundStart--;
                boundEnd--;
            }

            testNewBound = textBox->selectionRect(absPt.x(), absPt.y(),
                         boundStart, boundEnd);
        }

        WebCore::IntRect refPrior = textBox->selectionRect(absPt.x(), absPt.y(),
                 boundStart-1, boundStart);
        WebCore::IntRect refPost = textBox->selectionRect(absPt.x(), absPt.y(),
                boundEnd, boundEnd+1);

        const int cy = testNewBound.y()+(testNewBound.height()>>1);

        bool priorRefer = !refPrior.isEmpty() && (testNewBound.isEmpty() || refPrior.contains(refPrior.x(), cy));
        bool postRefer = !refPost.isEmpty() && (testNewBound.isEmpty() || refPost.contains(refPost.x(), cy));

        if(priorRefer) {
            if(testNewBound.isEmpty()) {
                testNewBound.setSize(refPrior.size());
                testNewBound.setX(refPrior.right());
                testNewBound.setY(refPrior.y());
            }
        }
        if(postRefer) {
            if(testNewBound.isEmpty()) {
                testNewBound.setSize(refPost.size());
                testNewBound.setX(refPrior.x()-refPrior.width());
                testNewBound.setY(refPrior.y());
            }
     }
    }


    testNewBound.move(globalOffsetX, globalOffsetY);
    env->CallVoidMethod(selectInfo, m_javaGlue.m_selectInfoSet, node, boundStart, boundEnd, testNewBound.x(), testNewBound.y(),  testNewBound.right(), testNewBound.bottom());

#else

    textBox = renderText->findNextInlineTextBox(boundStart, pos);
    int sp = textBox->positionForOffset(boundStart);
    int ep = textBox->positionForOffset(boundEnd);
    int xoff = globalOffsetX+boxBound.x();
    int yoff = globalOffsetY+boxBound.y()+textBox->y();
    env->CallVoidMethod(selectInfo, m_javaGlue.m_selectInfoSet, node, boundStart, boundEnd, xoff+sp, yoff,  xoff+ep, yoff+textBox->height());
#endif
    return (jint)node;
}

bool nativeGetCursorPos(JNIEnv *env, jobject obj, int pointer, int index, jobject rect) {
    WebCore::Node *node = NULL;
    if (pointer == 0)
        return false;
    else
        node = reinterpret_cast<WebCore::Node *>(pointer);

#if _USE_BOXNODE
    WebCore::Node* boxNode = findBoxNode(node);//node;
    if(!boxNode) {
        return false;
    } else
#endif
    if(!node->isTextNode()) {
        return false;
    }

    WebCore::RenderText* renderText = (WebCore::RenderText*)node->renderer();
    if(!renderText)
        return false;

#if _USE_BOXNODE
    WebCore::IntRect boxBound = boxNode->getRect();
#endif

    int globalOffsetX, globalOffsetY;
    CacheBuilder::GetGlobalOffset(node, &globalOffsetX, &globalOffsetY);

    int pos;
    WebCore::InlineTextBox *textBox = renderText->findNextInlineTextBox(index, pos);
    if(!textBox)
        return false;

#if _USE_BOXNODE
    int sp = textBox->positionForOffset(index);

    int xoff = globalOffsetX+boxBound.x();
    int yoff = globalOffsetY+boxBound.y()+textBox->y();

    env->CallVoidMethod(rect, m_javaGlue.m_rectSet, xoff+sp, yoff,  xoff+sp, yoff+textBox->height()-1);
#else
    FloatPoint absPt = renderText->localToAbsolute();
    WebCore::IntRect testNewBound = 
            textBox->selectionRect(absPt.x(), absPt.y(),
                    index, index+1);
    if(testNewBound.isEmpty()) {
        if(index > textBox->start()){
        testNewBound = 
                    textBox->selectionRect(absPt.x(), absPt.y(),
                            index-1, index);
            testNewBound.move(testNewBound.width(),0);
        } else if(index == textBox->start())
    {
          testNewBound = 
                      textBox->selectionRect(absPt.x(), absPt.y(),
                              index+1, index+2);
          testNewBound.move(-testNewBound.width(),0);
    } else {
    }
    }

    if(testNewBound.isEmpty()) {
        testNewBound = textBox->renderer()->absoluteBoundingBoxRect();
        testNewBound.move(globalOffsetX, globalOffsetY);
        env->CallVoidMethod(rect, m_javaGlue.m_rectSet, testNewBound.x(), testNewBound.y(),  testNewBound.right(), testNewBound.bottom());
        return false;
    }

    testNewBound.move(globalOffsetX, globalOffsetY);

    env->CallVoidMethod(rect, m_javaGlue.m_rectSet, testNewBound.x(), testNewBound.y(),  testNewBound.x(), testNewBound.bottom());
#endif

    return true;
}

static WebCore::Node *findBlockLevelNode(WebCore::Node *node)
{
    /*  div
    * h1...h6
    * p
    * ul
    * ol
    * li
    * table
    * tr
    * td
    * th
    * body
    * blockquote*/

    if (node == NULL)
        return NULL;

    while(node)
    {
        if(!node->hasTagName(WebCore::HTMLNames::divTag) &&
                !node->hasTagName(WebCore::HTMLNames::pTag) &&
                !node->hasTagName(WebCore::HTMLNames::ulTag) &&
                !node->hasTagName(WebCore::HTMLNames::h1Tag) &&
                !node->hasTagName(WebCore::HTMLNames::h2Tag) &&
                !node->hasTagName(WebCore::HTMLNames::h3Tag) &&
                !node->hasTagName(WebCore::HTMLNames::h4Tag) &&
                !node->hasTagName(WebCore::HTMLNames::h5Tag) &&
                !node->hasTagName(WebCore::HTMLNames::h6Tag) &&
                !node->hasTagName(WebCore::HTMLNames::olTag) &&
                !node->hasTagName(WebCore::HTMLNames::liTag) &&
            !node->hasTagName(WebCore::HTMLNames::tableTag) &&
            !node->hasTagName(WebCore::HTMLNames::trTag) &&
            !node->hasTagName(WebCore::HTMLNames::tdTag) &&
            !node->hasTagName(WebCore::HTMLNames::thTag) &&
            !node->hasTagName(WebCore::HTMLNames::bodyTag) &&
            !node->hasTagName(WebCore::HTMLNames::blockquoteTag))
        {
            node = node->parentNode();
        }
        else
            break;
    }

    return node;
}

// for memory optimization
void htcWebCore::nativeSetSkiaFontCacheSize(JNIEnv *env, jobject obj, jlong lCacheSize_Byte)
{
}

// for mail will replace html content: <br> -> <div></div>
bool hasBrTagName(WebCore::Node *node) {
    if (node->hasTagName(WebCore::HTMLNames::brTag) ||
                        (node->hasTagName(WebCore::HTMLNames::divTag) && node->getRect().isEmpty()))
        return true;
    else
        return false;
}

jint htcWebCore::nativeGetHeaderRect(JNIEnv *env, jobject obj, jobject rect)
{
    jobject webcore = env->GetObjectField(obj, gWebViewCoreID);
    if(webcore == NULL)
        return 0;

    WebViewCore* viewImpl = GET_NATIVE_VIEW(env, webcore);
    if(viewImpl == NULL)
        return 0;
    WebCore::Frame* frame = viewImpl->mainFrame();
    if(frame == NULL)
        return 0;

    WebCore::Document* document = frame->document();
    if(document == NULL)
        return 0;

    WebCore::HTMLElement* divElement;
    WebCore::IntRect divBound;

    for (WebCore::Node* node = document; node; node = node->traverseNextNode()) {
        if (node->hasTagName(WebCore::HTMLNames::divTag)) {
            divElement = static_cast<WebCore::HTMLElement*>(node);
            if (equalIgnoringCase(divElement->id(), "header")) {
                divBound = divElement->getRect();
            }
            else if (equalIgnoringCase(divElement->id(), "message notice")) {
                divBound = divElement->getRect();
                break;
            }
            // content found, don't traverse
            else  if (equalIgnoringCase(divElement->id(), "content")) {
                break;
            }
        }
    }
    if (!divBound.isEmpty()) {
        env->CallVoidMethod(rect, m_javaGlue.m_rectSet,
                divBound.x(), divBound.y(), divBound.right(), divBound.bottom());
        return (jint)divElement;
    }
    return 0;
}

jint htcWebCore::nativeGetGDInputBoxRect(JNIEnv *env, jobject obj, jobject rect)
{
    jobject webcore = env->GetObjectField(obj, gWebViewCoreID);
    if(webcore == NULL)
        return 0;

    WebViewCore* viewImpl = GET_NATIVE_VIEW(env, webcore);
    if(viewImpl == NULL)
        return 0;

    WebCore::Frame* frame = viewImpl->mainFrame();
    if(frame == NULL)
        return 0;

    WebCore::Document* document = frame->document();
    if(document == NULL)
        return 0;

    WebCore::String tableClassName = "tb";
    WebCore::HTMLElement* tableElement;
    WebCore::IntRect tableBound;
    for (WebCore::Node* node = document; node; node = node->traverseNextNode()) {
        if (node->hasTagName(WebCore::HTMLNames::tableTag)) {
            tableElement = static_cast<WebCore::HTMLElement*>(node);
            if (equalIgnoringCase(tableElement->className(), tableClassName)) {
                tableBound = tableElement->getRect();
                break;
            }
        }
    }
    if (!tableBound.isEmpty()) {
        env->CallVoidMethod(rect, m_javaGlue.m_rectSet,
                tableBound.x(), tableBound.y(), tableBound.right(), tableBound.bottom());
        return (jint)tableElement;
    }
    return 0;
}

jint htcWebCore::nativeFindParagraphBound(JNIEnv *env, jobject obj, int x, int y, bool onlyTextNode, jobject rect) {
    jobject webcore = env->GetObjectField(obj, gWebViewCoreID);
    if(webcore == NULL)
        return NULL;

    WebViewCore* viewImpl = GET_NATIVE_VIEW(env, webcore);
    if(viewImpl == NULL)
        return 0;

    WebCore::Frame* mFrame = viewImpl->mainFrame();
    if(mFrame == NULL)
        return 0;

    WebCore::IntPoint hitPt = WebCore::IntPoint(x , y);

    RenderLayer::m_bNeedupdateLayout = false;
    WebCore::HitTestResult hitTestResult = mFrame->eventHandler()->hitTestResultAtPoint(hitPt, false, true);
    RenderLayer::m_bNeedupdateLayout = true;

    WebCore::Node* node = hitTestResult.innerNode();

    if (!node || (onlyTextNode && !node->isTextNode()) || node->getRect().isEmpty()) {
        return 0;
    }

    IntRect nodeRect = getContentRect(node);
    int globalOffsetX, globalOffsetY;
    CacheBuilder::GetGlobalOffset(node, &globalOffsetX, &globalOffsetY);
    nodeRect.move(globalOffsetX, globalOffsetY);

    WebCore::Node *paragraphNode = findBoxNode(node);

    if (!paragraphNode) {
        return 0;
    }
    
    WebCore::IntRect paragraphBound = getContentRect(paragraphNode);

    paragraphBound.move(globalOffsetX, globalOffsetY);

    // we want <br> cut the current paragraph rectangle, and from a composite paragraph node
    if (paragraphNode->hasChildNodes()) {
        WebCore::Node *compositeParaNode = paragraphNode->firstChild();
        //clone current paragraph rectangle
        WebCore::IntRect compositeParaBound = IntRect(paragraphBound.x(), paragraphBound.y(),
                paragraphBound.width(), paragraphBound.height());
        WebCore::Node *currentChild = paragraphNode->firstChild();
        WebCore::Node *lastChild = paragraphNode->lastChild();
        bool compositeParaFound = false;
        //let's traversal the DOM tree
        do {
            //<br> found!
            if (hasBrTagName(currentChild)) {
                WebCore::Node *previousNode = currentChild;
                WebCore::IntRect tmpNodeBound;
                // search an non-empty node before <br> node
                do {
                    previousNode = previousNode->previousSibling();
                } while (previousNode && previousNode->getRect().isEmpty());

                // use that node's bottom to cut the paragraph rectangle
                if (previousNode) {
                    tmpNodeBound = getContentRect(previousNode);
                    if(tmpNodeBound.bottom()+globalOffsetY > compositeParaBound.y()) {
                        tmpNodeBound.move(globalOffsetX, globalOffsetY);
                    } else {
                        tmpNodeBound = getContentRect(currentChild);
                        tmpNodeBound.move(globalOffsetX, globalOffsetY);
                    }
                }
                else {
                    tmpNodeBound = getContentRect(currentChild);
                    tmpNodeBound.move(globalOffsetX, globalOffsetY);
                }

                compositeParaBound.setHeight(tmpNodeBound.bottom() - compositeParaBound.y());

                if (compositeParaBound.contains(nodeRect)) {
                    compositeParaFound = true;
                    break;
                }
                else {
                    // search next compositeParaNode, and update paragraph rectangle
                    compositeParaNode = currentChild;
                    do {
                        compositeParaNode = compositeParaNode->nextSibling();
                    } while (compositeParaNode && hasBrTagName(compositeParaNode));
                    if (!compositeParaNode)
                        break;
                    compositeParaBound.setY(/*currentChild->getRect()*/getContentRect(currentChild).y()+globalOffsetY);
                }
            }
        } while(currentChild != NULL && (currentChild = currentChild->traverseNextNode(lastChild)));
        if (!compositeParaFound) {
            compositeParaBound.setHeight(paragraphBound.bottom() - compositeParaBound.y());
            // contains hitTest node, bingo!
            if (compositeParaBound.contains(nodeRect)) {
                compositeParaFound = true;
            }
        }
        if (compositeParaFound) {
            env->CallVoidMethod(rect, m_javaGlue.m_rectSet,
                    compositeParaBound.x(), compositeParaBound.y(), compositeParaBound.right(), compositeParaBound.bottom());
                return (jint)node;
        }
    }
    env->CallVoidMethod(rect, m_javaGlue.m_rectSet,
            paragraphBound.x(), paragraphBound.y(), paragraphBound.right(), paragraphBound.bottom());
    return (jint)node;
}

static bool appendTextConent(WebCore::Node *node, WebCore::String &result)
{
    if (!node->isTextNode())
    {
        if(hasBrTagName(node))
            result.append("\n");
        return false;
    }
    if (node->getRect().isEmpty())
        return false;

    WebCore::Text* textNode = static_cast<WebCore::Text*>(node);
    WebCore::StringImpl* string = textNode->string();
    if (!string->length())
        return false;

    const UChar* chars = string->characters();
    int newLength = string->length();
    result.append(chars, newLength);
    return true;
}

void jRectToIntRect(JNIEnv *env, jobject jRect, WebCore::IntRect* rect) {
    int left = (int) env->GetIntField(jRect, m_javaGlue.m_rectLeft);
    checkException(env);
    rect->setX(left);
    int top = (int) env->GetIntField(jRect, m_javaGlue.m_rectTop);
    checkException(env);
    rect->setY(top);
    int width = (int) env->CallIntMethod(jRect, m_javaGlue.m_rectWidth);
    checkException(env);
    rect->setWidth(width);
    int height = (int) env->CallIntMethod(jRect, m_javaGlue.m_rectHeight);
    checkException(env);
    rect->setHeight(height);
//  env->DeleteLocalRef(jRect);// prevent delvik print warning message
    checkException(env);
}

jobject htcWebCore::nativeSelectParagraphText(JNIEnv *env, jobject obj, int startNodePtr, int endNodePtr, jobject jSelectRect)
{
    jobject webcore = env->GetObjectField(obj, gWebViewCoreID);
    if(webcore == NULL)
        return NULL;

    WebCore::Node *startNode = NULL;
    WebCore::Node *endNode = NULL;

    WebCore::IntRect selectRect = WebCore::IntRect(0, 0, 0, 0);
    jRectToIntRect(env, jSelectRect, &selectRect);
    
    if (selectRect.isEmpty())
        return 0;

    if (startNodePtr == 0 || endNodePtr == 0)
        return 0;
    else {
        startNode = reinterpret_cast<WebCore::Node *>(startNodePtr);
        startNode = findBoxNode(startNode);
        endNode = reinterpret_cast<WebCore::Node *>(endNodePtr);
        endNode = findBoxNode(endNode);
    }

    if (!startNode || !endNode) {
        return 0;
    }

    // FIXME: switch this to use StringBuilder instead
    WebCore::String result;

    WebViewCore* viewImpl = GET_NATIVE_VIEW(env, webcore);
    if(viewImpl == NULL)
        return 0;

    WebCore::Frame* mFrame = viewImpl->mainFrame();
    if(mFrame == NULL)
        return 0;

    WebCore::Node* scope = startNode;

    int globalOffsetX, globalOffsetY;
    CacheBuilder::GetGlobalOffset(scope, &globalOffsetX, &globalOffsetY);
    do {
        bool appendNextLine = false;
        WebCore::Node *currentChild = scope->firstChild();
        WebCore::Node *lastChild = scope->lastChild();
        if(currentChild == NULL) {
            //continue;
            currentChild = lastChild = scope;
        }
        do {
            IntRect currentChildRect = getContentRect(currentChild);// currentChild->getRect();
            currentChildRect.move(globalOffsetX, globalOffsetY);
            if (!currentChildRect.isEmpty() && selectRect.contains(currentChildRect)) {
                if (appendTextConent(currentChild, result))
                    appendNextLine = true;
            }
        } while(currentChild != NULL && (currentChild = currentChild->traverseNextNode(lastChild)));
        if (appendNextLine)
            result.append("\n");
    } while (result.length()<3000 && scope != NULL && (scope = scope->traverseNextSibling()));

    if (!result.isEmpty())
    {
        jstring str = WebCoreStringToJString(env, result);
        return str;
    }

    return 0;
}


bool htcWebCore::nativeHasRssFeed(JNIEnv *env, jobject obj)
{
    jobject webcore = env->GetObjectField(obj, gWebViewCoreID);
    if(webcore == NULL)
        return false;

    WebViewCore* viewImpl = GET_NATIVE_VIEW(env, webcore);
    if(viewImpl == NULL)
        return false;

    WebCore::Frame* frame = viewImpl->mainFrame();
    if(frame == NULL)
        return false;
    WebCore::Document* doc = frame->document();
    if(doc == NULL)
        return false;

    WebCore::HTMLHeadElement *head = doc->head();
    if(head != NULL)
    {
         WebCore::Element *child = head->firstElementChild();

         while(child)
         {
             if(child->hasLocalName(WebCore::HTMLNames::linkTag))
             {
                 HTMLLinkElement* l = static_cast<HTMLLinkElement*>(child);
                 if(l->type() == "application/rss+xml" || l->type() == "application/atom+xml")
                     return true;
             }
             child = child->nextElementSibling();
         }
    }

    return false;
}

static jobject makeRssFeedString(JNIEnv *env, WebCore::String title, WebCore::String url)
{
    jclass stringclass = env->FindClass("java/lang/String");
    jobjectArray feed = env->NewObjectArray(2, stringclass, NULL);
    jstring jtitle = env->NewString(title.characters(), title.length());
    env->SetObjectArrayElement(feed, 0, jtitle);
    env->DeleteLocalRef(jtitle);
    jstring jurl = env->NewString(url.characters(), url.length());
    env->SetObjectArrayElement(feed, 1, jurl);
    env->DeleteLocalRef(jurl);

    return feed;
}

jobject htcWebCore::nativeGetRssFeed(JNIEnv *env, jobject obj)
{
    jobject webcore = env->GetObjectField(obj, gWebViewCoreID);
    if(webcore == NULL)
        return NULL;

    WebViewCore* viewImpl = GET_NATIVE_VIEW(env, webcore);
    if(viewImpl == NULL)
        return NULL;

    WebCore::Frame* frame = viewImpl->mainFrame();
    if(frame == NULL)
        return NULL;
    WebCore::Document* doc = frame->document();
    if(doc == NULL)
        return NULL;

    WebCore::HTMLHeadElement *head = doc->head();
    if(head != NULL)
    {
         WebCore::Element *child = head->firstElementChild();

         jclass arrayClass = env->FindClass("java/util/ArrayList");
         jmethodID constructor = env->GetMethodID(arrayClass, "<init>", "()V");
         jmethodID addMethod = env->GetMethodID(arrayClass, "add", "(Ljava/lang/Object;)Z");
         jobject array = env->NewObject(arrayClass, constructor);

         while(child)
         {
             if(child->hasLocalName(WebCore::HTMLNames::linkTag))
             {
                 HTMLLinkElement* link = static_cast<HTMLLinkElement*>(child);
                 if(link->type() == "application/rss+xml" || link->type() == "application/atom+xml")
                 {
                     jobject feed = makeRssFeedString(env, link->getAttribute(WebCore::HTMLNames::titleAttr),
                                                                         link->getAttribute(WebCore::HTMLNames::hrefAttr));
                     env->CallBooleanMethod(array, addMethod, feed);
                     env->DeleteLocalRef(feed);
                 }
             }
             child = child->nextElementSibling();
         }

         return array;
    }

    return 0;
}

/*
 * JNI registration.
 */
static JNINativeMethod gMethods[] = {
    {"nativeGetNodeRect", "(IZI)Landroid/graphics/Rect;", (void*) htcWebCore::nativeGetNodeRect },
    {"nativeSmartTouchUp", "(II)I", (void*) htcWebCore::nativeSmartTouchUp },
    {"nativeGetScopeNode", "(I)I", (void*) htcWebCore::GetScopeNode },
    {"nativeSaveImage", "(IILjava/lang/String;Z)Ljava/lang/String;", (void*) htcWebCore::nativeSaveImage },
    {"nativeisImageNode", "(I)Z", (void*) htcWebCore::nativeisImageNode },
    {"nativeisTextNode", "(I)Z", (void*) htcWebCore::nativeisTextNode },
    {"nativeFindTextBound", "(IILandroid/webkit/WebView$SelectionUnitInfo;Z)I", (void*)nativeFindTextBound },
    {"nativeGetCursorPos", "(IILandroid/graphics/Rect;)Z", (void*)nativeGetCursorPos },
    {"nativeisImageNode", "(II)Z", (void*) nativeisImageNode },
    {"nativeSetSkiaFontCacheSize", "(J)V", (void*)htcWebCore::nativeSetSkiaFontCacheSize },
    {"nativeFindParagraphBound", "(IIZLandroid/graphics/Rect;)I", (void*)htcWebCore::nativeFindParagraphBound },
    {"nativeSelectParagraphText", "(IILandroid/graphics/Rect;)Ljava/lang/String;", (void*)htcWebCore::nativeSelectParagraphText },
    {"nativeGetHeaderRect", "(Landroid/graphics/Rect;)I", (void*)htcWebCore::nativeGetHeaderRect },
    {"nativeGetGDInputBoxRect", "(Landroid/graphics/Rect;)I", (void*)htcWebCore::nativeGetGDInputBoxRect },
    {"nativeHasRssFeed", "()Z", (void*)htcWebCore::nativeHasRssFeed },
    {"nativeGetRssFeed", "()Ljava/util/ArrayList;", (void*)htcWebCore::nativeGetRssFeed }
};

int register_htc_webcore(JNIEnv *env)
{
    jclass htcwebcore = env->FindClass("android/webkit/HTCWebCore");
    LOG_ASSERT(htcwebcore, "Unable to find class android/webkit/HTCWebCore");
    gWebViewCoreID = env->GetFieldID(htcwebcore, "mWebCore",  "Landroid/webkit/WebViewCore;");
    jclass widget = env->FindClass("android/webkit/WebViewCore");
    LOG_ASSERT(widget, "Unable to find class android/webkit/WebViewCore");
    gNativeWebViewCoreID = env->GetFieldID(widget, "mNativeClass",  "I");
    initIDs(env);
    return jniRegisterNativeMethods(env, "android/webkit/HTCWebCore", gMethods, NELEM(gMethods));
}

} //namespace android
