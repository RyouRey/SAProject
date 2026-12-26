# ndk-build / AML's Compiler. Header AML ikut di jni/include/mod.
LOCAL_PATH := $(call my-dir)
include $(CLEAR_VARS)
LOCAL_CPP_EXTENSION := .cpp
LOCAL_MODULE    := Iris
IRIS_SRC := $(wildcard $(LOCAL_PATH)/app/*.cpp $(LOCAL_PATH)/platform/*.cpp $(LOCAL_PATH)/game/*.cpp \
                       $(LOCAL_PATH)/core/*.cpp $(LOCAL_PATH)/feature/*.cpp $(LOCAL_PATH)/feature/engine/*.cpp $(LOCAL_PATH)/feature/water/*.cpp \
                       $(LOCAL_PATH)/math/*.cpp)
LOCAL_SRC_FILES := $(IRIS_SRC:$(LOCAL_PATH)/%=%) include/mod/logger.cpp
LOCAL_C_INCLUDES := $(LOCAL_PATH) $(LOCAL_PATH)/include
LOCAL_CFLAGS    := -O2 -DNDEBUG -fno-exceptions -fno-rtti
LOCAL_CPPFLAGS  := -std=c++17
LOCAL_LDLIBS    := -llog -ldl -lm
include $(BUILD_SHARED_LIBRARY)
