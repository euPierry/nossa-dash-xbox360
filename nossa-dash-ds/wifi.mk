# O programa de capas por Wi-Fi, que a dash abre: vai para NossaDash/sistema/wifi.nds no cartão.
NAME		:= wifi-nds
GAME_TITLE	:= Capas por Wi-Fi
GAME_SUBTITLE	:= Nossa Dash
GAME_AUTHOR	:= Pierry
GAME_ICON	:= arte/icone.png
SOURCEDIRS	:= fonte/gfx.c fonte/imagens.c wifi
CFLAGS		:= -std=gnu2x -Wextra -Wno-unused-parameter
export BLOCKSDS	?= /opt/wonderful/thirdparty/blocksds/core
ARM7ELF		= $(BLOCKSDS)/sys/arm7/main_core/arm7_dswifi.elf
LIBS		:= -ldswifi9 -lnds9
LIBDIRS		:= $(BLOCKSDS)/libs/dswifi $(BLOCKSDS)/libs/libnds
include $(BLOCKSDS)/sys/default_makefiles/rom_arm9/Makefile
