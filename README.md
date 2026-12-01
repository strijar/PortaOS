# PortaOS

**Small core. Endless applications.**

Минимальная C++ платформа для HackRF One pre-r6 + PortaPack H4M, LPC4320.
Текущая итерация по указанию владельца: **GUI/SD/приложения на M0,
M4 — DSP, оба ядра 200 MHz**. Первый DMR app декодирует фиксированные
AMBE frames на M4, GUI/Exit работает на M0. Владелец подтвердил PCM OK,
Exit 42, повторный DMR и hello; загрузка после ускорения занимает 2 секунды.
В текущей сборке M4 DSP запускается после первой отрисовки окна;
ожидание WFE заменено на WFI через IRQ1. Владелец подтвердил исправленный
Exit и повторный запуск: зависаний нет.
Предыдущие M4/96 MHz LCD, входы, SD/FAT и hello подтверждены владельцем;
история сохранена в [BRINGUP.md](BRINGUP.md) и [TODO.md](TODO.md).

M4 проверяет AHB RAM, настраивает Si5351 CLK7 → GP_CLKIN 40 MHz,
PLL1 → 100 → 200 MHz и SPIFI 100 MHz из SRAM, затем запускает M0.
M0 исполняет Lacon, LCD/input, SD/FAT, браузер и hello.
M4 выполняет загружаемый decoder/FEC и поддерживает Start/Stop/park.
Аудиотракт подтверждён владельцем: слышны опорный тон и короткий PCM-фрагмент.
Текущая сборка воспроизводит непрерывный AMBE-образец 178 кадров / 3,56 s:
три DMA-буфера по 60 ms, декодирование во время вывода, тишина при underrun.
Владелец подтвердил звук без прерываний, правильный темп и повторный запуск.
Exit во время речи возвращает `42` без зависания; исправление подтверждено
владельцем на устройстве. Эталонный WAV —
`build/dmr_oracle/speech-playback.wav`.
RF-приём пока не реализован. RF TX не включается.
SPI Flash, CPLD и SD автоматически не записываются.

**Проверено владельцем:** изображение, кнопки/энкодер, hello с `M4 link OK`,
код выхода 42 и повторный запуск. I2C START и RITIMER input исправлены.
[История исправлений](BRINGUP.md#изображение-работает-исправление-ввода-m0-через-ritimer).

## Сборка и проверка DMR

```sh
export PATH=$HOME/toolchain/xpack-arm-none-eabi-gcc-15.2.1-1.1/bin:$PATH
cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=cmake/arm-none-eabi.cmake \
  -DCMAKE_C_FLAGS= -DCMAKE_CXX_FLAGS= -DCMAKE_ASM_FLAGS= \
  -DPORTAOS_MEMORY_DIAGNOSTICS=OFF
cmake --build build -j4
```

Пустые общие flags удаляют прежние M4 hard-float настройки из CMake cache;
ISA теперь задаётся отдельно каждому target. Собираются согласованные файлы:

- `build/portaos.bin` — **132920 B**, единый образ для SPI Flash.
- `build/apps/hello.app` — **1524 B**, скопировать на SD взамен старого hello.
- `build/portaos.elf` — M0, **192256 B**; `build/portaos_m4.elf` — M4, **17100 B**.
- `build/apps/dmr_voice.app` — **87932 B**, скопировать на SD.
- `*.raw.bin` — внутренние части, отдельно на устройство не загружать.

При работающей проверенной HackRF USB firmware в RAM владелец выполняет:

```sh
hackrf_spiflash -i -w build/portaos.bin
```

Порядок входа через ROM DFU и восстановления — [BRINGUP.md](BRINGUP.md#проверка-m0--200-mhz).
XIP BIN не является DFU RAM-образом.

Ожидается заголовок `SD M0 @200 MHz`. Открыть `dmr_voice.app`: `IQ + speech PCM OK`,
название кодека / 24 kHz и `Playback complete`. Должен прозвучать короткий
тон 1 кГц, затем непрерывный речевой образец длительностью 3,56 s. Volume 0 — mute, Replay повторяет тест.
Exit → `APP returned 42`, затем повторный запуск DMR.
Открыть новый `hello.app`:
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
Экспортируются все 12 собранных типов виджетов. Контейнер v2 содержит optional M4 segments. Ядро и app связаны SHA1
build-id обоих ядер и CRC карты памяти; старые M4 apps отклоняются до записи в RAM.
Временно `PORTAOS_APP_VERIFY=OFF`: загрузка одним проходом без CRC payload
и readback RAM; заголовок/границы/build-id проверяются. `ON` возвращает полную
двухпроходную проверку. App использует PSP 8 KiB;
GuiScope освобождает дерево до уничтожения контекстов callbacks.
Это привилегированный код без изоляции; аппаратный fault фатален.

AHB0: ядро M0, heap 16 KiB, MSP 8 KiB. AHB1: app code/data (16 KiB).
ETB: младшие 8 KiB для app (hello PSP), старшие 8 KiB для mailbox и M4.
SRAM0 после временной процедуры смены часов (220 B) занимает M4 payload
(84648 B); SRAM1 — data 520 B и BSS 24816 B (RX state, decoder, audio), PSP 8192 B.
Точные адреса/секции — в BRINGUP.md; карта прежнего M4 app больше не действует.

## Программные проверки

```sh
cmake -S tools/host-tests -B build/host -DCMAKE_BUILD_TYPE=Debug
cmake --build build/host -j4
ctest --test-dir build/host --output-on-failure
python3.11 tools/test_combine_cores.py
python3.11 tools/test_dfu.py
python3.11 tools/test_xip.py
```

20 host-тестов проходят. `python3.11 tools/test_dmr_decoder.py` проверяет
PCM против исходного Mayhem под Cortex-M4 QEMU, reset, Stop и PSP bridge. ARM-сборка проверяет ISA/ABI ELF, размещение
банков, 48-байтный MSP frame при вызове M0 app, отсутствие обращений
к Flash внутри процедуры переключения часов, оба набора векторов,
582 импорта ядра и отказ при неверном build-id. Это не аппаратный тест.

План DMR — [TODO_DMR.md](TODO_DMR.md). Следующий минимальный шаг —
подключить непрерывный RX→audio поток; объединённый self-test app уже подтверждён владельцем.
[Происхождение декодера](apps/dmr_voice/SOURCES.md),
[формат и lifecycle](apps/dmr_voice/CONTAINER.md). Общая лицензия проекта не выбрана;
происхождение заимствований и notices — в BRINGUP.md и исходниках.

### Проверка первого участка PHY

`python3.11 tools/test_dmr_phy.py` проверяет перенос PHY на двух реальных
IQ-фрагментах: сравнение bursts с Mayhem, reset/разрывы/тишина на host,
повторная обработка под Cortex-M4 QEMU. Нужны соседние Mayhem и
`../DMR/libdmr-wip` с fixtures, host C compiler, liquid-dsp и ARM toolchain.
Входной frontend 2 MHz используется только для подготовки IQ 19,2 kHz.
`python3.11 tools/test_dmr_frontend.py` дополнительно проверяет три ступени
2,4576 MHz → 19,2 kHz против исходного Mayhem под M4 QEMU и сохраняет оба
bursts на пересчитанных реальных IQ. Для подготовки IQ нужны NumPy/SciPy.
`python3.11 tools/test_dmr_call.py` проверяет Full/embedded LC и состояние
вызова на host/M4: CC/ID, slot, ошибки, reset/таймаут и EMB privacy.
Компоненты теперь включены в `.app`: перед непрерывной речью проверяются
frontend и короткий IQ16 → PCM. Полные IQ8-записи проходят тот же Pipeline
под QEMU (`python3.11 tools/test_dmr_decoder.py`, включая PHY/frontend/LC тесты).
В текущей итерации изменён resident audio service: обновить **firmware и оба
приложения** (`hello.app`, `dmr_voice.app`). Размер BIN прежний, содержимое новое.
После тона — IQ-проверка и тихий DMA/flush self-test, затем прежняя речь и
`IQ + speech PCM OK`. Ошибка flush показывается как `Audio flush test failed`.
Короткий IQ PCM проверяется по checksum и не воспроизводится. Новая
resident/flush сборка подтверждена владельцем: «работает без изменений». RF RX ещё нет. Детали — [BRINGUP.md](BRINGUP.md#dmr-phy-на-реальных-iq-фрагментах).
