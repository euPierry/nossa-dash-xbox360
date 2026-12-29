# Gera nossa-dash.nro, o programa de teste do Switch. Precisa do devkitPro (switch-dev, deko3d e uam).
ifeq ($(strip $(DEVKITPRO)),)
$(error Defina DEVKITPRO com a pasta do devkitPro)
endif
include $(DEVKITPRO)/libnx/switch_rules
# a instalação do Linux traz as ferramentas nestas duas pastas
export PATH := $(DEVKITPRO)/tools/bin:$(DEVKITPRO)/devkitA64/bin:$(PATH)

DASH     := ../nossa-dash
BUILD    := build
VERSAO   := 0.1
FONTES   := $(addprefix $(DASH)/,main.c ui.c covers.c looks.c work.c community.c) comum.c ausente.c sistema_switch.c tela_switch.c
OBJETOS  := $(addprefix $(BUILD)/,$(notdir $(FONTES:.c=.o)))
VPATH    := $(DASH) .

ARCH     := -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE
CFLAGS   := -std=gnu23 -O2 -g -Wall -Wextra -Wframe-larger-than=60000 -Wno-unused-function -Wno-format-truncation -ffunction-sections -fdata-sections $(ARCH) \
            -D__SWITCH__ -D_GNU_SOURCE= -DNOSSA_SWITCH -include caminho.h -Iinc -I. -I$(DASH) -I$(LIBNX)/include --embed-dir=$(BUILD) --embed-dir=$(DASH)
LDFLAGS  := -specs=$(LIBNX)/switch.specs -g $(ARCH) -Wl,--gc-sections -L$(LIBNX)/lib

nossa-dash.nro: $(BUILD)/nossa-dash.elf $(BUILD)/nossa-dash.nacp
	elf2nro $< $@ --icon=$(LIBNX)/default_icon.jpg --nacp=$(BUILD)/nossa-dash.nacp

$(BUILD)/nossa-dash.nacp: Makefile | $(BUILD)
	nacptool --create "Nossa Dash (teste)" "Nossa Dash" "$(VERSAO)" $@

$(BUILD)/nossa-dash.elf: $(OBJETOS)
	$(CC) $(LDFLAGS) $^ -ldeko3dd -lnx -lm -o $@

$(BUILD)/tela_switch.o: $(BUILD)/tela_vert.dksh $(BUILD)/tela_frag.dksh

$(BUILD)/%.o: %.c | $(BUILD)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

$(BUILD)/tela_vert.dksh: shaders/tela.vert | $(BUILD)
	uam -s vert -o $@ $<
$(BUILD)/tela_frag.dksh: shaders/tela.frag | $(BUILD)
	uam -s frag -o $@ $<

$(BUILD):
	mkdir -p $@

clean:
	rm -rf $(BUILD) nossa-dash.nro
.PHONY: clean
-include $(OBJETOS:.o=.d)
