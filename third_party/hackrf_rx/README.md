# Локальный SGPIO/GPIO из HackRF

Это замкнутый набор исходников для существующего RX pre-r6, а не новый подмодуль
и не копия всего HackRF/libopencm3. Сборка не требует внешнего checkout.

Происхождение:
- HackRF: https://github.com/portapack-mayhem/hackrf.git,
  `b80cddb56bbfd01c9a951dc5000826b53f463767`, каталог `firmware/`.
- Вложенный libopencm3: `cfc2f3451486f6f05cc5e05ff6b5308269980fe3`.

Все 13 файлов C/H скопированы побайтно. [manifest.json](manifest.json) содержит
исходные относительные пути и SHA256. Набор получен из compiler dependency files
двух реально компилируемых объектов, а не из предположений о нужных регистрах.

| Часть | Файлы |
|---|---|
| Компилируемые C | common/sgpio.c, common/gpio_lpc.c |
| Заголовки HackRF | common/{sgpio,gpio,gpio_lpc,platform_detect,platform_gpio,platform_scu,clock_io}.h |
| Заголовки libopencm3 | libopencm3/include/libopencm3/cm3/common.h; lpc43xx/{scu,sgpio,memorymap}.h |

В прошивку попадают sgpio_config, sgpio_set_slice_mode, sgpio_configure,
sgpio_cpld_stream_enable/disable, sgpio_cpld_set_mixer_invert и gpio_write.
Остальные функции исходного драйвера удаляет linker --gc-sections. Полные
заголовки оставлены без правок для сохранения проверенного кода; библиотека
libopencm3 не собирается и не линкуется. Дополнительные реализации USB/TX,
clock_io, platform_gpio, platform_scu и libopencm3 не импортированы.

CMake target sgpio_rx_m4 сохраняет прежние flags и IS_NOT_PRALINE=1.
PortaOS по-прежнему владеет clocks/pinmux/DMA lifecycle в
[sgpio_m4.cpp](../../platform/lpc4320/sgpio_m4.cpp); фиксированный профиль платы
задаёт [hackrf_platform.cpp](../../boards/h4m/hackrf_platform.cpp).
Это не autodetection и не включение TX.

Исходные copyright/license notices сохранены. HackRF: GPL-2.0-or-later,
[COPYING](COPYING). Четыре заголовка libopencm3: LGPL-3.0-or-later,
[libopencm3/COPYING.LGPL3](libopencm3/COPYING.LGPL3) и
[libopencm3/COPYING.GPL3](libopencm3/COPYING.GPL3).
Лицензия нового кода PortaOS этим не выбирается.

После удаления подмодуля выполнена чистая сборка images и QEMU test_rx_dma.
Все загружаемые секции M0/M4 и portaos.bin побайтно совпали с рабочей сборкой
до переноса. Build ID обоих ядер также остались прежними.
