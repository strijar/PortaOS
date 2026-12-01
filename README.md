# PortaOS

**Small core. Endless applications.**

Минимальная C++ платформа для HackRF One pre-r6 + PortaPack H4M, LPC4320.
Текущая итерация по указанию владельца: **GUI/SD/приложения на M0,
M4 отдельно для будущего DSP, оба ядра 200 MHz**. Образ собран, проверен программно
и подтверждён владельцем на устройстве: ввод, hello, M4 link OK, Exit 42
и повторный запуск.
Предыдущие M4/96 MHz LCD, входы, SD/FAT и hello подтверждены владельцем;
история сохранена в [BRINGUP.md](BRINGUP.md) и [TODO.md](TODO.md).

M4 проверяет AHB RAM, настраивает Si5351 CLK7 → GP_CLKIN 40 MHz,
PLL1 → 100 → 200 MHz и SPIFI 100 MHz из SRAM, затем запускает M0.
M0 исполняет Lacon, LCD/input, SD/FAT, браузер и hello.
M4 ожидает запросов; сейчас реализован только обмен ping с проверкой ответа.
DSP/DMR, аудио и загрузка M4 payload пока не реализованы. RF TX не включается.
SPI Flash, CPLD и SD автоматически не записываются.

**Проверено владельцем:** изображение, кнопки/энкодер, hello с `M4 link OK`,
код выхода 42 и повторный запуск. I2C START и RITIMER input исправлены.
[История исправлений](BRINGUP.md#изображение-работает-исправление-ввода-m0-через-ritimer).

## Сборка и проверка hello

```sh
export PATH=$HOME/toolchain/xpack-arm-none-eabi-gcc-15.2.1-1.1/bin:$PATH
cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=cmake/arm-none-eabi.cmake \
  -DCMAKE_C_FLAGS= -DCMAKE_CXX_FLAGS= -DCMAKE_ASM_FLAGS= \
  -DPORTAOS_MEMORY_DIAGNOSTICS=OFF
cmake --build build -j4
```

Пустые общие flags удаляют прежние M4 hard-float настройки из CMake cache;
ISA теперь задаётся отдельно каждому target. Собираются согласованные файлы:

- `build/portaos.bin` — **130208 B**, единый образ для SPI Flash.
- `build/apps/hello.app` — **1512 B**, скопировать на SD взамен старого hello.
- `build/portaos.elf` — M0, **186440 B**; `build/portaos_m4.elf` — M4, **11732 B**.
- `*.raw.bin` — внутренние части, отдельно на устройство не загружать.

При работающей проверенной HackRF USB firmware в RAM владелец выполняет:

```sh
hackrf_spiflash -i -w build/portaos.bin
```

Порядок входа через ROM DFU и восстановления — [BRINGUP.md](BRINGUP.md#проверка-m0--200-mhz).
XIP BIN не является DFU RAM-образом.

Ожидается заголовок `SD M0 @200 MHz`. Открыть новый `hello.app`:
`Hello M0 / 200 MHz`, `M4 link OK`; проверить Slider, Exit → `APP returned 42`,
Rescan и повторный запуск. Перед показом hello проверяет CPUID M0 и реальный
ответ M4. Отдельная серия измерений не нужна, диагностика памяти выключена.

## GUI и приложения

RGB565, частичная отрисовка буфером 240×8 (3840 B), без полного framebuffer.
Общие статические стили brass, JetBrains Mono 12/16 px. Lacon остаётся
чистым submodule `2aea2b8`; платформенные адаптеры находятся в PortaOS.
TN по умолчанию, IPS — `-DPORTAOS_LCD_IPS=ON`; автоматического определения нет.

SDHC/SDXC, FAT16/FAT32, ASCII LFN до 255 символов; только чтение,
400 kHz, 1-bit, без DMA/RTOS. Нет SDSC, exFAT, GPT, FAT12 и Unicode LFN.
Энкодер меняет фокус, Up/Down выбирают строку, Select/Right открывают папку
или `.app`, Left/`..` возвращают к родителю. Rescan освобождает браузер
и создаёт заново. Глубина папок до 16, путь до 1023 байт.

**ABI 2** оставлен по указанию владельца без обратной совместимости.
Прямой C++ API Lacon и callbacks работают на M0 (Thumb-1, soft-float).
Экспортируются все 12 собранных типов виджетов. Ядро и app связаны SHA1
build-id и CRC карты памяти; старые M4 apps отклоняются до записи в RAM.
Loader проверяет два прохода CRC и readback, app использует PSP 8 KiB;
GuiScope освобождает дерево до уничтожения контекстов callbacks.
Это привилегированный код без изоляции; аппаратный fault фатален.

AHB0: ядро M0, heap 16 KiB, MSP 8 KiB. AHB1: app code/data (16 KiB).
ETB: младшие 8 KiB для app (hello PSP), старшие 8 KiB для mailbox и M4.
SRAM0 содержит только временную процедуру смены часов (220 B), SRAM1 —
временный boot stack; оба банка предназначены для будущего DSP.
Точные адреса/секции — в BRINGUP.md; карта прежнего M4 app больше не действует.

## Программные проверки

```sh
cmake -S tools/host-tests -B build/host -DCMAKE_BUILD_TYPE=Debug
cmake --build build/host -j4
ctest --test-dir build/host --output-on-failure
python3 tools/test_combine_cores.py
python3 tools/test_dfu.py
python3 tools/test_xip.py
```

18 host-тестов проходят. ARM-сборка проверяет ISA/ABI ELF, размещение
банков, 48-байтный MSP frame при вызове M0 app, отсутствие обращений
к Flash внутри процедуры переключения часов, оба набора векторов,
582 импорта ядра и отказ при неверном build-id. Это не аппаратный тест.

План DMR — [TODO_DMR.md](TODO_DMR.md). Следующий минимальный шаг —
добавить реальный M4 payload
и его start/stop lifecycle. Общая лицензия проекта не выбрана;
происхождение заимствований и notices — в BRINGUP.md и исходниках.
