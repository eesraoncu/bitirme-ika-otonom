# Sanal kart (SIL, K-075): kartın yazılımı Linux için derlenir.
#
# Kullanım (depo kökünden):
#   make -C firmware/host          → firmware/host/build/sanal_kart
#   firmware/host/build/sanal_kart
#   make -C firmware/host clean
#
# firmware/app/ içindeki her .c derlenir; yalnız donanıma dokunan beş kart
# dosyası yerine bu klasördeki *_host.c ikizleri girer. Bu klasör app/'in
# DIŞINDA durur: CubeIDE app/'teki her .c'yi kart için derliyor.

APP      := ../app
BUILD    := build

# Donanıma dokunan beş kart dosyası (K-075). İkizleri: *_host.c.
BOARD_ONLY := $(APP)/links/serial_link.c \
              $(APP)/links/can_link.c \
              $(APP)/rules/heartbeat/heartbeat.c \
              $(APP)/timing/dwt.c \
              $(APP)/platform/platform_stm32.c

APP_SRC  := $(filter-out $(BOARD_ONLY),$(sort $(shell find $(APP) -name '*.c')))
HOST_SRC := $(addprefix ../host/,$(sort $(wildcard *.c)))
OBJ      := $(patsubst ../%.c,$(BUILD)/%.o,$(APP_SRC) $(HOST_SRC))

CC       ?= gcc
CPPFLAGS := -I$(APP) -I../../shared/protocol/c -I../../secrets
# PC testlerindeki bayraklar (firmware/tests): en küçük uyarı da hata.
CFLAGS   := -std=c11 -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion \
            -Werror -O2 -g -MMD -MP

ifeq ($(wildcard ../../secrets/hmac_key.h),)
$(error secrets/hmac_key.h yok. Depo kökünden bir kez: python3 tools/gen_key.py)
endif

.PHONY: all clean
all: $(BUILD)/sanal_kart

$(BUILD)/sanal_kart: $(OBJ)
	$(CC) -o $@ $^

$(BUILD)/%.o: ../%.c
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c -o $@ $<

clean:
	rm -rf $(BUILD)

-include $(OBJ:.o=.d)
