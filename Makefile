BOARD ?= esp32
CHIP ?= esp32
UPLOAD_PORT ?= /dev/ttyUSB0
BUILD_MEMORY_TYPE ?= qio_qspi
EXCLUDE_DIRS=${HOME}/Arduino/libraries/lvgl|${HOME}/Arduino/libraries/LovyanGFX|${HOME}/Arduino/libraries/esp32csim
BUILD_EXTRA_FLAGS += -DESP32
include ~/Arduino/libraries/makeEspArduino/makeEspArduino.mk
