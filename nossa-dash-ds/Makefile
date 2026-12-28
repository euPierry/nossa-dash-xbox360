# Nossa Dash para Nintendo DS, com BlocksDS. Sem o BlocksDS instalado: ./compilar.sh usa a imagem do Docker.
NAME		:= nossa-dash
GAME_TITLE	:= Nossa Dash
GAME_SUBTITLE	:= Todos os seus jogos, do seu jeito
GAME_AUTHOR	:= Pierry
GAME_ICON	:= arte/icone.png
SOURCEDIRS	:= fonte ds
ARM7ELF		= $(BLOCKSDS)/sys/arm7/main_core/arm7_minimal.elf
CFLAGS		:= -std=gnu2x -Wextra -Wno-unused-parameter
export BLOCKSDS	?= /opt/wonderful/thirdparty/blocksds/core
include $(BLOCKSDS)/sys/default_makefiles/rom_arm9/Makefile
