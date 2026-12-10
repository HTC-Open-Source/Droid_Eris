ifeq ($(TARGET_ARCH),arm)

LOCAL_PATH:= $(call my-dir)
include $(CLEAR_VARS)

LOCAL_CFLAGS+= \
	 -DANDROID \
  	 -DDBUS_COMPILATION \
	 -DDBUS_MACHINE_UUID_FILE=\"/etc/machine-id\"

ifneq ($(DEBUG),0)
LOCAL_CFLAGS += -g
else
LOCAL_CFLAGS += -O2
endif


LOCAL_SRC_FILES:=  \
		dsend.c

LOCAL_LDLIBS += -lpthread
LOCAL_C_INCLUDES +=  $(ANDROID_BUILD_TOP)/external/dbus 
LOCAL_SHARED_LIBRARIES += libdbus
LOCAL_STATIC_LIBRARIES += libdbus-tools-common


LOCAL_MODULE:=dsend

LOCAL_MODULE_CLASS := EXECUTABLES
LOCAL_MODULE_SUFFIX := $(TARGET_EXECUTABLE_SUFFIX)
LOCAL_PRELINK_MODULE := false

include $(BUILD_SYSTEM)/dynamic_binary.mk

$(linked_module): $(TARGET_CRTBEGIN_DYNAMIC_O) $(all_objects) $(all_libraries) $(TARGET_CRTEND_O)
	@mkdir -p $(dir $@)
	@echo "target Executable: $(PRIVATE_MODULE) ($@)"
	$(hide) $(TARGET_CXX) -nostdlib -Bdynamic -Wl,-T,$(BUILD_SYSTEM)/armelf.x \
		-Wl,-dynamic-linker,/system/bin/linker \
		-Wl,--gc-sections \
		-Wl,-z,nocopyreloc \
		-o $@ \
		$(TARGET_GLOBAL_LD_DIRS) \
		-Wl,-rpath-link=$(TARGET_OUT_INTERMEDIATE_LIBRARIES) \
		$(call normalize-target-libraries,$(PRIVATE_ALL_SHARED_LIBRARIES)) \
		$(TARGET_CRTBEGIN_DYNAMIC_O) \
		$(PRIVATE_ALL_OBJECTS) \
		-Wl,--start-group,$(subst $(space),,$(addsuffix $(comma),$(PRIVATE_ALL_STATIC_LIBRARIES)))--end-group \
		$(PRIVATE_LDFLAGS) \
		$(TARGET_LIBGCC) \
		$(TARGET_CRTEND_O)

endif
