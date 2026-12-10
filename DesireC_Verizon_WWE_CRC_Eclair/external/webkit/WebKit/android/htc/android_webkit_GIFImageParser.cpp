#if 0
#include <jni.h>
#include <JNIHelp.h>
#include "image-decoders/gif/GIFImageDecoder.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include "utils/Log.h"
#include "SkBitmap.h"
#include "SkColorPriv.h"
#include "SharedBuffer.h"
#else
#define LOG_TAG "webkit_GifImageParser"



#include <config.h>
#include <wtf/Platform.h>

#include "image-decoders/gif/GIFImageDecoder.h"
#include "SkUtils.h"
#include "SkBitmap.h"
#include "SkColorPriv.h"
#include "SkDither.h"


#undef LOG
#include <utils/Log.h>
#include <JNIHelp.h>

#endif

#define HERE  LOGI("exec %s:%d\n",__FILE__,__LINE__)



//GIFImageDecoder's data storage is SharedBuffer instead of wtf::Vector
namespace android{
using namespace std;
using namespace WebCore;

static jclass   gRect_class;
static jmethodID gRect_constructorMethodID;
static jobject createRect(JNIEnv* env, jint left, jint top, jint right, jint bottom);

static jclass  gBitmap_class;
static jfieldID   gBitmap_mNativeBitmap;
static jmethodID  gBitmap_createBitmapMethodID;

static jclass gBitmapConfig_class;
static jmethodID gBitmapConfig_constructorStaticMethodID;



#define GetBitmapFromObj(env, JavaObj) (SkBitmap*)(env->GetIntField(JavaObj, gBitmap_mNativeBitmap));

//GIFImageDecoder gifImgDecoder;


struct fields_t {
    jfieldID    value;
    jfieldID    mNativeContext;
};
static fields_t fields;
//////////////////////////
void doThrow(JNIEnv* env, const char* exc, const char* msg)
{
    jclass npeClazz;

    npeClazz = env->FindClass(exc);
    LOG_FATAL_IF(npeClazz == NULL, "Unable to find class %s", exc);

    env->ThrowNew(npeClazz, msg);
}

#define LOGMSGIF(q,s) {if(NULL == q){LOGE(s);}


////////////////////////////////////////////////////////////////////////////////////////////
// Copy from Bitmap.cpp
#if 1
static void assign_D32_Alpha_from_D16(void* dst, void* src)
{

    SkPMColor* d = (SkPMColor*)(dst);
    uint16_t rgb565 = *((uint16_t*)(src));
    uint32_t c = SkPixel16ToPixel32(rgb565);
    *d = SkPreMultiplyColor(c);
}

static void assign_D32_Opaque_from_D16(void* dst, void* src)
{
    SkPMColor* d = (SkPMColor*)dst;
    uint16_t rgb565 = *((uint16_t*)(src));
    uint32_t c = SkPixel16ToPixel32(rgb565);

    *d = SkPackARGB32(0xFF, SkColorGetR(c), SkColorGetG(c), SkColorGetB(c));
}


static void assign_ABGR_Opaque_from_D16(void* dst, void* src)
{
    SkPMColor* d = (SkPMColor*)dst;
    uint16_t rgb565 = *((uint16_t*)(src));
    uint32_t c = SkPixel16ToPixel32(rgb565);
    uint8_t* abgrptr = (uint8_t*)dst;

    SkPMColor  pc = SkPreMultiplyColor(c);
    SkPMColor*  pcptr = &pc;
    uint8_t*  ccptr = ( uint8_t*) pcptr;
    *abgrptr = *(ccptr+2);
    *(abgrptr+1) = *(ccptr+1);
    *(abgrptr+2) = *(ccptr);
    *(abgrptr+3) = *(ccptr+3);

}


//from argb32 to rgb32
static void assign_D32_Alpha_from_D32(void* dst, void* src)
{

    SkPMColor* d = (SkPMColor*)(dst);
    uint32_t* s = (uint32_t*)(src);
    *d = SkPreMultiplyColor(*s);
}

// from rgb32 to argb32
static void assign_D32_Opaque_from_D32(void* dst, void* src)
{
    SkPMColor* d = (SkPMColor*)dst;
    uint32_t c = *((uint32_t*)src);
    *d = SkPackARGB32(0xFF, SkColorGetR(c), SkColorGetG(c), SkColorGetB(c));

}
// from rgb565 to rgb565
static void assign_D16_from_D16(void* dst, void* src)//(void* dst, const void* src)
{
    uint16_t* d = (uint16_t*)(dst);
    uint16_t* s = (uint16_t*)(src);
    *d=*s;
}

// from argb32 to rgb565
static void assign_D16_from_D32(void* dst, void* src)//(void* dst, const void* src)
{
    uint16_t* d = (uint16_t*)(dst);
    uint32_t* s = (uint32_t*)(src);
    uint32_t color = *s;

    uint8_t r = SkColorGetR(color);
    uint8_t g = SkColorGetG(color);
    uint8_t b = SkColorGetB(color);

   *d = (r>>3)|((g&0xfc)<<3)|((b&0xf8)<<8);

}


////////////////////////////////////////////////////////////////////////////////////////////

#endif





static jint
android_webkit_GIFImageParser_frameCount(JNIEnv *env, jobject obj)
{

    GIFImageDecoder *gifdecoder = (GIFImageDecoder *)env->GetIntField(obj, fields.mNativeContext);
    if(NULL == gifdecoder)
        return -1;
       return gifdecoder->frameCount();

}

/*
@return byte arrya(java object)
*/
//static jbyteArray
static jintArray
android_webkit_GIFImageParser_frameBufferAtIndex(JNIEnv *env, jobject obj,jint index)
{
      RGBA32Buffer* rgbBuffer = NULL;
      size_t nSize=0;
      unsigned int pos = 0;
      GIFImageDecoder *gifdecoder = NULL;
      gifdecoder = (GIFImageDecoder *)env->GetIntField(obj, fields.mNativeContext);

      if(NULL == gifdecoder) {
            return NULL;
      }

      rgbBuffer = gifdecoder->frameBufferAtIndex((size_t)index);
      const SkBitmap & skBmp = rgbBuffer->bitmap();
      nSize = skBmp.getSize();

      jintArray mjIntArray = env->NewIntArray(nSize);

      jint* dataptr= (jint*)skBmp.getPixels();
      env->SetIntArrayRegion(mjIntArray, 0, nSize,dataptr);
      return mjIntArray;

}


static jintArray
android_webkit_GIFImageParser_nativeGetFrameBuffer(JNIEnv *env, jobject obj,jint index)
{
    RGBA32Buffer* rgbBuffer = NULL;
    size_t nSize=0;
    //jbyte* barray = NULL;
    unsigned int pos = 0;
    GIFImageDecoder *gifdecoder = NULL;
    int  *pResultArray ;


    if (NULL == (gifdecoder = (GIFImageDecoder *)env->GetIntField(obj, fields.mNativeContext))) {
        LOGE("Impossible %s",__FUNCTION__);
        return NULL;
    }

    rgbBuffer = gifdecoder->frameBufferAtIndex((size_t)index);
    const SkBitmap & skBmp = rgbBuffer->bitmap();
    nSize = skBmp.getSize();
    pResultArray = (int*) skBmp.getPixels();


    if(NULL == pResultArray) {
        LOGE("Out of Memory%s",__FUNCTION__);
        doThrow(env,"java/lang/OutOfMemoryError", "no memory allocated In frameBufferAtIndex");
        return NULL;
    }


    jintArray mjIntArray = env->NewIntArray(nSize);
    env->SetIntArrayRegion(mjIntArray, 0, nSize,pResultArray);
    return mjIntArray;

}

static jint
android_webkit_GIFImageParser_nativeGetFrameBuffer2(JNIEnv *env, jobject obj
            ,jint index, jintArray DstBuf,jint nDstBufLen)
{
    jint* pDstBuf = NULL;
    RGBA32Buffer* rgbBuffer = NULL;
    size_t nSize=0;
    unsigned int pos = 0;
    GIFImageDecoder *gifdecoder = NULL;
    int  *pResultArray ;


    if (NULL == (gifdecoder = (GIFImageDecoder *)env->GetIntField(obj, fields.mNativeContext))) {
        LOGE("Impossible %s",__FUNCTION__);
        return NULL;
    }

    rgbBuffer = gifdecoder->frameBufferAtIndex((size_t)index);
    const SkBitmap & skBmp = rgbBuffer->bitmap();
    nSize = skBmp.getSize();
    pResultArray = (int*) skBmp.getPixels();

    if (nSize > nDstBufLen) {
        LOGE("Decode Gif Frame Size %d > DstBuf Len %d", nSize, nDstBufLen);
    }

    LOGI("GetFrameBuffer2[%d] size=%d\n", index, nSize);

    env->SetIntArrayRegion(DstBuf, 0, nSize, pResultArray);

    return nSize;
}


typedef void (*FromColorProc)(void* dst, const SkColor src[], int width,
                              int x, int y);


static void FromColor_D32(void* dst, const SkColor src[], int width,
                          int, int) {
    SkPMColor* d = (SkPMColor*)dst;

    for (int i = 0; i < width; i++) {
        *d++ = SkPreMultiplyColor(*src++);
    }
}

static void FromColor_D565(void* dst, const SkColor src[], int width,
                           int x, int y) {
    uint16_t* d = (uint16_t*)dst;

    DITHER_565_SCAN(y);
    for (int stop = x + width; x < stop; x++) {
        SkColor c = *src++;
        *d++ = SkDitherRGBTo565(SkColorGetR(c), SkColorGetG(c), SkColorGetB(c),
                                DITHER_VALUE(x));
    }
}

static void FromColor_D4444(void* dst, const SkColor src[], int width,
                            int x, int y) {
    SkPMColor16* d = (SkPMColor16*)dst;

    DITHER_4444_SCAN(y);
    for (int stop = x + width; x < stop; x++) {
        SkPMColor c = SkPreMultiplyColor(*src++);
        *d++ = SkDitherARGB32To4444(c, DITHER_VALUE(x));
    }
}


static FromColorProc ChooseFromColorProc(SkBitmap::Config config) {
    switch (config) {
        case SkBitmap::kARGB_8888_Config:
            return FromColor_D32;
        case SkBitmap::kARGB_4444_Config:
            return FromColor_D4444;
        case SkBitmap::kRGB_565_Config:
            return FromColor_D565;
        default:
            break;
    }
    return NULL;
}

static jint
android_webkit_GIFImageParser_nativeGetFrameBitmap(JNIEnv *env, jobject obj
            ,jint index, jobject DstBitmap)
{
    RGBA32Buffer* rgbBuffer = NULL;
    size_t nSize=0;
    GIFImageDecoder *gifdecoder = NULL;
    int  *pResultArray ;
    void* dst = NULL;
    SkBitmap* skbitmap =GetBitmapFromObj(env, DstBitmap);
    int nWidth, nHeight;
    FromColorProc proc;
    const SkColor* src;
    int srcStride;


    if (NULL == skbitmap) {
        LOGE("Null Bitmap\n");
        return 0;
    }

    if (NULL == (gifdecoder = (GIFImageDecoder *)env->GetIntField(obj, fields.mNativeContext))) {
        LOGE("Impossible %s",__FUNCTION__);
        return NULL;
    }

    rgbBuffer = gifdecoder->frameBufferAtIndex((size_t)index);
    const SkBitmap & skBmp = rgbBuffer->bitmap();
    nSize = skBmp.getSize();
    pResultArray = (int*) skBmp.getPixels();

    //However teh rgbBuffer is the Whole Images, therefore there is no offset.
    src = (const SkColor*)pResultArray;


    nWidth = skBmp.width();
    nHeight = skBmp.height();
    srcStride = nWidth;

    skbitmap->lockPixels();
    dst = skbitmap->getPixels();
    proc = ChooseFromColorProc(skbitmap->config());
    if (NULL == dst || NULL == proc) {
        LOGE("Impossible %s",__FUNCTION__);
        return 0;
    }

    dst = skbitmap->getAddr(0, 0);  //rc.left, rc.top
    char *pDstLinePtr;
    char *pSrcLinePtr;

    //Alpha should always be 255 and
    //From ARGB --> ABGR
    if (skbitmap->config() == SkBitmap::kARGB_8888_Config ) {
        for (int y = 0; y < nHeight; y++) {
            pDstLinePtr = (char*)dst;
            pSrcLinePtr = (char*) src;
            for (int x=0;x< nWidth;x++, pDstLinePtr+=4, pSrcLinePtr+=4) {
                //ARGB -->ABGR
                *pDstLinePtr = *(pSrcLinePtr+2);
                *(pDstLinePtr+1) = *(pSrcLinePtr+1);
                *(pDstLinePtr+2) = *(pSrcLinePtr);
                *(pDstLinePtr+3) = *(pSrcLinePtr+3);
            }

            src += srcStride;
            dst = (char*)dst + skbitmap->rowBytes();
        }

    } else {
        // reset to to actual choice from caller
        // now copy/convert each scanline
        for (int y = 0; y < nHeight; y++) {
            proc(dst, src, nWidth, 0, y);
            src += srcStride;
            dst = (char*)dst + skbitmap->rowBytes();
        }
    }

    skbitmap->unlockPixels();

    return 1;
}

static jobject
android_webkit_GIFImageParser_nativeAllocFrameBitmap(JNIEnv *env, jobject obj)
{
    RGBA32Buffer* rgbBuffer = NULL;
    size_t nSize=0;
    GIFImageDecoder *gifdecoder = NULL;
    int  *pResultArray ;
    int nWidth, nHeight;


    if (NULL==(gifdecoder = (GIFImageDecoder *)env->GetIntField(obj, fields.mNativeContext))) {
        LOGE("decode Fail\n");
        return 0;
    }

    rgbBuffer = gifdecoder->frameBufferAtIndex((size_t)0);
    const SkBitmap & skBmp = rgbBuffer->bitmap();
    nSize = skBmp.getSize();
    pResultArray = (int*) skBmp.getPixels();
    nWidth = skBmp.width();
    nHeight = skBmp.height();

    jobject config = env->CallStaticObjectMethod(gBitmapConfig_class, gBitmapConfig_constructorStaticMethodID,
                                                 (jint) SkBitmap::kARGB_8888_Config);
    if (config == NULL) {
        LOGE("can create Config Obj\n");
        return 0;
    }

    jobject bitmap = env->CallStaticObjectMethod(gBitmap_class, gBitmap_createBitmapMethodID, nWidth, nHeight, config);

    return bitmap;
}


static jint
android_webkit_GIFImageParser_nativegetSize(JNIEnv *env, jobject obj
            ,jintArray DstInfoArray,jint nDstInfoArraySize)
{
    LOGD("Not Implement\n");
    return 0;
}



static jobject
android_webkit_GIFImageParser_frameRectAtIndex(JNIEnv *env, jobject obj,jint index)
{
    RGBA32Buffer* rgbBuffer = NULL;
    size_t nSize=0;
    IntRect iRect;

    jint mx= 0;
    jint my= 0;
    jint mright = 0;
    jint mbottom = 0;

    GIFImageDecoder *gifdecoder = (GIFImageDecoder *)env->GetIntField(obj, fields.mNativeContext);
    if (NULL == gifdecoder)
        return NULL;

    rgbBuffer = gifdecoder->frameBufferAtIndex((size_t)index);
    if (NULL == rgbBuffer)
    {
        LOGE("gifdecoder can get data Buffer");
        return NULL;
    }

    const SkBitmap &skBmp = rgbBuffer->bitmap();
    LOGI("android_webkit_GIFImageParser_frameRectAtIndex(): w=%d, h=%d", skBmp.width(), skBmp.height());

    mx = my = 0;
    mright = skBmp.width();
    mbottom = skBmp.height();

    return createRect(env, mx, my, mright, mbottom);
}

static jlong
android_webkit_GIFImageParser_frameDurationAtIndex(JNIEnv *env, jobject obj,jint index)
{
      RGBA32Buffer* rgbBuffer = NULL;
      size_t nSize=0;
      IntRect iRect;

      jint mx= 0;
      jint my= 0;
      jint mright = 0;
      jint mbottom = 0;

    GIFImageDecoder *gifdecoder = (GIFImageDecoder *)env->GetIntField(obj, fields.mNativeContext);
    if(NULL == gifdecoder)
        return NULL;

    rgbBuffer = gifdecoder->frameBufferAtIndex((size_t)index);
    if(NULL == rgbBuffer)
    {
        LOGE("gifdecoder can get data Buffer");
        return NULL;
    }

    long delay = rgbBuffer->duration();
    return delay;
}



static void
android_webkit_GIFImageParser_SetData(JNIEnv *env, jobject obj, jstring path)
{
      const char *pathStr;
      int size = 0;
      FILE* mfile = NULL;
      char* buf = NULL;
      int index = 0;

      PassRefPtr<SharedBuffer> mbuffer = NULL;
      LOGW("Enter android_webkit_GIFImageParser_SetData");

     if (path == NULL) {
     LOGE("path is null");
        jniThrowException(env, "java/lang/IllegalArgumentException", NULL);
        return;
      }

      GIFImageDecoder *gifdecoder = (GIFImageDecoder *)env->GetIntField(obj, fields.mNativeContext);

    if(NULL == gifdecoder)
        return;
      pathStr = env->GetStringUTFChars(path, NULL);
       if(NULL == pathStr)
    {
        jniThrowException(env, "java/lang/java.io.UTFDataFormatException", NULL);
        LOGE("GetStringUTFChars fail");
        return;
    }
      /*Read file*/
      mfile = fopen(pathStr,"r");
      if(NULL == mfile)
       {
        LOGE("fopen fail");
        return;
       }
    mbuffer = SharedBuffer::create();
    if(NULL == mbuffer)
    {
        jniThrowException(env, "java/lang/OutOfMemoryError", NULL);
        LOGE("memory allocate fail");
        return;
    }
    mbuffer->ref();

    if(mfile!=NULL)
    {
          fseek(mfile,0,SEEK_END);
       size = ftell(mfile);
       buf = (char*)malloc(size);

       if(NULL == buf)
       {
        jniThrowException(env, "java/lang/OutOfMemoryError", NULL);
        LOGE("memory allocate fail");
        return;
       }
       memset(buf,0,(size_t)size);
       fseek(mfile,0,SEEK_SET);
       fread(buf,size,1,mfile);
       fclose(mfile);

    mbuffer->clear();
    mbuffer->append(buf,size);
    gifdecoder->setData(mbuffer.get(),false);
    mbuffer->deref();

    }

    env->ReleaseStringUTFChars(path, pathStr);
    if(buf!=NULL){
        free(buf);
        buf=NULL;
    }
}

static jint
android_webkit_GIFImageParser_repetitionCount(JNIEnv *env, jobject obj)
{
    GIFImageDecoder *gifdecoder = (GIFImageDecoder *)env->GetIntField(obj, fields.mNativeContext);
    if(NULL == gifdecoder)
        return -1;
    return gifdecoder->repetitionCount();
}

static jobject
android_webkit_GIFImageParser_Size(JNIEnv *env, jobject obj)
{

    GIFImageDecoder *gifdecoder = (GIFImageDecoder *)env->GetIntField(obj, fields.mNativeContext);
    if(NULL == gifdecoder)
        return NULL;

    IntSize mSize = gifdecoder->size();
    int w = mSize.width();
    int h = mSize.height();

    return createRect(env, 0, 0, w, h);
}

static void
android_webkit_GIFImageParser_SetRawData(JNIEnv *env, jobject obj, jbyteArray byteArray)
{

      jint len = 0;
      char* bytebuffer = NULL;
      int index = 0;
      PassRefPtr<SharedBuffer> mbuffer = NULL;



      LOGW("Enter android_webkit_GIFImageParser_SetRawData");

     if (byteArray == NULL) {
         LOGE("path is null");
        jniThrowException(env, "Parameter: java/lang/IllegalArgumentException", NULL);
        return;
      }

    GIFImageDecoder *gifdecoder = (GIFImageDecoder *)env->GetIntField(obj, fields.mNativeContext);

    if(NULL == gifdecoder)
        return;

    len = env->GetArrayLength(byteArray);

    bytebuffer = (char*)env->GetByteArrayElements(byteArray,JNI_FALSE); //Not Copy
    if(NULL == bytebuffer)
        return;

    mbuffer = SharedBuffer::create();
    if(NULL == mbuffer)
    {
        env->ReleaseByteArrayElements(byteArray,(jbyte*)bytebuffer,0);
        jniThrowException(env, "java/lang/OutOfMemoryError", NULL);
        LOGE("memory allocate fail");
        return;
    }
    mbuffer->ref();
    mbuffer->clear();
    mbuffer->append(bytebuffer,len*sizeof(char));
    gifdecoder->setData(mbuffer.get(),false);
    mbuffer->deref();

    env->ReleaseByteArrayElements(byteArray,(jbyte*)bytebuffer,0);
    LOGW("Leave android_webkit_GIFImageParser_SetRawData");
}

static void
android_webkit_GIFImageParser_Setup(JNIEnv *env, jobject obj, jint value)
{
     LOGV("Enter android_webkit_GIFImageParser_SetValue");
     env->SetIntField(obj, fields.value, (value));

     LOGV("Leave android_webkit_GIFImageParser_SetValue");
}

static jint
android_webkit_GIFImageParser_GetValue(JNIEnv *env, jobject obj)
{
       int value  = -1;
    int mContext = 0;
    LOGI("Enter android_webkit_GIFImageParser_GetValue");

       mContext = env->GetIntField(obj, fields.mNativeContext);
    if(NULL ==  mContext)
    {
        value =-10;
    }
    else
    {
        value = env->GetIntField(obj, fields.value);
    }
    LOGI("Leave android_webkit_GIFImageParser_GetValue");
       return value;
}


static void
android_webkit_GIFImageParser_nativeBegin(JNIEnv *env, jobject obj)
{
    LOGI("Enter android_webkit_GIFImageParser_nativeBegin");

    int nSize;


    LOGI("sizeof ImageDecoder=%d sizeof RGBA32Buffer=%d",sizeof(ImageDecoder),sizeof(RGBA32Buffer));

    GIFImageDecoder *gifdecoder = new GIFImageDecoder();
    LOGI("gifdecoder new:0x%x", gifdecoder);
    env->SetIntField(obj,fields.mNativeContext,(int)gifdecoder);
    LOGW("LEAVE android_webkit_GIFImageParser_nativeBegin");
}

static void
android_webkit_GIFImageParser_nativeRelease(JNIEnv *env, jobject obj)
{

    LOGI("Enter android_webkit_GIFImageParser_nativeRelease");

    GIFImageDecoder* decoder = (GIFImageDecoder*) env->GetIntField(obj, fields.mNativeContext);
    if(NULL!=decoder)
    {
        LOGI("gifdecoder delete:0x%x", decoder);
        delete decoder;
        decoder = NULL;
        env->SetIntField(obj,fields.mNativeContext,(int)decoder);
    } else {
        LOGI("gifdecoder NULL");
    }
}

/*

actually, draw on overlaybuf
*/
static void
composebuff_bymask(int* bgbuf, int* fgbuf,
    int* overlaybuf, int* maskbuf, int maskColor, IntRect& m_rect,int width, int height)
{

    int left= m_rect.x();
    int top= m_rect.y();
    int right = left + m_rect.width();
    int bottom = top + m_rect.height();
    int hi = 0;
    int wi = 0;
    int maskindex = 0;
    int DestIndex = 0;
    int SensorBufferIndex = 0;
    int overBufferIndex=0;
    int mask = 0x00000000;

    maskindex = top*width;
    DestIndex = width*top;
    SensorBufferIndex = width * top;

    if(NULL == bgbuf || NULL == fgbuf || NULL == overlaybuf)
        return;

    if(NULL == maskbuf)
    {
        maskbuf =  bgbuf;
        maskindex = top*width;
    }

    for(hi=top;hi<bottom;hi++)
    {
        for(wi=left; wi<right; wi++)
        {

            mask = maskbuf[maskindex+wi];

            if(maskColor == mask) //0XFF000000
            {
                bgbuf[DestIndex+wi] = fgbuf[SensorBufferIndex+wi];
            }
            overlaybuf[overBufferIndex] =bgbuf[DestIndex+wi];
            overBufferIndex++;
        }
        maskindex+=width;
        DestIndex+=width;
        SensorBufferIndex+=width;
    }
}

static void
android_webkit_GIFImageParser_ComposeFrame(JNIEnv *env, jobject obj, jintArray bgbuf, jintArray fgbuf,
    jintArray overlaybuf, jintArray maskbuf, jint maskColor, jobject objrect,jint width, jint height)
{
    jint* m_bgbuf = NULL;
    jint* m_fgbuf = NULL;
    jint* m_overlaybuf = NULL;
    jint* m_maskbuf = NULL;
    int maskargb = 0xFF000000;
    IntRect m_rect;
    int size = width * height;

    jclass RectClazz = env->FindClass("android/graphics/Rect");



    //m_bgbuf

    m_bgbuf = env->GetIntArrayElements(bgbuf, NULL); //Non copy
    m_fgbuf = env->GetIntArrayElements(fgbuf, NULL);
    m_overlaybuf = env->GetIntArrayElements(overlaybuf, NULL);
    m_maskbuf = env->GetIntArrayElements(maskbuf, NULL);

    jfieldID leftID = env->GetFieldID(RectClazz, "left", "I");
    jfieldID topID = env->GetFieldID(RectClazz, "top", "I");
    jfieldID rightID = env->GetFieldID(RectClazz, "right", "I");
    jfieldID bottomID = env->GetFieldID(RectClazz, "bottom", "I");


    int left = env->GetIntField(objrect, leftID);
    int top = env->GetIntField(objrect, topID);
    int right = env->GetIntField(objrect, rightID);
    int bottom = env->GetIntField(objrect, bottomID);

    m_rect.setX(left);
    m_rect.setY(top);
    m_rect.setWidth(right-left);
    m_rect.setHeight(bottom-top);


    composebuff_bymask(m_bgbuf,m_fgbuf,m_overlaybuf,m_maskbuf,maskargb,m_rect,width,height);


    env->ReleaseIntArrayElements(bgbuf,m_bgbuf,0);
    env->ReleaseIntArrayElements(fgbuf,m_fgbuf,0);
    env->ReleaseIntArrayElements(overlaybuf,m_overlaybuf,0);
    env->ReleaseIntArrayElements(maskbuf,m_maskbuf,0);

}





#if 1
static void
composebitmap_bymask(void* bgbuf, void* fgbuf, SkBitmap* bgbitmap, SkBitmap* fgbitmap,
    int* maskbuf, int maskColor, IntRect& m_rect,int width, int height, bool supportMaskLayer)
{

    int left= m_rect.x();
    int top= m_rect.y();
    int right = left + m_rect.width();
    int bottom = top + m_rect.height();
    int hi = 0;
    int wi = 0;
    int maskindex = 0;
    int DestIndex = 0;
    int SensorBufferIndex = 0;
    int overBufferIndex=0;
    int mask = 0x00000000;
    void (*assign_line)(void* dst, void* src);
    int pixelSize = 2;
    int rowbytes = width;
    int bgrowbytes = width;
    int fgrowbytes = width;
    bool hasAlpha = !bgbitmap->isOpaque();
    int fgPixelSize = 2;

    assign_line = NULL;
    if(NULL == bgbitmap || NULL == fgbitmap || NULL == bgbuf || NULL == fgbuf || NULL ==maskbuf)
    {

        return;
    }

    bgrowbytes = bgbitmap->rowBytes();
    fgrowbytes = fgbitmap->rowBytes();

    if (bgbitmap->getConfig() == SkBitmap::kARGB_8888_Config)
    {
         pixelSize = sizeof(uint32_t);
         rowbytes = width<<2;

         if(fgbitmap->getConfig() == SkBitmap::kARGB_8888_Config)
         {
                assign_line = hasAlpha ? assign_D32_Alpha_from_D32 : assign_D32_Opaque_from_D32;
        fgPixelSize = 4;

             }
         else if(fgbitmap->getConfig() == SkBitmap::kRGB_565_Config)
         {
        if(hasAlpha) LOGD("bgbitmap has alpha");
        /* let RGB565 --> 0xFF00 (rgb565->RGB888) */
        LOGI("############composebitmap_bymask ######### : %d",hasAlpha);
        assign_line = assign_D32_Opaque_from_D16;
        assign_line = assign_ABGR_Opaque_from_D16;
        fgPixelSize = 2;
             }


    }
        else
        {
            SkASSERT(bitmap->getConfig() == SkBitmap::kRGB_565_Config);
         pixelSize = sizeof(uint16_t);
         rowbytes = width<<1;
            assign_line = assign_D16_from_D16;
         fgPixelSize = sizeof(uint16_t);
        }

    maskindex = top*width;
    DestIndex = top *bgrowbytes;
    SensorBufferIndex = top *fgrowbytes;


    unsigned char* dest = NULL;
    unsigned char* src =NULL;

    for(hi=top;hi<bottom;hi++)
    {
        for(wi=left; wi<right; wi++)
        {
            if(supportMaskLayer)
            {
                mask = *maskbuf;
                maskbuf++;
            }
            else
            {
                mask = maskbuf[maskindex+wi];
            }


            if(maskColor == mask) //0X00000000
            {

                dest = ((unsigned char*)bgbuf) +DestIndex+wi*pixelSize;
                src = ((unsigned char*)fgbuf) +SensorBufferIndex+wi*fgPixelSize;

                assign_line(dest, src);
            }

        }
        maskindex+=(width);
        DestIndex+=(bgrowbytes);
        SensorBufferIndex+=(fgrowbytes);
    }
}

static void
android_webkit_GIFImageParser_ComposeBitmap(JNIEnv *env, jobject obj, jobject bgbitmap, jobject fgbitmap,
    jintArray maskbuf, jint maskColor, jobject objrect,jint width, jint height)
{


    jint* m_maskbuf = NULL;
    int maskargb = 0xFF000000;
    IntRect m_rect;
    int size = width * height;

    jclass RectClazz = env->FindClass("android/graphics/Rect");
    jclass BitmapClazz = env->FindClass("android/graphics/Bitmap");

    jfieldID nativeBitmapID =  env->GetFieldID(BitmapClazz, "mNativeBitmap", "I");

    SkBitmap* bg_skbitmap = (SkBitmap*)(env->GetIntField(bgbitmap, nativeBitmapID));
    SkBitmap* fg_skbitmap = (SkBitmap*)(env->GetIntField(fgbitmap, nativeBitmapID));

    void* m_vbgbuf = NULL;
    void* m_vfgbuf = NULL;

    fg_skbitmap->lockPixels();
    m_vfgbuf = fg_skbitmap->getPixels();


    bg_skbitmap->lockPixels();
    m_vbgbuf = bg_skbitmap->getPixels();


    if(NULL==m_vfgbuf)
    {
        doThrow(env, "java/lang/NullPointerException", "m_vfgbuf is null");
    }
    if(NULL == m_vbgbuf)
    {
        doThrow(env, "java/lang/NullPointerException", "m_vbgbuf is null");
    }

    if(NULL != maskbuf)
        m_maskbuf = env->GetIntArrayElements(maskbuf, NULL);

    jfieldID leftID = env->GetFieldID(RectClazz, "left", "I");
    jfieldID topID = env->GetFieldID(RectClazz, "top", "I");
    jfieldID rightID = env->GetFieldID(RectClazz, "right", "I");
    jfieldID bottomID = env->GetFieldID(RectClazz, "bottom", "I");


    int left = env->GetIntField(objrect, leftID);
    int top = env->GetIntField(objrect, topID);
    int right = env->GetIntField(objrect, rightID);
    int bottom = env->GetIntField(objrect, bottomID);

    m_rect.setX(left);
    m_rect.setY(top);
    m_rect.setWidth(right-left);
    m_rect.setHeight(bottom-top);

    composebitmap_bymask(m_vbgbuf,m_vfgbuf,bg_skbitmap,fg_skbitmap,m_maskbuf,
            maskargb,m_rect,width,height,false);

    bg_skbitmap->unlockPixels();
    fg_skbitmap->unlockPixels();

    if(m_maskbuf!=NULL)
        env->ReleaseIntArrayElements(maskbuf,m_maskbuf,0);

}



//For No layer image, such as PNG ....
#if 0
static void composebitmap_NoLayer(void* bgbuf, void* fgbuf, SkBitmap* bgbitmap, SkBitmap* fgbitmap, int* maskbuf, int maskColor,IntRect& m_rect, int width, int height)
{
    int left= m_rect.x();
    int top= m_rect.y();
    int right = left + m_rect.width();
    int bottom = top + m_rect.height();
    int hi = 0;
    int wi = 0;
    int DestIndex = 0;
    int SensorBufferIndex = 0;
    int mask = 0x00000000;
    void (*assign_line)(void* dst, void* src);
    void (*mask_assign)(void* dst, void* src);
    int pixelSize = 4;
    int rowbytes = width;
    int srcrowbytes = width;
    int dstrowbytes = width;



    if(NULL == bgbitmap || NULL == fgbitmap || NULL == bgbuf || NULL == fgbuf || NULL == maskbuf)
        return;

    bool hasAlpha = !bgbitmap->isOpaque();



    if (bgbitmap->getConfig() == SkBitmap::kARGB_8888_Config)
    {
         pixelSize = sizeof(uint32_t);
         rowbytes = width<<2;
            assign_line = hasAlpha ? assign_D32_Alpha_from_D32 : assign_D32_Opaque_from_D32;
         mask_assign = hasAlpha ? assign_D32_Alpha_from_D32 : assign_D32_Opaque_from_D32;
    }
        else
        {
            SkASSERT(bitmap->getConfig() == SkBitmap::kRGB_565_Config);
         pixelSize = sizeof(uint16_t);
         rowbytes = width<<1;
            assign_line = assign_D16_from_D16;
         mask_assign = assign_D32_Opaque_from_D16;
        }

    DestIndex = top *rowbytes;
    SensorBufferIndex = top *rowbytes;

    unsigned char* dest = NULL;
    unsigned char* src =NULL;

    for(hi=top;hi<bottom;hi++)
    {
        for(wi=left; wi<right; wi++)
        {
            mask = 0x00000000;
            if(maskColor == mask) //0XFF000000
            {

                dest = ((unsigned char*)bgbuf) +DestIndex+wi*pixelSize;
                src = ((unsigned char*)fgbuf) +SensorBufferIndex+wi*pixelSize;
                assign_line(dest, src);
            }
        }
        DestIndex+=(rowbytes);  //row index
        SensorBufferIndex+=(rowbytes);  //row index
    }


}
#endif

static void
android_webkit_GIFImageParser_ComposeSingleLayerBitmap(JNIEnv *env, jobject obj, jobject bgbitmap, jobject fgbitmap, jintArray maskbuf, jint maskColor, jobject objrect,jint width, jint height)
{



    int maskargb = 0xFF000000;
    IntRect m_rect;
    int size = width * height;
    jint* m_maskbuf = NULL;
    jclass RectClazz = env->FindClass("android/graphics/Rect");
    jclass BitmapClazz = env->FindClass("android/graphics/Bitmap");

    jfieldID nativeBitmapID =  env->GetFieldID(BitmapClazz, "mNativeBitmap", "I");

    SkBitmap* bg_skbitmap = (SkBitmap*)(env->GetIntField(bgbitmap, nativeBitmapID));
    SkBitmap* fg_skbitmap = (SkBitmap*)(env->GetIntField(fgbitmap, nativeBitmapID));

    void* m_vbgbuf = NULL;(void*) bg_skbitmap->getPixels();
    void* m_vfgbuf = NULL;(void*) fg_skbitmap->getPixels();

    m_maskbuf = env->GetIntArrayElements(maskbuf, NULL);

    jfieldID leftID = env->GetFieldID(RectClazz, "left", "I");
    jfieldID topID = env->GetFieldID(RectClazz, "top", "I");
    jfieldID rightID = env->GetFieldID(RectClazz, "right", "I");
    jfieldID bottomID = env->GetFieldID(RectClazz, "bottom", "I");


    int left = env->GetIntField(objrect, leftID);
    int top = env->GetIntField(objrect, topID);
    int right = env->GetIntField(objrect, rightID);
    int bottom = env->GetIntField(objrect, bottomID);
// ------------------------

    m_rect.setX(left);
    m_rect.setY(top);
    m_rect.setWidth(right-left);
    m_rect.setHeight(bottom-top);

    bg_skbitmap->lockPixels();
    m_vbgbuf = (void*) bg_skbitmap->getPixels();
    fg_skbitmap->lockPixels();
    m_vfgbuf = (void*) fg_skbitmap->getPixels();


    composebitmap_bymask(m_vbgbuf,m_vfgbuf,bg_skbitmap,fg_skbitmap,m_maskbuf,
            maskargb,m_rect,width,height,false);

    bg_skbitmap->unlockPixels();
    fg_skbitmap->unlockPixels();
    env->ReleaseIntArrayElements(maskbuf,m_maskbuf,0);
}

#endif

static JNINativeMethod GIFImageParserMethods[] = {
    {"Setup",           "(I)V",                   (void *)android_webkit_GIFImageParser_Setup},
    {"GetValue",        "()I",                    (void *)android_webkit_GIFImageParser_GetValue},

    {"SetData",         "(Ljava/lang/String;)V",  (void *)android_webkit_GIFImageParser_SetData},
    {"frameBufferAtIndex", "(I)[I",               (void *)android_webkit_GIFImageParser_frameBufferAtIndex},
    {"nativeGetFrameBuffer", "(I)[I",(void *)android_webkit_GIFImageParser_nativeGetFrameBuffer},
    {"nativeGetFrameBuffer2", "(I[II)I",(void *)android_webkit_GIFImageParser_nativeGetFrameBuffer2},
    {"nativeGetFrameBitmap", "(ILandroid/graphics/Bitmap;)I", (void *)android_webkit_GIFImageParser_nativeGetFrameBitmap},
    {"nativeAllocFrameBitmap", "()Landroid/graphics/Bitmap;", (void *)android_webkit_GIFImageParser_nativeAllocFrameBitmap},

    {"frameRectAtIndex",   "(I)Landroid/graphics/Rect;",(void *)android_webkit_GIFImageParser_frameRectAtIndex},
    {"frameCount",         "()I",                      (void *)android_webkit_GIFImageParser_frameCount},
    {"nativeBegin",        "()V",                      (void *)android_webkit_GIFImageParser_nativeBegin},
    {"nativeRelease",      "()V",                      (void *)android_webkit_GIFImageParser_nativeRelease},
    {"ComposeFrame",       "([I[I[I[IILandroid/graphics/Rect;II)V",
                (void *)android_webkit_GIFImageParser_ComposeFrame},
    {"ComposeBitmap" ,     "(Landroid/graphics/Bitmap;Landroid/graphics/Bitmap;[IILandroid/graphics/Rect;II)V",
                (void *)android_webkit_GIFImageParser_ComposeBitmap},
    {"ComposeSingleLayerBitmap" ,   "(Landroid/graphics/Bitmap;Landroid/graphics/Bitmap;[IILandroid/graphics/Rect;II)V",                  (void *)android_webkit_GIFImageParser_ComposeSingleLayerBitmap},
    {"frameDurationAtIndex","(I)J",(void*)android_webkit_GIFImageParser_frameDurationAtIndex},
    {"setRawData",          "([B)V",  (void *)android_webkit_GIFImageParser_SetRawData},
    {"repetitionCount",     "()I",  (void *)android_webkit_GIFImageParser_repetitionCount},
    {"size",     "()Landroid/graphics/Rect;",  (void *)android_webkit_GIFImageParser_Size}
};


static jclass make_globalref(JNIEnv* env, const char classname[]) {
    jclass c = env->FindClass(classname);
    SkASSERT(c);
    return (jclass)env->NewGlobalRef(c);
}

#define hasException(x) hasException1(x, __FUNCTION__,__LINE__)

static bool hasException1(JNIEnv *env, const char *szfunction, const int nLine) {
    if (env->ExceptionCheck() != 0) {
        LOGE("***Uncaught exception returned from Java call!:%s :%d\n", szfunction, nLine);
        env->ExceptionDescribe();
        LOGE("***??***");
        return true;
    }
    return false;
}

static jobject createRect(JNIEnv* env, jint left, jint top, jint right, jint bottom)
{
    #if 0
    jobject obj = env->AllocObject(gRect_class);
    if (obj) {
        env->CallVoidMethod(obj, gRect_constructorMethodID,left, top, right, bottom);
        if (hasException(env)) {
            LOGE("Error");
            obj = env->NewObject(gRect_class,gRect_constructorMethodID,left, top, right, bottom);
            if (hasException(env)) {
                LOGE("Error2");
                obj = NULL;
            }
        }
    }
    #else
    jobject obj = env->NewObject(gRect_class,gRect_constructorMethodID,left, top, right, bottom);
    if (hasException(env)) {
        obj = NULL;
        LOGE("*** here");
    }
    #endif
    return obj;
}

static int register_android_graphics_Graphics(JNIEnv* env)
{
    gRect_class = make_globalref(env, "android/graphics/Rect");
    gRect_constructorMethodID = env->GetMethodID(gRect_class, "<init>"/*"Rect"*/, "(IIII)V");
    gBitmap_class = make_globalref(env, "android/graphics/Bitmap");
    gBitmap_mNativeBitmap =  env->GetFieldID(gBitmap_class, "mNativeBitmap", "I");
    gBitmap_createBitmapMethodID = env->GetStaticMethodID(gBitmap_class,"createBitmap","(IILandroid/graphics/Bitmap$Config;)Landroid/graphics/Bitmap;");
    gBitmapConfig_class = make_globalref(env, "android/graphics/Bitmap$Config");
    gBitmapConfig_constructorStaticMethodID = env->GetStaticMethodID(gBitmapConfig_class,"nativeToConfig", "(I)Landroid/graphics/Bitmap$Config;");
    return 0;
}



static const char* const kClassPathName = "android/webkit/GIFImageParser";

int register_android_webkit_GIFImageParser(JNIEnv *env)
{
    jclass clazz;
    LOGV("Enter register_android_webkit_GIFImageParser");
    clazz = env->FindClass(kClassPathName);
     int retval = 0;


    if (clazz == NULL) {
        LOGE("Can't find android/webkit/GIFImageParser");
        return -1;
    }

    fields.value = env->GetFieldID(clazz, "value", "I");
    fields.mNativeContext = env->GetFieldID(clazz, "nativeContext", "I");

    register_android_graphics_Graphics(env);
    retval = jniRegisterNativeMethods(env,kClassPathName, GIFImageParserMethods, NELEM(GIFImageParserMethods));

    LOGV("Leave register_android_webkit_GIFImageParser");
    return retval;

}

}//end namespace android
