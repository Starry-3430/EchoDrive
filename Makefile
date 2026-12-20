# EchoDrive - build targets
#
# Build host: Ubuntu (Linux).  Theos supports Linux and macOS hosts only,
# so this Makefile is never expected to run on Windows.
#
# Target: iPad4,1 / iOS 12.5.8 / arm64.
# ARCHS is intentionally arm64 only: the A7 has no arm64e.
#
# Two tool names are produced from the same sources:
#   echodrive          System Test, --serve echo server and --daemon watchdog
#   echodrive-systest  the original Phase A/B binary name (kept for scripts/docs)

TARGET := iphone:clang:16.5:12.0
ARCHS  := arm64

TOOL_NAME := echodrive echodrive-systest

DAEMON_SRC := \
	daemon/main.c \
	daemon/supervisor.c \
	daemon/logger.c \
	daemon/path.c \
	daemon/fs.c \
	daemon/net.c \
	daemon/sysinfo.c

echodrive_FILES := $(DAEMON_SRC)
echodrive_CFLAGS := -std=gnu99 -O2 -Wall -Wextra -Wno-unused-parameter -Iinclude
echodrive_INSTALL_PATH := /usr/local/bin

echodrive-systest_FILES := $(DAEMON_SRC)
echodrive-systest_CFLAGS := -std=gnu99 -O2 -Wall -Wextra -Wno-unused-parameter -Iinclude
echodrive-systest_INSTALL_PATH := /usr/local/bin

include $(THEOS)/makefiles/common.mk
include $(THEOS_MAKE_PATH)/tool.mk
