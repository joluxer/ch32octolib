all : flash

TARGET:=blink

TARGET_MCU?=CH32V003
ADDITIONAL_C_FILES+=startup_ch32v003.c
LINKER_SCRIPT:=ch32v003_flash08.ld
include ../../ch32fun/ch32fun.mk

flash : cv_flash
clean : cv_clean


