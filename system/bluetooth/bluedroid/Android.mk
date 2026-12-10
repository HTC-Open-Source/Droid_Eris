#
# libbluedroid
#

LOCAL_PATH:= $(call my-dir)

ifeq ($(HAVE_CUSTOM_BRCM_BTLA),true)
# Relative path from current dir to vendor brcm
BRCM_BT_SRC_ROOT_PATH := ../../../vendor/brcm

# Relative path from <mydroid> to brcm base
BRCM_BT_INC_ROOT_PATH := ./vendor/brcm
endif

include $(CLEAR_VARS)

LOCAL_SRC_FILES := \
	bluetooth.c

LOCAL_C_INCLUDES := \
	$(LOCAL_PATH)/include \
	system/bluetooth/bluez-clean-headers

ifeq ($(HAVE_CUSTOM_BRCM_BTLA),true)
LOCAL_CFLAGS += -DBT_ALT_STACK
endif


ifeq ($(HAVE_CUSTOM_BRCM_BTLA),true)
LOCAL_C_INCLUDES += \
	$(BRCM_BT_INC_ROOT_PATH)/adaptation/dtun/include \
	$(BRCM_BT_INC_ROOT_PATH)/adaptation/include
endif


LOCAL_SHARED_LIBRARIES := \
	libcutils

LOCAL_MODULE := libbluedroid

include $(BUILD_SHARED_LIBRARY)
