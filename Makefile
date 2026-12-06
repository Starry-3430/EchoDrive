# EchoDrive - Phase A System Test
#
# Build host: Ubuntu (Linux).  Theos supports Linux and macOS hosts only,
# so this Makefile is never expected to run on Windows.
#
# Target: iPad4,1 / iOS 12.5.8 / arm64.
# ARCHS is intentionally arm64 only: the A7 has no arm64e.

TARGET := iphone:clang:16.5:12.0
ARCHS  := arm64

TOOL_NAME := echodrive-systest

echodrive-systest_FILES := \
	daemon/main.c \
	daemon/logger.c \
	daemon/path.c \
	daemon/fs.c \
	daemon/net.c \
	daemon/sysinfo.c

echodrive-systest_CFLAGS := -std=gnu99 -O2 -Wall -Wextra -Wno-unused-parameter -Iinclude
echodrive-systest_INSTALL_PATH := /usr/local/bin

include $(THEOS)/makefiles/common.mk
include $(THEOS_MAKE_PATH)/tool.mk
