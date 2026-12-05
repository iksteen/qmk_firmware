RGBLIGHT_DRIVER = custom
RGB_MATRIX_CUSTOM_KB = yes
UART_DRIVER_REQUIRED = yes

SRC += \
    side_light.c \
    rgb_record.c \
    wireless/wireless.c \
    wireless/transport.c \
    wireless/lowpower.c \
    wireless/lpwr_wb32.c \
    wireless/module.c \
    wireless/smsg.c \
    wireless/md_raw.c
