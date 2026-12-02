# PortaOS — сборка и проверка H4M

## Аппаратное подтверждение M0 hello

Владелец сообщил: «работает, стартует M4 link ok, код выхода 42.
Повторно запускается». Это подтверждает восстановление ввода после перехода
на RITIMER, запуск M0 hello, ответ отдельного M4, возврат и повторный запуск.
Ранее подтверждено появление изображения после исправления I2C START.
Точное число повторов и отдельный Rescan не сообщены; дополнительных
замеров не запрашиваем. DSP/DMR ещё не реализованы.

Зафиксирована последняя собранная пара: BIN 130208 B, ELF M0/M4
186440/11732 B, hello.app 1512 B. Карта, команды и reference — ниже.
В этой итерации обновлены только README.md, TODO.md, TODO_DMR.md и BRINGUP.md;
код, Lacon и проверенные бинарники не менялись, сборка/прошивка не запускались.
Временная LED-диагностика пока присутствует и выключает индикаторы после
первого refresh; её удаление включено в следующую кодовую итерацию.
Следующий шаг — загрузка реального M4 payload и start/stop для DMR.


## Изображение работает; исправление ввода M0 через RITIMER

Владелец подтвердил появление изображения после исправления I2C START;
диагностические LEDs погасли. Кнопки и энкодер не реагировали.
Показ изображения означает прохождение boot/clock checks, M0 CPUID/ping,
инициализации LCD и первого refresh. Работа SD и hello этим ещё не подтверждена.

Причина отсутствия периодического опроса найдена в исходниках: LPC43xx M0
не имеет SysTick, а input.cpp продолжал настраивать регистры SysTick M4.
Исправлено: RITIMER на 1 kHz, shared CCU branch core clock 200 MHz,
IRQ11 M0 (вектор 0x6c), очистка RITINT в обработчике. TIMER0 остаётся
свободным счётчиком времени. Частоты ядер и алгоритм Decoder не менялись.

Reference:
[Mayhem M0 hal_lld.c](../portapack-mayhem.strijar/firmware/chibios-portapack/os/hal/platforms/LPC43xx_M0/hal_lld.c)
прямо указывает отсутствие SysTick и использует RIT;
[M0 IRQ map](../portapack-mayhem.strijar/firmware/chibios-portapack/os/hal/platforms/LPC43xx_M0/lpc43xx_m0.h),
[CCU](../hackrf/firmware/libopencm3/include/libopencm3/lpc43xx/ccu.h),
[RIT registers](../hackrf/firmware/libopencm3/include/libopencm3/lpc43xx/ritimer.h).
Apache-2.0 notice адаптированного RIT setup сохранён в input.cpp.

Изменены `boards/h4m/input.cpp`, `platform/lpc4320/startup_m0.S`,
`tools/check_dual_core.py`, README/TODO/BRINGUP/TODO_DMR. Lacon не менялся.
C++ отформатирован по semantic-c-cpp-spacing. В check_dual_core добавлена
проверка настоящего IRQ11 handler и отсутствия input handler в SysTick slot.
На старом ELF проверка падала: `M0 input requires RITIMER; LPC43xx M0 has no SysTick`.
После исправления ARM-сборка/векторы/PSP/импорты и host controls test проходят.
Это не эмуляция аппаратных прерываний; подтверждение кнопок ожидается.

Новый BIN **130208 B**, ELF M0/M4 **186440/11732 B**, hello.app **1512 B**.
M0 Flash vectors/text/build-id/exidx/init/data-load:
192/113492/36/8/4/88 B (+4 B alignment). M4 без изменений:
320/2128/8/220 B vectors/text/exidx/ramfunc-load.
RAM прежняя: AHB0 data/bss/heap/MSP 88/4128/16384/8192 B,
ETB M4 bss/MSP 24/4096 B, mailbox 256 B; SRAM0 transition 220 B,
SRAM1 временный boot stack 1024 B. Карта apps/ABI 2 прежняя.

Сборка: `cmake --build build -j4`. Через прежнюю проверенную HackRF USB firmware
в RAM вручную выполнить `hackrf_spiflash -i -w build/portaos.bin`.
DFU-команда для USB firmware приведена ниже; PortaOS BIN не является DFU-файлом.
Автоматической записи не было. Заменить `build/apps/hello.app` на SD:
адреса экспорта ядра изменились. Следующий шаг — подтвердить кнопки/энкодер,
Rescan, hello Slider и Exit 42. Диагностические LEDs пока сохранены на случай
другой ошибки; новых измерений не добавлено.


## Исправление порядка обычного START I2C

Получен аппаратный код: USB/TX постоянно горят, RX по две вспышки.
Это unexpected I2C STAT; RAM/startup/ROM clock checks уже пройдены.
Само значение STAT пока не снято, поэтому ошибка ACK и другие статусы
не различены на устройстве.

В исходниках обнаружена гонка: при обычном START записывались STA, затем
SIC. Если периферия уже завершила START, поздняя очистка SI пропускала
состояние 0x08. Исправлен порядок обычного START: SIC → STA.
Для repeated START сохранён STA → SIC, чтобы не продолжать прежнюю передачу.
Это согласуется с локальными
[Mayhem i2c_lld.c](../portapack-mayhem.strijar/firmware/chibios-portapack/os/hal/platforms/LPC43xx/i2c_lld.c)
и [libopencm3 i2c.c](../hackrf/firmware/libopencm3/lib/lpc43xx/i2c.c).
Целые драйверы не импортировались; добавлен небольшой общий для MMIO/теста
helper порядка записей, без HAL или runtime overhead.

Регрессия исполняет этот же helper с моделью периферии: обычный/repeated
START при быстром и отложенном завершении. Команда до исправления:
`c++ -std=c++17 -I . tools/test_i2c_start.cpp -o /tmp/portaos-test-i2c-start`
и `/tmp/portaos-test-i2c-start` завершалась assertion на ожидаемом STAT.
После исправления проходит. Это воспроизведение гонки, не эмуляция всей
платы и не доказательство причины конкретного аппаратного STAT.
Все 18 host-тестов и проверки ARM/ELF/PSP/импортов прошли.

Изменены `platform/lpc4320/boot_m4.cpp`, новый `i2c_start.hpp`,
`tools/test_i2c_start.cpp`, `tools/host-tests/CMakeLists.txt`, README/TODO/BRINGUP.
C++: clang-format с конфигурацией semantic-c-cpp-spacing, затем semantic pass.
Новые размеры совпали с предыдущими: BIN 130088 B, ELF M0/M4 186436/11732 B,
hello.app 1512 B. Секции банков без изменений: M4 vectors/text/exidx/ramfunc
320/2128/8/220 B, ETB bss/MSP 24/4096 B; M0 Flash text 113376 B,
AHB0 data/bss/heap/MSP 88/4128/16384/8192 B. Остальная карта приведена ниже.

Сборка: `cmake --build build -j4`. Путь DFU → проверенная HackRF USB firmware
и ручная запись `hackrf_spiflash -i -w build/portaos.bin` прежние.
Автоматической загрузки не было. Следующий шаг — проверить экран/LED на
новом BIN; диагностические вспышки пока сохранены. Частоты/память/ядра
не менялись, исправление чёрного экрана на устройстве пока не подтверждено.


## Уточнение LED: USB горит, RX тусклый, TX выключен

Владелец уточнил: USB загорается сразу и непрерывно, RX в полнакала,
TX не горит. Это совместимо с кодом 3 (Si5351/I2C), а не доказательством
остановки в RAM probe. Различие яркости не использовано как признак reset.
Причина ещё не подтверждена; последовательность clock/core boot не меняли.

В текущем BIN ошибки выдаются повторяющимися группами вспышек RX.
USB горит постоянно. **Если TX также постоянно горит**, это уточнённый I2C код:

| Вспышек RX между длинными паузами | Ошибка |
|---|---|
| 1 | timeout SI или STOP I2C |
| 2 | неожиданный статус I2C, включая отсутствие ACK |
| 3 | прочитанное значение регистра Si5351 отличается от записанного |
| 4 | SYS_INIT Si5351 не завершился |
| 5 | PLLA Si5351 не захватила частоту |

Если TX выключен, коды общего boot: 1 — RAM probe вернул false,
2 — ROM clocks, 3 — прочая ошибка clock_source, 4 — PLL/SPIFI,
6 — M0 platform/ping, 7 — M0 LCD/GUI/runtime stop, 8 — исключение M4,
9 — исключение M0. Ожидания вспышек не используют DWT/SysTick/TIMER0.
Если вспышек нет — сообщить постоянное состояние всех трёх индикаторов.

Следующий минимальный шаг — ручная запись и число вспышек RX вместе
с состоянием TX. Команды сборки/DFU прежние (ниже); автоматически не загружали.
Сборка и проверки ELF/векторов/PSP/импортов прошли; исправление на устройстве
не заявлено. Диагностический код помечен DEBUG-boot-stage и пока сохранён
до получения аппаратного признака.

Изменены boot_trace.cpp/.hpp, startup.S, startup_m0.S, boot_m4.cpp,
platform_m0.cpp, README.md, TODO.md, BRINGUP.md. Pinout и active-high
повторно сверены с локальными Mayhem common/gpio.hpp и HackRF
firmware/common/hackrf_core.h (ссылки ниже). Lacon не менялся.
BIN 130088 B; ELF M0/M4 186436/11732 B; hello.app 1512 B.
Flash M0: vectors/text/build-id/exidx/init/data-load =
192/113376/36/8/4/88 B; M4: vectors/text/exidx/ramfunc-load =
320/2128/8/220 B. RAM и резервы банков без изменений: AHB0
88/4128/16384/8192 B data/bss/heap/MSP, ETB M4 bss/MSP 24/4096 B,
mailbox 256 B; SRAM0 ramfunc 220 B, SRAM1 boot stack 1024 B.


## Диагностика чёрного экрана после переноса на M0

Владелец сообщил чёрный экран на первой двухъядерной сборке. Причина пока
не установлена, успешные host/ELF проверки не воспроизводят этот симптом.
Отладчика нет, только DFU. USB-проверка показала устройство в ROM DFU.
Подготовлена временная индикация `DEBUG-boot-stage`; настройки частот и
порядок запуска сохранены. Это диагностический образ, не подтверждённое исправление.

Сборка: `cmake --build build -j4`. Ручная загрузка через проверенную USB firmware:

```sh
dfu-util --device 1fc9:000c --alt 0 --download /path/to/known-good-hackrf-one.dfu
hackrf_spiflash -i -w build/portaos.bin
```

После штатного reset (без удержания DFU) сообщить, какие USB/RX/TX светятся
постоянно. Смотреть именно три индикатора HackRF, не индикаторы питания.

| Горят | Последний достигнутый этап |
|---|---|
| USB | вход M4; RAM probe/startup ещё не завершён |
| RX | M4 runtime; проверка ROM clock tree |
| USB + RX | настройка Si5351 через I2C |
| TX | переход PLL/SPIFI из SRAM |
| USB + TX | 200 MHz настроены; TIMER0/mailbox/запуск M0 |
| RX + TX | M0 вошёл в reset handler; runtime/platform/ping ещё не завершены |
| USB + RX + TX | M0 platform/ping прошли; LCD/GUI ещё не выведены |
| Все погасли | первый refresh и включение backlight завершены, либо до трассы не дошли; нужен также факт изображения/краткого включения LEDs |

TX LED — диагностический бит, RF TX не включается. Длительности не измеряем.
Следующий шаг — получить этот аппаратный признак, затем проверять причину
только в найденном участке. Метки удалить после локализации и исправления.
Если изображение появится, заменить также `build/apps/hello.app` на SD:
адреса экспорта ядра изменились из-за диагностики.

Изменены `CMakeLists.txt`, `platform/lpc4320/{boot_trace.cpp,boot_trace.hpp,
startup.S,startup_m0.S,boot_m4.cpp}`, `system/{main.cpp,sd_browser.cpp}`,
README.md, TODO.md, BRINGUP.md. Lacon/Mayhem не менялись.
Пины/active-high для pre-r6 проверены по
[Mayhem gpio.hpp](../portapack-mayhem.strijar/firmware/common/gpio.hpp),
[board.cpp](../portapack-mayhem.strijar/firmware/chibios-portapack/boards/PORTAPACK_APPLICATION/board.cpp)
и [GPIO MMIO](../hackrf/firmware/libopencm3/include/libopencm3/lpc43xx/gpio.h).
C++ оформлен по semantic-c-cpp-spacing (clang-format 17 + semantic pass).

Диагностические ELF M0/M4: 186368/11684 B, общий BIN 129984 B,
M4 raw BIN 2580 B, hello.app 1512 B. M0 Flash: vectors 192, text 113272,
build-id 36, exidx 8, init 4, data load 88; M4: vectors 320, text 2032,
exidx 8, SRAM load 220. RAM не выросла: AHB0 data/bss/heap/MSP
88/4128/16384/8192 B; ETB M4 bss/MSP 24/4096 B, mailbox резерв 256 B;
SRAM0 transition 220 B, SRAM1 boot stack 1024 B. Карта apps прежняя.
Сборка, ELF/векторы/PSP/582 imports проходят. Дизассемблером проверено,
что ранняя LED-функция не использует FPU, initialized RAM или runtime.
Аппаратная проверка диагностического образа ожидается.


## Проверка M0 / 200 MHz

Новая схема реализована по прямому указанию владельца, разрешившему запуск
M0 и разделение GUI/DSP. Номер ABI оставлен 2 без совместимости.
**Аппаратная проверка ожидается.** Ниже этого раздела сохранена история
M4/96 MHz; её CMake-переключатели, размеры и карты не описывают новую сборку.

```sh
export PATH=$HOME/toolchain/xpack-arm-none-eabi-gcc-15.2.1-1.1/bin:$PATH
cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=cmake/arm-none-eabi.cmake \
  -DCMAKE_C_FLAGS= -DCMAKE_CXX_FLAGS= -DCMAKE_ASM_FLAGS= \
  -DPORTAOS_MEMORY_DIAGNOSTICS=OFF
cmake --build build -j4
```

Копировать `build/apps/hello.app` (1512 B) на SD. Затем, если PortaOS уже
работает из Flash, войти кнопками DFU/reset в ROM DFU и загрузить ранее
проверенную HackRF USB firmware в RAM:

```sh
dfu-util --device 1fc9:000c --alt 0 --download /path/to/known-good-hackrf-one.dfu
hackrf_spiflash -i -w build/portaos.bin
```

`-i` обходит известную проверку target compatibility установленного утилита;
именно эту команду ранее подтвердил владелец. После записи перезапустить
устройство штатно. `portaos.bin` нельзя подавать в dfu-util; новый собственный
RAM/DFU-образ на этом этапе не собирается. Автоматической прошивки не было.

Проверка без серии замеров: `SD M0 @200 MHz` → новый hello →
`Hello M0 / 200 MHz`, `M4 link OK` → Slider → Exit → `APP returned 42` →
Rescan → повторный hello. Заголовок браузера появляется после проверки
CPUID M0, частотных регистров, TIMER0 и ping M4; hello повторяет CPU/ping.

### Размещение и размеры

| Область | Размещение и секции, байт |
|---|---|
| Flash `14000000..14004000` | M4 vectors 320, text 1840, exidx 8, RAM load 220; BIN 2388 |
| Flash с `14004000` | M0 vectors 192, text 113100, build-id 36, exidx 8, init 4, data load 88; BIN 113432 |
| SRAM0 `10000000` | M4 clock transition 220; после boot не вызывается |
| SRAM1 `10089c00..1008a000` | временный boot MSP, 1024; после проверки AHB не используется |
| AHB0 `20000000..20008000` | M0 data 88, bss 4128, heap 16384, MSP 8192; зазор 3976 |
| AHB1 `20008000..2000c000` | M0 app: hello code 1428; data/bss 4/12 с `2000b000` |
| ETB `2000c000..2000e000` | hello PSP 8192 |
| ETB `2000e000..2000e100` | резерв mailbox 256, структура 28 |
| ETB `2000e100..20010000` | M4 bss 24, MSP 4096 с `2000f000`; остальное резерв |

Общий BIN 129816 B, включая padding boot-резерва до 16 KiB.
ELF M0/M4: 186288/11588 B; ELF hello 41904 B; hello.app 1512 B.
Номинальные частоты: оба ядра 200 MHz, SPIFI 100 MHz, APB1/I2C source
IRC 12 MHz, I2C 100 kHz; SD сохраняет собственный IRC-профиль 400 kHz.
TIMER0 свободно считает ticks core clock вместо недоступного на M0 DWT.
Режимы LCD/input пересчитаны на 200 MHz; полный framebuffer не добавлен.

### Проверки и ограничения

Пройдены 17 host-тестов, тест сборки двух BIN, прежние DFU/XIP тесты,
проверки Thumb-1 soft-float M0 / v7E-M M4, секций, PSP bridge,
импортов и неверного build-id. Linker ASSERT ограничивает Flash и банки.
Переключение PLL/SPIFI и literal pool находятся в SRAM, вызовов Flash нет.
Только M4 выполняет ранний destructive RAM probe до запуска M0.
M4 ждёт IRQ1 от M0 TXEV с PRIMASK; запрос и ответ имеют sequence и barriers,
таймаут на M0 — 10 ms. M4 не вызывает GUI и не хранит указателей app.

Нет DSP payload/start/stop, аудио, RF RX/TX, универсального IPC или RTOS.
Hello использует только ping; не выдаём этот этап за готовую DMR платформу.
GUI пока целиком XIP; прежние замеры скорости M4 к M0 не относятся.
Ошибка раннего boot пока даёт остановку без LCD: M4 `portaos_status`
`e201` — ROM clock mismatch, `e202` — Si5351/I2C, `e203` — PLL/SPIFI;
M0 `e001` — platform/handshake. Регистровые проверки не заменяют проверки
питания/частот/устойчивости на реальном pre-r6; r9/PRALINE не поддержаны.

### Изменённые исходники и reference

- Сборка: `CMakeLists.txt`, `cmake/arm-none-eabi.cmake`; упаковка и проверки
  `tools/combine_cores.py`, `check_dual_core.py`, `check_app_call.py`,
  `test_combine_cores.py`.
- M0: `platform/lpc4320/startup_m0.S`, `app_call_m0.S`, `platform_m0.cpp`,
  `m0.ld`, `platform.hpp`; M4: `boot_m4.cpp`, `clock_200.cpp`, `m4.ld`;
  общий `core_link.hpp`. Прежний startup.S используется только M4.
- GUI/input: `system/main.cpp`, `sd_browser.cpp`, `sd_browser_view.hpp`,
  `app_abi.hpp`, `boards/h4m/input.cpp`, `lcd.cpp`.
- App: `storage/app_image.cpp`, `apps/hello/main.cpp`, `build.py`, `app.ld.in`,
  `tools/app_pack.py`, `check_app_exports.py`, `test_app.py`,
  `test_app_reader.cpp`, `test_app_load.cpp`, `test_app_load.py`.
- Документы: README.md, TODO.md, TODO_DMR.md, BRINGUP.md.
  Изменения runtime.cpp/test_memory.cpp/test_sd_browser.cpp относятся к предыдущей
  диагностике памяти и сохранены. Lacon и Mayhem не менялись, коммитов нет.

Аппаратные решения проверены по локальным Mayhem `fd78b3b`:
[clock profile](../portapack-mayhem.strijar/firmware/application/portapack.cpp),
[Si5351](../portapack-mayhem.strijar/firmware/application/clock_manager.cpp),
[register fields](../portapack-mayhem.strijar/firmware/application/hw/si5351.hpp),
[board/remap/SPIFI/pins](../portapack-mayhem.strijar/firmware/chibios-portapack/boards/PORTAPACK_APPLICATION/board.cpp),
[TXEV](../portapack-mayhem.strijar/firmware/common/lpc43xx_cpp.hpp),
[GPIO mapping](../portapack-mayhem.strijar/firmware/common/gpio.hpp),
[CCU](../hackrf/firmware/libopencm3/include/libopencm3/lpc43xx/ccu.h),
[CGU](../hackrf/firmware/libopencm3/include/libopencm3/lpc43xx/cgu.h),
[I2C](../hackrf/firmware/libopencm3/include/libopencm3/lpc43xx/i2c.h),
[TIMER](../hackrf/firmware/libopencm3/include/libopencm3/lpc43xx/timer.h).
Notices GPL/Apache сохранены в новых исходниках. Для форматирования использован
semantic-c-cpp-spacing: clang-format 17 с конфигурацией skill (18 отсутствует),
затем semantic blank-line pass.

## История предыдущей платформы M4 / 96 MHz


Актуально на 1 декабря 2026. Lacon закреплён gitlink на **2aea2b8**;
незакоммиченных изменений библиотеки нет. M0/M1/M2 RAM завершены, текущий этап — M3 (SD/FAT read-only).
Владелец подтвердил изображение двух статичных тестов M1, работу входов и
аппаратные результаты оптимизаций ниже. Последующие пересборки статичных
образов проверены программно; отдельного нового аппаратного прогона для них нет.

Цель: H4M на раннем HackRF One pre-r6 (PCB 13 February 2014), LPC4320.
Существующая исправная конфигурация CPLD — предусловие. M0 core не запускается,
RF TX не включается, VAA выключено. SPI Flash автоматически не программируется; XIP записывает владелец.
CPLD проект не программирует.
Образы не предназначены для HackRF r9 или PRALINE. Тип TN/IPS и точная ревизия
панели/CPLD отдельно не подтверждены.

## Текущая сборка и запись: M3 AHB data

Единственный образ — **build/portaos.bin**, 102456 B: SD-браузер с диагностикой памяти M3
с горячим кодом в SRAM0 и данными/heap/стеком в AHB0.
Выходные имена: portaos.elf, portaos.bin, portaos.map и portaos.ld.
Внутренний CMake target portaos_sd_xip сохранён; аппаратная логика не менялась.
AHB_DATA=ON. Владелец подтвердил SD-браузер в этой раскладке и повторное
создание браузера через Rescan. Новые build-каталоги не создаём.

```sh
export PATH=$HOME/toolchain/xpack-arm-none-eabi-gcc-15.2.1-1.1/bin:$PATH
cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=cmake/arm-none-eabi.cmake -DPORTAOS_SD_BROWSER=ON -DPORTAOS_MEMORY_DIAGNOSTICS=ON -DPORTAOS_XIP_CACHE_DIAGNOSTICS=OFF -DPORTAOS_XIP_AHB_DATA=ON
cmake --build build -j4
# Войти в ROM DFU и временно запустить проверенный HackRF USB firmware:
dfu-util --device 1fc9:000c --alt 0 --download /path/to/known-good-hackrf-one.dfu
# Без промежуточного reset; исходный backup должен быть сохранён:
# Для целевого pre-r6 HackRF One: -i пропускает проверку HackRF firmware compatibility.
hackrf_spiflash -i -w build/portaos.bin
portaos_image_bytes=$(wc -c < build/portaos.bin)
portaos_read_bytes=$(( (portaos_image_bytes + 255) / 256 * 256 ))
hackrf_spiflash -a 0 -l "$portaos_read_bytes" -r portaos-readback.bin &&
    cmp -n "$portaos_image_bytes" build/portaos.bin portaos-readback.bin
```

После успешного сравнения — reset. Запись Flash стирает её целиком;
backup нужен заранее. Агент Flash не записывает. До первой записи backup
сохраняется тем же RAM USB firmware:

```sh
test -e hackrf-before-portaos.bin || hackrf_spiflash -a 0 -l 1048576 -r hackrf-before-portaos.bin
```

Восстановление через ROM DFU → HackRF USB firmware в RAM:

```sh
hackrf_spiflash -w hackrf-before-portaos.bin
hackrf_spiflash -a 0 -l 1048576 -r hackrf-restored-readback.bin &&
    cmp hackrf-before-portaos.bin hackrf-restored-readback.bin
```

## Измерение памяти M3 ABI 3

В текущем build/ включён `PORTAOS_MEMORY_DIAGNOSTICS=ON`. Вместе с ядром
пересобран `build/apps/hello.app` (1392 B); его нужно заменить на SD:
приложение от другой сборки будет отклонено. Flash загружает владелец
по командам выше. XIP BIN нельзя подавать непосредственно в ROM DFU.

Сценарий аппаратной проверки:

1. После reset открыть несколько папок, прокрутить список и выполнить Rescan.
2. Запустить hello.app, менять Slider Up/Down, переключать фокус энкодером,
   затем выбрать Exit. Ожидается `APP returned 42` и три строки памяти.
3. Записать Heap peak, MSP used и PSP used/reserve. Повторить запуск/выход
   и Rescan несколько раз, сообщить показания и сценарий нагрузки.

Heap peak — наибольшая граница `_sbrk` с момента reset, включая браузер,
приложение и вывод диагностики; это общий heap ядра, а не живые аллокации
или отдельный heap приложения. После free значение не обязано уменьшаться.
MSP used — наибольшая обнаруженная затёртая область рабочего стека ядра
с startup, включая IRQ и 144 B сохранения контекста при вызове приложения.
Временный boot stack SRAM1 в это значение не входит.
PSP — затёртая область стека последнего нормально вернувшегося приложения
и полный резерв из проверенного заголовка (для hello 8192 B).
Перед каждым запуском весь разрешённый PSP заполняется 0xa5a5a5a5,
после возврата измеряется с MSP; сегменты образа не пересекаются со стеком.

Watermark оценивает записанную область, а не доказывает максимальную глубину:
незаписанные frame slots, совпавшие с шаблоном данные и lazy FP frames могут
занизить оценку. Это не защита от переполнения. При сбое/невозврате приложения
PSP на экране не появится. Резервы 16 KiB heap, 8 KiB MSP и 8 KiB PSP hello
не уменьшены. Один замер не устанавливает максимумы для всех сценариев.

Строки выводятся в существующих виджетах браузера после возврата; одинаковый
текст повторно не выделяется и не перерисовывается. Heap/MSP продолжают
обновляться до следующего запроса браузера; PSP относится к последнему запуску.
Rescan убирает результат. Lacon и ABI не изменены.

Программно проверены MEMORY_DIAGNOSTICS ON/OFF, 17 host-тестов,
3 DFU и 3 XIP теста, ELF/startup/linker, bridge и 582 импорта hello.
В memory-тест добавлены пустой, частично/полностью затёртый и повторно
заполненный PSP; в GUI — строки результата и отсутствие повторной аллокации.
Владелец подтвердил первый аппаратный замер: **Heap peak 7408 B,
MSP used 3612 B, PSP 2824/8192 B**. Сценарий и число повторений
не уточнены. До резервов остаётся соответственно 8976, 4580 и 5368 B;
это арифметическая разница, не гарантированный запас для любой нагрузки.
После предложенных повторных циклов hello/Slider/Exit/Rescan владелец
подтвердил, что все три показания остались прежними. Точное число циклов
не сообщено. Это подтверждает стабильность показаний в выполненной проверке;
неизменный `_sbrk` peak сам по себе не доказывает отсутствие утечек.
Следующий шаг — оценить резервы с учётом этих результатов; пока они прежние.

У установленного hackrf_spiflash проверка совместимости отвергла образ:
`Checking target device compatibility / Compatibility test failed.`
После добавления поддерживаемого `-i` владелец сообщил об успехе.
Команда выше уточнена для целевого pre-r6; успешный readback отдельно
не подтверждён. Проверка -i не заменяет проверку выбранного устройства.

Диагностический ELF/BIN: **182384 / 102456 B**; hello ELF/.app: **37572 / 1392 B**.
Flash: vectors/text/build-id/exidx/init = 320/92572/36/8/4 B и 4 B padding;
SRAM0 ramfunc = 9416 B (также хранится во Flash); AHB0 data/bss/heap/stack =
96/4184/16384/8192 B, всего 28856 B, промежуток heap–stack 3912 B.
SRAM1 после startup, AHB1 и ETB остаются для приложения.
Обычная сборка OFF: ELF/BIN 181684/101984 B; её прежние резервы сохранены.
Вернуть OFF можно теми же командами сборки с `-DPORTAOS_MEMORY_DIAGNOSTICS=OFF`;
при этом также заменить hello.app.

Локальные reference и проверенные границы:

- [Mayhem ChibiOS ARMCMx](../portapack-mayhem.strijar/firmware/chibios/os/ports/GCC/ARMCMx/chcore_v7m.c): PSP и FP context.
- [Startup](platform/lpc4320/startup.S): заполнение MSP после проверки AHB.
- [Linker](platform/lpc4320/xip.ld): банки, рабочий/boot stack и ASSERT.
- [App bridge](platform/lpc4320/app_call.S): сохранение контекста и возврат на MSP.
- [Validator](storage/app_image.cpp): выравнивание, диапазон и непересечение PSP.
- [Lacon Object](lacon/src/core/object.cpp) и [Label](lacon/src/widgets/label.cpp):
  удаление дерева и копирование текста в общем heap.

## Прямой C++ API приложения: hello.app, ABI 3

Владелец подтвердил GUI предыдущего ABI 2 («проверил — работает»).
Текущая версия передаёт настоящие объекты Lacon; владелец подтвердил её работу
на устройстве («Отлично — работает»).
Прежние проверки entry/return, Rescan и повторных запусков ABI 1 также подтверждены.

Одна команда собирает **ядро и соответствующее приложение**:

```sh
export PATH=$HOME/toolchain/xpack-arm-none-eabi-gcc-15.2.1-1.1/bin:$PATH
cmake --build build -j4
# Полный набор host-тестов запускается отдельно:
cmake --build build/host -j4
ctest --test-dir build/host --output-on-failure
```

Цель apps включена в обычную сборку; она собирает host validator и hello против
только что полученного kernel ELF. Отдельная пересборка приложения возможна через
`python3 apps/hello/build.py`. Рабочий каталог один — build/.
Записать **build/portaos.bin (101984 B)** командами выше; скопировать
**build/apps/hello.app (1392 B)** на SD. Остальные ELF/MAP/S/O/raw-файлы — для сборки
и анализа, их не прошивать. Старые ABI 0/1/2 несовместимы.

После Select/Right на hello.app ожидается **Hello Lacon**, Slider и Exit.
Энкодер меняет фокус; Up/Down на Slider меняют значение 0..9 и подпись через
обычный обработчик Lacon ValueChanged. Select на Exit возвращает **APP returned 42**.
После Rescan проверить папки и повторить запуск несколько раз.

`Context` содержит abi=3, size=20, stack_begin/stack_end и указатель на `Gui`.
В `Gui` находятся `lacon::Object *root`, `lacon::Group *group`, `const Styles *styles`
и функции pump/close с cookie. Например:

```cpp
auto *slider = new (std::nothrow) lacon::Slider(context->gui->root);
if (!slider)
    return -6;
slider->add_style(*context->gui->styles->focus,
                  {lacon::Part::Main, lacon::State::Focused});
```

Нет enum видов виджетов, handles или фабрики на каждый класс. Доступны все
собранные методы Lacon и 12 типов виджетов: Label, Button, Slider, Switch,
Spinbox, Table, Textarea, Keyboard, Dropdown, Image, Spectrum, Waterfall;
также core, layout, drawing и timer-классы. Spectrum/Waterfall — существующие
GUI-классы Lacon extra, DSP/FFT не добавлены. PNG/FreeType отключены, как и раньше.
Стили доступны именованными `const lacon::Style*`: screen, title, small, button,
focus, pressed, row. Это существующие статические объекты ядра, а не копии.
Шрифты 16/12 px принадлежат ядру; экран наследует screen.

Приложение использует обычные события Lacon, включая собственные callbacks.
`pump` обрабатывает один аппаратный вход, синхронно вызывает обработчики,
перерисовывает и при пустой очереди ждёт IRQ; false означает ошибку. Таймеры
не запускаются автоматически: приложение само управляет TimerScheduler.
Вызывать pump/close можно только из основного потока приложения, вне dispatch.

Виджеты создаются через общий kernel new/delete и должны принадлежать дереву
`gui.root`; root/group/styles заимствованы и удалять их нельзя. Общий kernel heap
остаётся 16 KiB, собственного malloc приложения пока нет. Все независимые
ресурсы приложение освобождает само. Для GUI используется `app::GuiScope`,
объявленный **после** объектов состояния/стилей/данных, заимствованных виджетами:
его destructor закрывает дерево, пока эти объекты ещё живы. До возврата нельзя
оставлять timers/callbacks/указатели на app RAM в ядре. close удаляет дочерние
виджеты, закрывает popup Dropdown и отсоединяет input/group без PressLost.
Он идемпотентен; ядро повторяет cleanup при возврате. Самостоятельные подклассы
и destruction observers должны соблюдать тот же порядок времени жизни.

### Экспорт и совместимость сборки

`tools/kernel_exports.py` получает символы из liblacon.a/liblacon_extra.a и
выбранного runtime, сохраняет их от linker GC и формирует kernel-symbols.S/.o
из **готового ELF**. Импорты — типизированные абсолютные ELF-символы: сохранены
Thumb bits функций, адреса vtable/данных; объект импорта не содержит кода/данных.
Приложение не линкует вторую копию Lacon или allocator. ARM linker создаёт
необходимые дальние переходы. Сейчас экспортируются 582 символа.

Kernel ELF содержит GNU SHA1 build-id (20 B) в Flash. layout CRC приложения
включает весь build-id, ABI и границы банков. Loader проверяет его до mapping
и записи сегментов. Изменение ядра требует пересборки приложения, даже если
hot_end остался прежним. Это проверка совместимости доверенных сборок, не подпись
и не защита от злонамеренного приложения. Toolchain, заголовки и параметры C++
общие: GCC 15.2.1, C++17, M4 hard-float, без exceptions/RTTI (как требует Lacon).

Будущие DSP-классы планируются через **тот же экспорт библиотечных символов**:
когда появится реальная DSP-библиотека ядра, её архив добавляется к экспортируемым,
а приложение вызывает классы по общим заголовкам. Заглушек DSP и отдельного ABI
для них сейчас нет. Владение и размер буферов будут заданы реальным API;
крупные DSP-буферы должны размещаться в RAM приложения, а не занимать GUI heap
16 KiB. Объекты с предоставляемым извне storage смогут использовать память
приложения/placement new, без отдельной копии реализации.

### Проверки и память

17 host-тестов проходят. GUI-тест выполняет 100 циклов, создаёт все 12 типов,
проверяет указатели на стили, Slider callbacks, фокус, popup и удаление при
удерживаемом Select. ASan/UBSan и проверка утечек GUI прошли; загрузчик проверен
ASan/UBSan. ARM-аудит сопоставляет все 582 импорта с kernel ELF, проверяет Thumb
bits, отсутствие скопированных секций, все constructors и отказ для другого
build-id. FAT-тест подтверждает отказ до mapping, не затрагивая RAM.
ELF/startup/XIP/ASM bridge и 3 DFU + 3 XIP теста проходят. Это программные
проверки, не эмуляция Cortex-M4. Аппаратное подтверждение ABI 3 получено
от владельца отдельно, после этих проверок.

Firmware ELF/BIN **181684/101984 B**. Flash vectors/text/build-id/exidx/init:
320/92100/36/8/4 B (+4 B padding). SRAM0 ramfunc **9416 B**, hot_end=100024c8.
AHB0 data/bss/heap/stack **96/4168/16384/8192 B** (28840 B), запас между
резервами heap/stack 3928 B. Остальная SRAM0 88888 B, SRAM1 40960 B,
AHB1 и ETB по 16384 B доступны приложениям — всего 162616 B для code/data/stack.
Полный набор экспортов добавил 37944 B Flash и 1008 B горячего кода в SRAM0
по сравнению с ABI 2; kernel heap/bss/stack не выросли.
Hello ELF/.app **37572/1392 B** (ELF содержит таблицу импортных символов);
code/data/bss **1308/4/12 B**, PSP 10088000..1008a000 (8 KiB).
Кадры ARM: service 1208 B на MSP, app_entry 112 B и app_pump 16 B на PSP.
Это собственные кадры, не полная глубина стека; запас на устройстве ещё не измерен.

Bridge platform/lpc4320/app_call.S не менялся: MSP frame 144 B, сохранение
core/FPU state и interrupt masks, запуск privileged на PSP, IRQ на MSP,
контроль CONTROL/PSP/MSP/PRIMASK после возврата. App не меняет CONTROL/MSP/VTOR,
clock/IRQ/FPU configuration. HardFault/порча памяти не превращаются в return.
Старый ввод удаляется перед входом и после возврата, фокус браузера — Rescan.

Коды hello: -1 ABI/context, -2 PSP/MSP, -3 data/BSS, -4 FPU, -5 init/fini,
-6 GUI allocation/setup/pump; 42 — проверки пройдены и выбран Exit.

Изменённые файлы шага: system/app_abi.hpp, app_gui.hpp/.cpp, sd_browser.cpp;
apps/hello/main.cpp, build.py; CMakeLists.txt, platform/lpc4320/xip.ld;
storage/app_image.hpp/.cpp, app_load.hpp/.cpp; tools/kernel_exports.py,
check_app_exports.py, app_pack.py, check_app.cpp, test_app.py, test_app_gui.cpp,
test_app_load.cpp, host-tests/CMakeLists.txt; README.md, TODO.md, BRINGUP.md.
Lacon submodule и аппаратные адаптеры не менялись. Локальные references:
[Mayhem loader](../portapack-mayhem.strijar/firmware/application/ui_external_items_menu_loader.cpp),
[Lacon ownership](lacon/src/core/object.cpp), [Dropdown popup](lacon/src/widgets/dropdown.cpp),
[клавиатура](lacon/src/input/keyboard_input.cpp),
[палитра brass](../brass_gui/rootfs/usr/share/brass/python/style.py).
Лицензионные notices Lacon/extra сохранены в submodule, включая extra/COPYING.LGPL-2.1.
Следующий минимальный шаг — измерение фактического запаса heap/MSP/PSP
на подтверждённом GUI ABI 3.

## Текущий SD-браузер: данные в AHB0

Ранний тест AHB сохранён, диагностический экран выключен. Владелец подтвердил
работу обычного SD-браузера в этой раскладке.
Теперь Rescan после завершения обработки события удаляет браузер со всеми
виджетами, именами и путём, затем создаёт новый и читает корень. Фокус остаётся
на Rescan. Владелец подтвердил работу после этого изменения («все работает»);
отдельные сценарии не перечислены. 13 host-тестов проходят, включая 128 циклов
закрытия/открытия и удаление при удерживаемом Select.

ELF/BIN **181684/101984 B**. Flash vectors/text/exidx/init 320/92100/8/4 B, build-id 36 B,
плюс 4 B padding; SRAM0 ramfunc 9416 B. AHB0 data/bss/heap/stack
96/4168/16384/8192 B, всего 28840 B. Между heap и stack 3928 B;
это промежуток между резервами, а не свободное место внутри heap 16 KiB.
SRAM1 используется лишь на раннем старте. Состояние браузера перенесено
из bss в heap и возвращается аллокатору вместе с виджетами при закрытии.
Резерв heap не освобождается целиком: общие стили и другие объекты остаются
живыми. Загрузка и запуск добавлены далее, см. актуальный раздел GUI выше. Lacon не менялся; используется его
[Object destructor](lacon/src/core/object.cpp) и удаление из группы/клавиатуры.

## Выбор раскладки памяти и startup

Завершённые измерения одной тестовой панели (16 refresh, микросекунды):

| Размещение code/data | S / O / F | Mean | Heap / Stack, B |
|---|---|---:|---:|
| SRAM0 / SRAM1 | 29986 / 15172 / 10804 | 55963 | 3336 / 3676 |
| AHB0 / SRAM1 | 36700 / 16308 / 10840 | 63849 | 3336 / 3700 |
| SRAM0 / AHB0 | 30314 / 15292 / 10843 | 56450 | 3336 / 3812 |

По одной сообщённой серии: AHB-код увеличил Mean на 14,1%, AHB-данные —
на 0,87%. Разброс неизвестен; это показатели панели, не SD-браузера.
Выбраны горячий код SRAM0 и данные AHB0. Экспериментальный экран,
опции RAM_LAYOUT_PROBE/AHB_HOT_CODE и их ветки удалены после проверки.
История размеров и измерений сохранена в TODO.md; старые команды экспериментов
больше не применимы. AHB_DATA=OFF оставляет возможность данных в SRAM1.

Startup использует SRAM1 MSP=1008a000 и 16 B результата теста на стеке.
Ранний тест исполняется из Flash до data/bss и проверяет свободные 64 KiB
AHB0/AHB1/ETB двумя взаимно обратными адресными шаблонами. Проверяет M0 reset,
включает BUS/CREG и ETBCFG=SRAM. После успеха очищает проверенную область.
Это не исчерпывающий тест RAM. Затем startup инициализирует AHB data/bss,
сохраняет результат в ram_probe для отладки, переключает MSP на 20008000,
копирует горячий код в SRAM0 и вызывает constructors. Ранний отказ/exception
останавливается без записи в непроверенную AHB bss.

Временный boot stack использует верх SRAM1 (окно 1 KiB; ранний обычный путь
по дизассемблеру занимает 48 B без exception frame). После смены MSP он
не используется. M0 не запускается; ETB используется как SRAM, не trace buffer.
Проверка tools/check_ram_layout.py после линковки контролирует выбранные
банки, границы секций, Flash LMA и порядок probe/data/MSP/constructors.

References:

- [Mayhem memory_map.hpp](../portapack-mayhem.strijar/firmware/common/memory_map.hpp): физические банки LPC4320.
- [libopencm3 creg.h](../portapack-mayhem.strijar/hackrf/firmware/libopencm3/include/libopencm3/lpc43xx/creg.h): ETBCFG 0x40043128, бит 0.
- [libopencm3 ccu.h](../portapack-mayhem.strijar/hackrf/firmware/libopencm3/include/libopencm3/lpc43xx/ccu.h): CLK_M4_BUS и CLK_M4_CREG.
- [NXP UM10503](https://community.nxp.com/pwmxy87654/attachments/pwmxy87654/lpc/22545/1/UM10503.pdf): SRAM map и ETBCFG; [NXP пояснение](https://community.nxp.com/t5/LPC-Microcontrollers/local-SRAM-vs-AHB-SRAM/td-p/538266).

## Последовательное чтение файлов FAT16/32

В storage/fat.hpp добавлены open(Entry), read(destination, capacity, count)
и close(). Один открытый файл на объект Fat; mount/open сбрасывают старый
cursor. Используется существующий секторный буфер 512 B, heap не нужен;
cursor увеличивает объект Fat на 16 B на ARM (в браузере он локален на стеке).
Чтение каталогов между read допускается: буфер общий, позиция файла отдельная.

open сначала проходит цепочку FAT целиком: требуется ровно ceil(size/cluster_size)
кластеров и EOC после последнего. Это дополнительный проход по FAT перед чтением
данных, ограниченный размером файла и числом кластеров тома. Выбрана строгая
проверка для загрузчика: пустой файл должен иметь cluster=0; избыточно выделенные
цепочки не поддерживаются. Для самого большого допустимого файла проверка
может занять значительное время; отдельного малого лимита размера здесь нет.

read возвращает true и count=0 на EOF. Ошибка возвращает false, count содержит
число байтов, уже скопированных в этом вызове; cursor закрывается. Файл нельзя
исполнять после ошибки даже при ненулевом count. Нулевой запрос допустим;
nullptr с ненулевой capacity — ошибка. Seek, запись и обнаружение замены карты
между успешными чтениями не реализованы: носитель должен оставаться неизменным.
Чтение маленькими порциями повторно читает сектор; дополнительного cache нет.

13 host-тестов прошли, включая новые сценарии FAT16/FAT32, MBR/superfloppy,
фрагментацию, кластеры по 1/2 сектора, границы FAT-секторов, разные размеры
запросов, EOF, короткие/циклические/избыточные цепочки и ошибки чтения FAT/данных.
Тест FAT также прошёл ASan/UBSan (detect_leaks=0). ARM сборка и ELF/XIP проверены.
Новые методы пока не используются браузером и удаляются при линковке;
аппаратный тест чтения файлов будет при подключении загрузчика.

Изменены storage/fat.cpp, storage/fat.hpp, tools/test_fat.cpp и документация.
Reference: [Mayhem FatFs f_open/f_read/get_fat](../portapack-mayhem.strijar/firmware/chibios-portapack/ext/fatfs/src/ff.c);
реализация самостоятельная, код FatFs не переносился. Lacon не менялся.

## Экспериментальный формат .app v1 и host-упаковщик

Реализованы storage/app_image.cpp/.hpp, tools/app_pack.py и host check_app.
Это проверка файла без записи по адресам сегментов и без запуска кода.
Текущий ABI — 3 (прямой C++ API, описание выше); формат не объявлен стабильным SDK.
Все числа little-endian uint32, структуры читаются побайтно без cast/packing.

| Offset | Поле заголовка (40 B) |
|---:|---|
| 0 | 8 байт `PORTAPP` и нулевой байт |
| 8 | version = 1 |
| 12 | layout_id |
| 16 | полный размер файла |
| 20 | число сегментов, 1..8 |
| 24 | Thumb entry |
| 28 / 32 | stack_begin / stack_end (полуоткрытый диапазон) |
| 36 | CRC32 файла с обнулёнными байтами 36..39 |

После заголовка идут N записей по 20 B: file_offset, load_address, filesz,
memsz, flags. Flags=0 для данных, 1 для исполняемого сегмента, прочее отвергается.
Payload идёт сразу после таблицы в порядке записей, без промежутков и trailer.
BSS-only сегмент имеет filesz=0; memsz всегда положителен. Адрес сегмента
выровнен на 4 B, стек — на 8 B. Стек не пересекается с сегментами и помещается
в один разрешённый банк. Минимальный рабочий размер стека определит entry/API;
нынешняя проверка геометрии не доказывает достаточность стека для выполнения.
Entry должен быть Thumb-адресом с минимум двумя файловыми байтами в code
сегменте. Исполняемость не проверяется MPU; CRC не является подписью.

CRC32 — IEEE reflected polynomial edb88320, init/final XOR ffffffff
(совместимо с Python zlib.crc32). layout_id — такая же CRC от десяти LE32:
version=1, ABI=3, hot_end, 10018000, 10080000, 1008a000,
20008000, 2000c000, 2000c000, 20010000, затем 20 байт GNU build-id ядра.
Это проверка совпадения карты и сборки,
не криптографический идентификатор и не разрешение на будущий ABI.
При несовместимом изменении API ABI должен измениться вместе с упаковщиком/валидатором.

hot_end берётся упаковщиком из __ramfunc_end доверенного firmware ELF;
проверяются также __data_start=20000000 и __stack_top=20008000.
На устройстве hot_end и build-id берутся из linker symbols ядра,
не из файла или SD manifest. Никаких адресов ядра файл разрешить себе не может.

validate использует точный последовательный Reader и буфер 128 B. Проверяет
таблицу и CRC всего файла; только при успехе выдаёт Image (176 B), при любой
ошибке выход очищен. Файл больше 200 KiB + максимальная таблица/заголовок
отвергается до чтения. Кадр validate на ARM GCC15.2.1 -Os — 400 B по
-fstack-usage; вызываемые функции и FAT reader в эту цифру не входят.
Heap не используется. Загрузчик ниже выполняет повторное чтение с проверкой metadata и CRC.
Нельзя считать один первый проход защитой от замены карты.

Manifest упаковщика содержит entry, stack_begin, stack_end и массив segments.
В сегменте: address, memory_size, flags (по умолчанию 0), file (необязателен
для BSS). file задаётся относительно manifest. Числа могут быть десятичными
JSON numbers либо строками `0x...`. Это упаковка уже связанных raw-сегментов;
импорт ELF приложения, релокации, constructors и startup SDK ещё не реализованы.

```sh
cmake -S tools/host-tests -B build/host -DCMAKE_BUILD_TYPE=Debug
cmake --build build/host -j4
ctest --test-dir build/host --output-on-failure
# После подготовки manifest и raw-сегментов приложения:
python3 tools/app_pack.py /path/to/app.json /path/to/output.app \
  --firmware build/portaos.elf \
  --nm "$HOME/toolchain/xpack-arm-none-eabi-gcc-15.2.1-1.1/bin/arm-none-eabi-nm" \
  --validator build/host/check_app
```

Упаковщик сначала проверяет временный файл тем же C++-валидатором, затем
записывает output. Отказ валидации не перезаписывает существующий output.
Тестовые .app создаются во временных каталогах; нового образа для прошивки нет.

15 host-тестов прошли: Python/C++ roundtrip, payload больше буфера, 8 сегментов,
короткие чтения заголовка/таблицы/payload, CRC, переполнения, адреса ядра/Flash/MMIO,
пересечения, entry в BSS/без Thumb и несовместимость карты. Валидатор отдельно
скомпилирован для Cortex-M4, но в firmware ещё не вызывается и не включён.
Размеры firmware прежние: ELF/BIN 109040/60016 B. Аппаратной проверки .app нет.
Reference — локальный Mayhem loader/layout, ссылки в разделе карты ниже;
код не переносился. Lacon не менялся.

## Загрузка .app с FAT без исполнения: программная проверка

storage/app_load.cpp связывает Fat::open/read с валидатором. Вход — mounted Fat,
Entry, доверенный hot_end, callback Map и выходной Image. Первый проход читает
весь файл и проверяет CRC без обращения к целевой памяти. После успеха Map
разрешает каждый проверенный сегмент в writable pointer; все указатели должны
быть получены до первой записи. В host-тесте это ограниченные массивы с защитными
байтами. Для устройства такой адаптер ещё не подключён: он должен сопоставлять
проверенные адреса реальной RAM, не выдавая память ядра и не создавая alias.

Второй open заново проверяет цепочку FAT. Заголовок и таблица сравниваются
побайтно с первым проходом, включая CRC; несовпадение возвращает Changed до
копирования payload. Данные копируются только по адресам первого проверенного
плана, через существующий буфер валидатора 128 B и секторный буфер FAT 512 B.
Полной копии файла нет; дополнительно сохраняются до 200 B metadata, таблица
сегментов и указатели назначений. CRC повторно считается по всему второму проходу.
Затем обнуляется хвост memsz-filesz каждого сегмента, включая BSS-only сегменты.
Стек приложения пока не заполняется и не используется.

На любом отказе Image очищен, файл закрыт; при ошибке во время второго payload
RAM может содержать частичные данные, но BSS ещё не очищается и вход в приложение
запрещён. Отката RAM нет. Изменённый payload отвергается CRC; это обнаружение
повреждений, а не криптографическая защита от намеренных коллизий. Ошибки Fat
возвращаются как Io загрузчика; подробность остаётся в Fat::error(). Map —
доверенный адаптер: он не должен изменять состояние загрузчика или выдавать
пересекающиеся/недостаточные host-буферы для разных физических диапазонов.

16 host-тестов прошли. Сквозной тест Python packer → фрагментированный FAT16/32
→ C++ loader проверяет code/data/BSS, границы буферов, ошибку CRC первого прохода
без вызова Map, изменение metadata/payload между проходами, отказ mapping,
ошибки повторного open и чтения данных, пустой Image и закрытый файл при ошибке.
Загрузчик также прошёл ASan/UBSan (detect_leaks=0). ARM GCC15.2.1 -Os компилирует
код без предупреждений: кадр load 480 B, callback read 48 B; validate 400 B
и дальнейшие вызовы/Fat/объекты вызывающего кода добавляются к полному стеку.
Это отчёт компилятора, не аппаратный watermark.

Новые файлы: storage/app_load.cpp/.hpp, tools/test_app_load.cpp/.py.
Изменены app_image.hpp (ошибка Changed), tools/host-tests/CMakeLists.txt и документы.
Reference: [Mayhem segment loading](../portapack-mayhem.strijar/firmware/application/ui_external_items_menu_loader.cpp);
код не переносился. Lacon не менялся. Записи SD/Flash и исполнения app нет.
На момент этого host-этапа firmware ещё не вызывала loader; последующее
подключение и актуальные размеры описаны в начале документа.

Выбор .app и физическая RAM теперь подключены (актуальная проверка выше).
Копирование/BSS подтверждено сообщением владельца Loaded; not run.
PSP bridge и первый запуск apps/hello подтверждены возвратом 42;
Rescan и повторный запуск также подтверждены владельцем.
Команды host-проверки приведены выше, сборка/DFU — в начале документа.

## Карта памяти первого .app: проект после проверки AHB и Rescan

Это проект следующего шага M3, а не уже реализованный loader или стабильный ABI.
Расчёт сделан по ELF сборки 9b50c26 (`__ramfunc_end=100020d8`,
`__heap_start=200010a8`, `__heap_end=200050a8`). Все интервалы ниже
полуоткрытые: начало включено, конец исключён. Приложение выполняется на M4;
M0 остаётся в reset, RF TX выключен.

| Владелец | Диапазон | Размер, B | Назначение |
|---|---|---:|---|
| Ядро | 10000000..100020d8 | 8408 | SPIFI и горячие функции Lacon |
| Приложение | 100020d8..10018000 | 89896 | Предпочтительно код, также rodata/data/BSS/heap/stack |
| Приложение | 10080000..1008a000 | 40960 | Код или данные по потребности приложения |
| Ядро | 20000000..20008000 | 32768 | Постоянное состояние, GUI heap, MSP |
| Приложение | 20008000..2000c000 | 16384 | AHB1, предпочтительно данные |
| Приложение | 2000c000..20010000 | 16384 | ETB в режиме SRAM, предпочтительно данные |

Приложению доступно **163624 B (159,789 KiB)** суммарно. Это бюджет всех его
секций, heap и стека вместе; не непрерывный буфер и не объём heap сверх кода.
Текущий конец ramfunc уже выровнен на 8 байт, лишнее округление до KiB не нужно.
AHB1 и ETB соседствуют, но описание сегмента первой версии должно помещаться
в один физический банк; при необходимости упаковщик разделит диапазон.
Это не вводит отдельного режима для больших приложений.

SRAM1 используется только при старте ядра. Перед загрузкой .app ранний тест
завершён и MSP уже в AHB0, поэтому верхний boot stack не требует постоянного
резерва в SRAM1. После reset ROM снова использует его и содержимое приложения
теряется. Flash, MMIO, AHB0 и горячий код ядра не являются адресами загрузки .app.

Постоянно исключено из карты приложения **41176 B**: 8408 B горячего кода
и весь AHB0. В AHB0 сейчас data 96 B, bss 4168 B, heap 16384 B, stack 8192 B,
ещё 3928 B между heap и stack. Это резерв размещения, а не измеренный пик RAM.
Из bss 3840 B занимает полосовой render buffer. После удаления браузера
остаются root/Display/Font, общие стили, очередь ввода и состояние newlib.
Часть объектов живёт в heap, часть — в сохранённых кадрах стека ядра.

Нельзя обнулить `_sbrk` или передать heap ядра приложению: в ELF есть живые
`__malloc_free_list`, `__malloc_sbrk_start`, `_impure_data`, а стили сохраняют
ссылки на Font. Удаление браузера возвращает блоки его аллокатору, но не
делает весь AHB0 свободным. Уменьшение резерва возможно отдельно после замера
реального пика GUI и определения API. Сейчас не менять проверенные 16/8 KiB
heap/stack по показаниям прежнего диагностического экрана.

Предлагаемый контракт первой версии:

- Один файл .app, статическая линковка под карту конкретной совместимой
  firmware/SDK, без релокаций и отдельных standard/extended форматов.
  Карта берётся из результата линковки firmware: при росте ramfunc начало
  доступной SRAM0 меняется. Идентификатор layout/ABI должен отвергать
  несовместимое приложение до записи первого сегмента. Адрес 100020d8 —
  текущий расчёт, не обещание постоянного адреса для будущих firmware.
- В заголовке нужны версия формата/совместимости, размер файла, число сегментов,
  entry и диапазон стека; запись сегмента задаёт file offset, load address,
  filesz, memsz и назначение (исполняемый/данные). Точная упаковка полей,
  контрольная сумма и предел числа сегментов определяются вместе с parser.
- До загрузки проверяются вся таблица, арифметика без переполнений,
  filesz <= memsz, попадание в разрешённые банки, отсутствие пересечений
  сегментов и стека, границы файла и Thumb entry внутри исполняемых файловых
  байтов сегмента. Нулевой хвост memsz-filesz обнуляется. Размер heap и стек
  принадлежат бюджету приложения; скрытого дополнительного резерва нет.
- Сегменты читаются с SD прямо в место назначения через один секторный буфер
  FAT. Полная копия файла в RAM не создаётся. При ошибке чтения вход в .app
  запрещён; частично загруженные области не затрагивают ядро и браузер можно
  создать заново. Для последовательного чтения сегменты упорядочены по
  file offset, BSS не занимает места в payload.
- Heap приложения независим от newlib heap ядра. Указатели между аллокаторами
  не освобождаются. SDK должен задавать app heap явно; нельзя связать его
  malloc с `_sbrk` firmware по совпадению имени. Реализация аллокатора пока
  не выбрана, отдельный универсальный менеджер банков сейчас не нужен.
- Планируется отдельный PSP приложения с 8-байтным выравниванием, MSP и VTOR
  остаются у ядра. Обычные вызовы API используют PSP вызывающего приложения;
  аппаратный exception frame тоже расходует PSP, обработчик — MSP. Размер
  app stack обязан учитывать API и FPU context. Переключение и возврат требуют
  отдельного проверяемого ASM bridge; менять SP из обычной C++ функции нельзя.
- Entry нормально возвращает код результата. App startup выполняет свои
  constructors и cleanup/destructors; исключения C++ не пересекают C-границу
  ядра. Первая версия не экспортирует C++ объекты Lacon через ABI. Минимальный
  C API для hello.app определим по реальным операциям вывода/ввода, без таблицы
  всех функций GUI заранее. Глобальные IRQ, SysTick и периферия остаются ядру.
- После возврата не должно оставаться callbacks или ссылок ядра в app RAM.
  Переход выполняется после завершения input dispatch; старые события/удержания
  не должны активировать новый экран. Ядро восстанавливает браузер и фокус.
  Нормальный возврат поддерживается; безопасное восстановление после произвольной
  порчи RAM/HardFault не обещается. Проверка файла не является MPU-изоляцией.

Загрузка и возврат ещё не реализованы. Отдельных резервов M0/DSP сейчас нет;
их будущая память должна входить в общий бюджет, а не добавляться поверх него.

Последовательное чтение FAT16/32 уже проверено на host (см. выше).
Parser/packer уже проверены на host (см. выше). Связка FAT reader с validate и загрузкой сегментов уже проверена на host.
Физическая загрузка подтверждена; entry/return и hello.app подготовлены.
Первый APP returned 42, повторный запуск после Rescan и управление
подтверждены владельцем (см. начало документа).

Источники решения: [runtime.cpp](platform/lpc4320/runtime.cpp),
[xip.ld](platform/lpc4320/xip.ld), [GUI lifetime](system/main.cpp),
[общие стили](system/theme.cpp), [Lacon Group](lacon/src/core/group.cpp),
[Mayhem loader](../portapack-mayhem.strijar/firmware/application/ui_external_items_menu_loader.cpp)
и [Mayhem layout](../portapack-mayhem.strijar/firmware/common/external_app_layout.hpp).
Код Mayhem на этом шаге не переносился.

## Аппаратный тест M3: прокрутка и папки

Предыдущий экран SD владелец проверил: без карты работает корректно,
с картой показывает актуальные данные. Прокрутку и переходы по папкам владелец также подтвердил.
Длинные ASCII-имена также приняты владельцем. Ниже — сценарий повторной проверки.

1. Без карты должен появиться No SD card. Вставить карту и выбрать Rescan.
2. Энкодер переключает фокус только между списком и Rescan.
3. Up/Down внутри списка выбирают строку; после девятой строки список
   прокручивается. Проверить оба края каталога, пустую и вложенную папки.
4. Select/Right входят в выбранную папку, Left или `..` возвращают к родителю
   с восстановлением позиции. Под SD card — путь; длинный путь сокращён слева.
5. Rescan заново определяет карту и возвращает в корень, в том числе после
   замены карты. Ошибки показываются в списке. Файлы пока не открываются.

Сейчас нет открытия файлов, Unicode-имён, FAT12/exFAT/GPT, SD v1/SDSC.
LFN поддержаны для ASCII до 255 символов. При неверном порядке частей,
checksum, type/cluster, завершении/padding или не-ASCII имени показывается 8.3.
Длинная строка списка сокращается справа через `...`, путь — слева.
Полный путь ограничен 1023 байтами; превышение сообщает Path too long.
Глубина ограничена 16 папками. FAT просматривает максимум 4096 сырых записей
на запрос, включая LFN/удалённые, затем сообщает Directory too large.
Чтение синхронное; переполнение очереди ввода фиксируется как e006.
В пределах видимых строк выбор не читает карту; при прокрутке за окно
каталог перечитывается от начала, поэтому большие каталоги могут быть медленнее.
В RAM только девять записей и история папок, без полного списка/кадра.
Hotplug проверяется при чтении/Rescan, непрерывного мониторинга нет.
Следующий шаг — последовательное чтение файлов для загрузчика с host-проверками,
затем согласование формата hello.app/API и проверка загрузки на устройстве.
Встроенного текстового просмотрщика не будет: просмотр/редактирование текста —
задачи отдельных приложений. SDK/ABI/запуск приложений пока не реализованы.

Изменения шага прокрутки: `system/sd_browser.cpp`, новый
`system/sd_browser_view.hpp`, `system/theme.cpp/.hpp`, `storage/fat.cpp/.hpp`,
`tools/test_fat.cpp`, новый `tools/test_sd_browser.cpp`,
`tools/host-tests/CMakeLists.txt`, README.md, TODO.md и BRINGUP.md.
Аппаратный SD-драйвер и submodule Lacon в этом шаге не менялись.

Изменения шага LFN: `storage/fat.cpp/.hpp`, `system/sd_browser.cpp`,
`system/sd_browser_view.hpp`, `tools/test_fat.cpp`, `tools/test_sd_browser.cpp`,
README.md, TODO.md и BRINGUP.md. Шрифты, Lacon и аппаратный SD-драйвер не менялись.
Reference: [Mayhem FatFs ff.c](/home/master/r1cbu/portapack-mayhem.strijar/firmware/chibios-portapack/ext/fatfs/src/ff.c:1728),
`pick_lfn`, `dir_read`, `sum_sfn`; реализация собственная, код не копировался.
Новые host-проверки охватывают LFN на границе секторов/кластеров,
1/13/26/255 символов, отказ для 256, неверные checksum/order/type/cluster,
удалённые/незавершённые цепочки, padding, не-ASCII и недопустимые символы.
GUI проверяет длинное имя папки, сокращение, полный путь, отказ при
переполнении и возврат. FAT дополнительно прошёл ASan/UBSan.
Девять имён и путь находятся в статическом объекте SRAM1, не на стеке;
парсер LFN использует временный буфер 520 B. Нового framebuffer нет.

## Реализация и проверки M3

SD: контроллер 0x40004000, CMD17, PIO, native 1-bit, SDIO base от IRC 12 MHz,
CLKDIV=15 → 400 kHz. PLL1/M4/SPIFI не меняются. IRQ/DMA SD отключены;
команд записи/стирания нет. Контроллер сбрасывается с сохранением остальных
уже удерживаемых reset bits. Все ожидания ограничены, проверяются CRC,
ответы и размер карты. SDSC отвергается после OCR, CSD v2 задаёт предел чтения.
FAT использует один буфер 512 B и проверяет BPB, границы раздела/карты,
active FAT и переходы цепочек. Это собственный небольшой read-only reader,
не импорт подсистемы FatFs. Приложения с карты не исполняются.

Тема: шесть общих объектов Style со статическим временем жизни. Настройки
и небольшие выделения памяти выполняются один раз в theme::init; виджеты
прикрепляют ссылки через add_style, шрифт/цвет наследуются. Lacon не менялся.
Палитра из [brass style.py](/home/master/r1cbu/brass_gui/rootfs/usr/share/brass/python/style.py):
фон 040A1B, панель 141F36, текст FFCF85, заголовок FFA600,
фокус FFD18B/131E35, pressed 5D769A/FFFFFF. Шрифты PortaOS 12/16 px;
изображения фонов и размеры desktop brass не переносились.

Обычный SD-браузер, probe OFF, GCC 15.2.1 ELF/BIN **108220/59320 B**:

| Банк | Секции | Байты |
|---|---|---:|
| Flash | vectors / text+rodata / exidx / init_array | 320 / 50480 / 8 / 4 |
| SRAM0 | ramfunc, загрузочная копия во Flash | 8408 |
| SRAM1 | data / bss / heap / stack | 96 / 7920 / 16384 / 8192 |

SRAM1 с резервами **32592 B**, render buffer 3840 B без полного framebuffer.
AHB/ETB не используются. .init_array помечена READONLY; Flash/SRAM0 сегменты
RX, данные RW. Startup копирует ramfunc/data, обнуляет bss и вызывает
конструкторы static Style до GUI. Linker ASSERT сохранены. Аппаратные
watermark и скорость M3 ещё не измерены.

Программно: сборка без предупреждений, 13 host-, 3 DFU-, 3 XIP-теста.
Новые тесты FAT проверяют обе разновидности, MBR/superfloppy, paging,
active FAT, цикл/bad cluster, неверные BPB/границы и ошибки I/O; тема —
наследование цвета/шрифта, focus/pressed и ширину строк. Отрисовка экрана
списка просмотрена на host; предыдущий SD-экран подтверждён владельцем.
Новая навигация протестирована на host: границы прокрутки, разделение
энкодера/кнопок, вход/возврат/восстановление позиции, Rescan и предел глубины.
FAT16/32: добавлены проверки цепочек подкаталогов. Reference для них —
Mayhem `ff.c`, функции `dir_sdi`, `dir_next`, `ld_clust`; код не копировался.

```sh
cmake --build build/host -j4
ctest --test-dir build/host --output-on-failure
python3 tools/test_dfu.py
python3 tools/test_xip.py
```

Локальные reference и происхождение:

- [Mayhem board.cpp](../portapack-mayhem.strijar/firmware/chibios-portapack/boards/PORTAPACK_APPLICATION/board.cpp)
  и [gpio.hpp](../portapack-mayhem.strijar/firmware/common/gpio.hpp): SD_CLK,
  P1_6 CMD, P1_9..12 DAT, P1_13 detect, SCU modes/pulls.
- [sdc_lld.c](../portapack-mayhem.strijar/firmware/chibios-portapack/os/hal/platforms/LPC43xx/sdc_lld.c),
  [lpc43xx.c](../portapack-mayhem.strijar/firmware/chibios-portapack/os/hal/platforms/LPC43xx/lpc43xx.c),
  [lpc43xx.inc](../portapack-mayhem.strijar/firmware/chibios-portapack/os/hal/platforms/LPC43xx/lpc43xx.inc):
  clock/reset, command/status, FIFO offsets. Узкие адаптации в sd.cpp
  сохраняют Apache-2.0 notices; RTOS/DMA код не импортирован.
- [sdc.c](../portapack-mayhem.strijar/firmware/chibios/os/hal/src/sdc.c),
  [mmcsd.c](../portapack-mayhem.strijar/firmware/chibios/os/hal/src/mmcsd.c):
  порядок инициализации и представление CSD.
- [FatFs ff.c](../portapack-mayhem.strijar/firmware/chibios-portapack/ext/fatfs/src/ff.c):
  сверка BPB/типов FAT/цепочек; код не копировался.
- [NXP UM10503, глава 21](https://community.nxp.com/pwmxy87654/attachments/pwmxy87654/lpc/22545/1/UM10503.pdf):
  таблицы 354/373, PIO FIFO DATA >=0x100 и STATUS FIFO_COUNT.

Изменены AGENTS.md (разрешённый владельцем переход), CMakeLists.txt,
platform/lpc4320/xip.ld, system/main.cpp, host-tests/CMakeLists.txt и документы.
Добавлены boards/h4m/sd.*, storage/fat.*, system/theme.*, system/sd_browser.*,
tools/test_fat.cpp, tools/test_theme.cpp. Submodule Lacon не изменён.

## История проверок и аппаратные reference

Ниже сохранены результаты предыдущих вариантов. Прежние командные блоки
удалены: актуальные команды и путь образа приведены выше.

## Сборка и проверки

GNU Arm Embedded должен быть в PATH. Текущая toolchain — xPack GCC 15.2.1; ранее проверены GCC 9.3.1/13.2.1, CMake 3.28,
Python 3.11 (DFU packer также проверен с Python 3.6), C++17.


Ранее RAM-сборки создавали ELF/BIN/MAP/DFU для portaos_lcd_test, portaos_ram и
portaos_input_test; текущая сборка создаёт только XIP ELF/BIN/MAP. Первые два работают на IRC 12 MHz; input по умолчанию 96 MHz.
PORTAOS_INPUT_MHZ допускает 12/96. PORTAOS_LCD_IPS=ON выбирает IPS inversion,
VCOM/gamma Mayhem вместо TN; это не автодетект. Размеры ниже — TN, 96 MHz input.

PORTAOS_FAST_RENDER=ON включает -O2 для bitmap_font.cpp, draw_blend_rgb565.cpp,
style.cpp и object_style.cpp. Остальное — -Os; OFF возвращает -Os для этих файлов.
FreeType/PNG/SDL/Python/extra отключены. Exceptions/RTTI для Lacon отключает сама
библиотека; её требования проверены. Неиспользуемые секции удаляются linker GC.

Восемь host-тестов: controls, refresh, fill, font_alpha, text_clip, border, scrollbar, memory.
Memory проверяет границы `_sbrk`, отказы, shrink и монотонность пиков;
для стека — пустой, частично затёртый и полностью затёртый резерв.
Проверяются события настоящих Group/Button/KeyboardInput, partial/full пиксели,
объёмы обновления, RLE alpha 2/3/4 bpp, границы glyph clipping, рамки и scrollbars.
Текущий digest сценария с диагностикой P в us и Next/Previous — 9b925ed1.
Три Python-теста DFU проверяют границы, векторы, padding, CRC и переполнение.
В предыдущей итерации перед фиксацией проекта выполнена чистая сборка в build-verify: BIN/DFU всех
трёх targets побитно совпали с текущими образами; 7 host- и 3 DFU-теста прошли.
Ранее отдельно проверены linker overflow, ARM startup/векторы и FreeType PPM
с прежним/новым glyph renderer; изображения совпали. Эмуляции H4M не было.

Host-профиль (не аппаратное время):


## Аппаратная загрузка

Владелец входит штатной кнопкой DFU и reset в ROM DFU; `dfu-util -l` должен
показать 1fc9:000c, alt 0. Выбрать один образ:


Между загрузками заново войти в ROM DFU. LCD test показывает красную, зелёную,
синюю и белую полосы; GUI — PortaOS / System started. Input — Key, Turn,
Down/Up/Click и кнопку Select. Проверить направления, нажатие/отпускание Select,
медленное/быстрое вращение и вращение при удержании Select. Обычный reset без
DFU возвращает загрузку SPI Flash. Эти команды не записывают Flash.

## Диагностика времени

Верхняя строка **S/O/F**, нижняя **D/L/P**. S/O/F и D/L — целые ms,
**P в RAM — целые us**, начальная подпись D/L ms P us.
В XIP **P — целые ms**, начальная подпись D/L/P ms: это сокращает большие
значения, которые в первом XIP-образе переносились за пределы строки.

| Поле | Что измеряется |
|---|---|
| S | render_software, включая D/B/G |
| O | refresh минус S и F |
| F | LCD flush: окно и передача пикселей |
| D | bitmap glyph lookup/decode с rasterize=true внутри S |
| L | внешний update_layout внутри O, включая styles/scroll adjustment |
| P | O−L: dirty areas, buffer views, обход объектов/стили, draw tasks и прочее |

B/G (fill/glyph blend) остаются внутренними счётчиками host-профиля.
L+P не добавляются к O; D не добавляется к S. Вычитание выполняется в циклах
до округления. DWT CYCCNT запускается и проверяется; сбой даёт e008.
Linker wrappers находятся в PortaOS, аппаратных hooks в Lacon нет.

Время IRQ относится к активному интервалу. Debounce, очередь, обработка входов
до refresh и отдельный refresh диагностического заголовка в числа не входят.
Поэтому это не полная задержка отклика или FPS. Точность DWT относительно
внешнего эталона не измерена. Первый аппаратный замер памяти приведён ниже.

## Диагностика памяти M2

Опция `PORTAOS_MEMORY_DIAGNOSTICS=ON` действует только на input target;
по умолчанию OFF. Текущая сборка использует xPack GCC 15.2.1.
Используется один build/ с уже выбранным GCC 15.2.1; режим переключается
через CMake в нём же.


Вместо S/O/F и D/L/P показаны `Heap … B` и `Stack … B`.
Heap — максимальный размер области, выданной `_sbrk` с запуска, включая
служебные данные и свободные блоки allocator, а не сумма живых объектов.
Отказ `_sbrk` не увеличивает максимум; уменьшение heap его не сбрасывает.
Stack — оценка глубины записей в MSP по шаблону 0xa5a5a5a5, с шагом 4 байта.
Весь резерв заполняется после data/bss и до первого вызова C++/конструкторов;
сканирование ничего не записывает в стек. MSP общий для main и SysTick.

Значения обновляются после первого GUI refresh и после последующих изменений
экрана; сканирование и вывод не входят в измеряемый refresh. Расход самого
вывода диагностики станет виден при следующем событии. После серии действий
сделать ещё один шаг и записать оба значения. Снять значения после запуска,
медленного/быстрого вращения, всех кнопок и вращения с удержанием Select;
для энкодера отдельно записать число физических щелчков и изменение Turn.

Незатронутые участки кадров и совпадение данных с шаблоном могут занижать
оценку Stack. IRQ во время чтения может отразиться лишь при следующей выборке.
Это не точный минимум SP и не защита от переполнения; MPU guard не добавлен.
Значение 8192 означает исчерпание видимого резерва, а не безопасный запас.
Владелец сообщил **Heap 4867 B, Stack 3676 B** после предыдущей итерации,
до перехода на GCC 15.2.1. Сценарий нагрузки и точный идентификатор образа не
сообщены; результат не считаем максимальным для всех сценариев. От резервов
16/8 KiB остаётся 11517/4516 байт по этим показаниям. Резервы не уменьшены.
На следующем диагностическом образе GCC 15.2.1 владелец сообщил
**Heap 4876 B, Stack 3516 B**. По показаниям запас до резервов составляет
11508/4676 байт. Изменение относительно первого замера: heap +9, stack −160
байт; одинаковая нагрузка не подтверждена, поэтому это не оценка влияния GCC.
Запуск диагностического образа подтверждён. Позднее владелец подтвердил
удержание Select и быстрые вращения без проблем. Новое назначение
Next/Previous добавлено после этих аппаратных проверок и затем также
подтверждено владельцем на устройстве.

Для обычного режима с тем же компилятором:


Сборки GCC 15.2.1, TN, input 96 MHz, fast render ON:

| Размер, байт | LCD | GUI | Input OFF | Input ON |
|---|---:|---:|---:|---:|
| ELF | 19956 | 90160 | 104692 | 105088 |
| BIN | 6752 | 60320 | 67600 | 67688 |
| DFU | 7200 | 60448 | 68128 | 68128 |
| SRAM0 payload с padding | 7168 | 60416 | 68096 | 68096 |
| `.vectors`, SRAM0 | 320 | 320 | 320 | 320 |
| `.text`/rodata, SRAM0 | 6160 | 59900 | 67176 | 67264 |
| `.ARM.extab`, SRAM0 | 24 | 0 | 0 | 0 |
| `.ARM.exidx`, SRAM0 | 160 | 8 | 8 | 8 |
| `.data`, SRAM1 (LMA SRAM0) | 88 | 88 | 96 | 96 |
| `.bss`, SRAM1 | 8 | 3872 | 4040 | 4048 |
| `.heap`, SRAM1 | 16384 | 16384 | 16384 | 16384 |
| `.stack`, SRAM1 | 8192 | 8192 | 8192 | 8192 |
| SRAM1 всего с резервами | 24672 | 28536 | 28712 | 28720 |

У input ON промежуток heap–stack 12240 байт. Три AHB/ETB банка не используются.
ELF содержит незагружаемые секции и не равен расходу SRAM. На одном GCC 15.2.1
диагностика добавляет 88 байт BIN и 8 байт bss. Статичные BIN в build-gcc15-on
и build-gcc15-off совпадают. Предыдущий input ON GCC 9.3.1 имел
ELF/BIN/DFU 230016/69976/70176 байт, SRAM1 с резервами 28752 байта.
Прежние build/build-memory сохранены; смена PATH не меняет compiler в их CMake cache.

Проверены ARM-сборки ON/OFF, восемь host-тестов, три Python DFU-теста и CRC
образов. Дизассемблирование startup подтвердило заполнение до первого BL;
linker ASSERT проверяет выравнивание границ стека. Диагностический input GCC 15.2.1 подтверждён показаниями владельца;
остальные новые образы отдельно на устройстве не проверены.

Локальные reference: [Mayhem M4 linker](../portapack-mayhem.strijar/firmware/chibios-portapack/os/ports/GCC/ARMCMx/LPC43xx_M4/ld/LPC43xx_M4_ram.ld)
и [ChibiOS stack fill](../portapack-mayhem.strijar/firmware/chibios/os/kernel/include/chdebug.h).
Реализация самостоятельная, код ChibiOS не переносился. В PortaOS границы
берутся из [ram.ld](platform/lpc4320/ram.ld); новых аппаратных адресов нет.
Проверен [Lacon Label::set_text](lacon/src/widgets/label.cpp): обновление текста
выделяет память; неизменные показания повторно не устанавливаются.
Lacon остаётся на 2aea2b8 без изменений.

## Подтверждённые аппаратные результаты

| Изменение | Сообщение владельца |
|---|---|
| 96 MHz и ускоренная LCD-передача | R49/F10 ms (~59 ms) |
| Точечный -O2 шрифта/RGB565 | S26/O10/F10 ms (~46 ms) |
| Width вне пиксельной петли fill | S18/O10/F10, D15/B2/G0 ms |
| A8-таблицы вместо деления | S17/O10/F10, D13/B2/G0 ms |
| Отсечение glyph до decode | S11/O10/F10, D7/B2/G0 ms (~31 ms) |
| -O2 стилей | O9 ms |
| Разделение O | D7/L2/P7 ms |
| Пропуск оформления нулевой рамки | D7/L2/P6 ms |
| Ранний выход отключённых scrollbars | D7/L2/P6 ms (целые ms без изменения) |

Сравнение последней правки при P в микросекундах:

| Образ | P, us |
|---|---:|
| С правкой scrollbars | 6829–6835 |
| Без неё, остальные изменения те же | 6954–6960 |

Разница середин диапазонов 125 us (~1,8% P), крайние возможные разницы 119–131 us.
Диапазон каждой серии 6 us. Отдельные значения/число повторов не сообщены,
медиана не вычислялась. Новая полная S/O/F не сообщена: результаты разных
сборок не складываются в оценку текущего общего времени.

Оптимизации библиотеки зафиксированы: 77e4378 (fill RGB565/RGB888), dbb54c8
(A8/glyph clipping), 2aea2b8 (рамки/scrollbars). Тесты регрессий — в PortaOS tools/.
В обычном шаге энкодера передаётся 4176 пикселей / 3 flush, при смене Key —
11952 / 8, Select down — 22704 / 14, Select up — 19104 / 12.

## Размеры и размещение

Ниже — историческая сборка GCC 13.2.1 от 30 ноября. Размеры новой сборки
GCC 15.2.1 приведены в разделе диагностики памяти.

| Артефакт | LCD test | Lacon GUI | Input test |
|---|---:|---:|---:|
| ELF, байт файла | 21320 | 91920 | 107064 |
| BIN, байт | 6824 | 60096 | 67392 |
| DFU, байт | 7200 | 60448 | 67616 |
| Загружаемый SRAM0 payload с padding | 7168 | 60416 | 67584 |

ELF содержит служебные секции, таблицы символов и file padding. DFU включает
16-байтовый ROM header и 16-байтовый suffix сверх padded payload. Размер файла
ELF не равен расходу SRAM.

| Секция | LCD test | Lacon GUI | Input test | Размещение |
|---|---:|---:|---:|---|
| `.vectors` | 320 | 320 | 320 | SRAM0, alias 0 |
| `.text` вместе с rodata | 6232 | 59680 | 66968 | SRAM0 |
| `.ARM.extab` | 24 | 0 | 0 | SRAM0 |
| `.ARM.exidx` | 160 | 8 | 8 | SRAM0 |
| `.data` | 88 | 88 | 96 | SRAM1, начальные значения в SRAM0 |
| `.bss` | 8 | 3872 | 4040 | SRAM1 |
| `.heap`, резерв | 16384 | 16384 | 16384 | SRAM1, после bss |
| `.stack`, резерв | 8192 | 8192 | 8192 | SRAM1, `0x10088000..0x1008a000` |

| Физический банк | Ёмкость | LCD test | Lacon GUI | Input test |
|---|---:|---:|---:|---:|
| `0x10000000..0x10018000` | 98304 | 7168 с padding | 60416 с padding | 67584 с padding |
| `0x10080000..0x1008a000` | 40960 | 24672 с резервами | 28536 с резервами | 28712 с резервами |
| `0x20000000..0x20008000` | 32768 | 0 | 0 | 0 |
| `0x20008000..0x2000c000` | 16384 | 0 | 0 | 0 |
| `0x2000c000..0x20010000` | 16384 | 0 | 0 | 0 |

В Input test 96 MHz промежуток между heap и stack — **12248 байт**.
В GUI свободный промежуток между heap и stack — **12424 байта**. Вывод GNU ld
`RAM 100%` вызван стеком у верхней границы банка, а не заполнением промежутка.
Аппаратные замеры Heap/Stack — 4867/3676, затем 4876/3516 байт
на GCC 15.2.1; см. условия выше.
`_sbrk` ограничен резервом
16 KiB; stack 8 KiB пока оценка, MPU guard не настроен. Render buffer — ровно
3840 байт в bss, полного framebuffer на устройстве нет. AHB/ETB не используются.

## Startup и DFU

[ram.ld](platform/lpc4320/ram.ld) использует SRAM0 shadow alias для кода и
непрерывных LMA, SRAM1 — для data/bss/heap/stack. Нет больших дыр между банками
в BIN. [startup.S](platform/lpc4320/startup.S) устанавливает MSP, удерживает M0APP
reset, задаёт M4MEMMAP/VTOR, включает FPU, копирует data и очищает bss.
[runtime.cpp](platform/lpc4320/runtime.cpp) вызывает preinit/init arrays.
В двух статичных образах IRQ отключены; SysTick работает как polling downcounter.
Input test после первого refresh включает только SysTick 1 kHz, очищая разрешения
и pending внешних IRQ, оставленные ROM. Задержка учитывает текущий reload таймера.

[platform.cpp](platform/lpc4320/platform.cpp) начинает с IRC 12 MHz и AUTOBLOCK,
разрешает M4 BUS/GPIO/SCU clocks. Input test по умолчанию затем переключает M4 на
PLL1/IDIVC 96 MHz; статичные образы остаются на IRC. Si5351 и RTOS не используются.
Инициализация/команды сохраняют консервативные задержки. Передача пикселей
использует рассчитанные NOP для 12/96 MHz; иные частоты запрещены конфигурацией. Код не выполняется из SPIFI и не изменяет его содержимое.

[tools/dfu.py](tools/dfu.py) создаёт ROM prefix `DA FF`, little-endian block count
`BIN_size // 512 + 1` по HackRF и 12 байт FF, явно дополняет payload до блоков
512 байт. Предел padded payload — 96 KiB. Стандартный suffix содержит VID/PID
`1fc9:000c` и CRC всего файла до поля CRC. Наличие prefix/suffix проверено
`dfu-suffix`; владелец также подтвердил работу обоих образов на устройстве.

Проверены минимальные векторы, размер/Thumb reset entry, выравнивание MSP,
границы 511/512/513 и 96 KiB, padding, CRC и отказы при недопустимых данных.
Отдельные пробные линковки подтвердили срабатывание ASSERT для переполнения
SRAM0 и пересечения heap/stack SRAM1. Readelf/objdump подтвердили LMA/VMA,
начальные векторы и последовательность startup. Эмуляции LPC4320 не выполнялось.

## Clock, LCD и входы

Input: IRC 12 MHz → PLL1 288 MHz (MSEL=23, NSEL=0, DIRECT=1) → IDIVC /3 →
BASE_M4 96 MHz с AUTOBLOCK. LOCK ожидается не более 2000 попыток с задержкой
минимум 10 us. При отказе e003. Это boot clock scheme Mayhem, не его clock manager:
[portapack.cpp](../portapack-mayhem.strijar/firmware/application/portapack.cpp).
Внешний генератор, SPIFI, USB и RF не настраиваются.

LCD write_pixel использует MPIN high byte, NOP, WR low, MPIN low byte, NOP,
WR high. При 12 MHz — 1/3 NOP, при 96 MHz — 8/24, паузы около 83/250 ns.
Команды/init сохраняют консервативные задержки. PRIMASK защищает один пиксель;
IRQ разрешены между пикселями. read_controls сохраняет DATA/ADDR/DIR,
touch-электроды high-Z. Последовательность — Mayhem IO::io_update.

SysTick 1 kHz; debounce каждой кнопки — 10 одинаковых отсчётов. Gray decoder
выдаёт +/-1 за два перехода (половину электрического цикла), без ускорения.
Владелец сообщил: прежние четыре перехода давали событие на два физических
щелчка. Порог уменьшен до двух; одно событие на щелчок подтверждено владельцем.
Новый порог проверен host-тестами: оба направления из всех четырёх фаз,
дребезг одного перехода, разворот после щелчка, сброс неполного шага при
недопустимом переходе и overflow. Владелец подтвердил новый порог в обоих
направлениях, при медленном и быстром вращении.
Адаптер передаёт +1 как `Key::Next`, −1 как `Key::Previous` (Prev).
Lacon KeyboardInput использует их для переключения фокуса; в EventCode::Key
виджета они не передаются. При единственной кнопке Select фокус остаётся на
ней, меняется Turn, строка Key сохраняется. Кнопки направления остаются
Right/Left/Down/Up. Reference API: [keyboard_input.cpp](lacon/src/input/keyboard_input.cpp),
[group.cpp](lacon/src/core/group.cpp). Новое назначение аппаратно подтверждено владельцем. Первая кнопка
удерживается до release, комбинаций и autorepeat нет. При удержании Select
вращение меняет Turn, но не инжектирует клавиши, чтобы не потерять release/click.

В ISR нет GUI/аллокаций; очередь — 64 слота по 2 байта, доступны 63 события.
Overflow останавливает тест (e006). Очень быстрые вращения/короткие нажатия могут
теряться; реальная частота опроса и длительность критических секций не измерены.
Down/Up/Click — счётчики Select; числа ограничены пятью цифрами.

Reference: [irq_controls.cpp](../portapack-mayhem.strijar/firmware/application/irq_controls.cpp),
[encoder.cpp](../portapack-mayhem.strijar/firmware/application/hw/encoder.cpp),
[SysTick](../portapack-mayhem.strijar/hackrf/firmware/libopencm3/include/libopencm3/cm3/systick.h).

## Ошибки и ограничения

LCD init проверяет status; ноль/все единицы — отказ без backlight. Успешный flush
подтверждает передачу по GPIO, а не физическую целостность изображения.
Для чёрного экрана сохранить вывод dfu-util, проверить ROM DFU, питание,
посадку PortaPack и запуск штатного Mayhem; CPLD автоматически не перепрошивать.
Для неправильных цветов проверить TN/IPS и MADCTL/BGR.

При наличии SWD доступны ELF-символы и `portaos_status`:

| Значение | Состояние |
|---|---|
| 1 | Вход в приложение |
| 2 | Clock/SysTick готовы; начинается LCD init |
| 3 | LCD ответил; начинается рисование |
| `0x100` | Передачи GUI завершены |
| `0x101` | Передачи цветовых полос завершены |
| `0x102` | Начинается цикл теста входов; аппаратный успех этим не подтверждается |
| `0x103` | Экран cache probe передан на LCD, хэши двух окон совпали |
| `0xe001` | M0APP неожиданно не в reset |
| `0xe002` | Нулевой/полностью единичный LCD status |
| `0xe003` | PLL1 не захватил частоту за ограниченное число попыток |
| `0xe004` | Отказ создания GUI/font/buffer |
| `0xe005` | Отказ Display refresh |
| `0xe006` | Переполнение очереди входов; тест остановлен |
| `0xe007` | Отказ передачи события в Lacon |
| `0xe008` | Счётчик циклов DWT не запустился |
| `0xe009` | XIP: неожиданный ROM clock tree или неактивный SPIFI memory mode |
| `0xe00a` | XIP: readback настройки SPIFI не совпал с записанным |
| `0xe00b` | Cache probe: хэши cached/uncached не совпали; результат виден на LCD |
| `0xf0000000 OR IPSR` | Fault/неожиданное исключение |

UART/USB console не реализована. Ошибки libc I/O возвращают отказ, а не фиктивный
успех. Ошибки заканчиваются остановкой; повторить тест можно через reset.

## Происхождение и reference

Mayhem reference: `../portapack-mayhem.strijar`, commit `fd78b3b159f108d866931038dfdb2c6832ea447f`.
Текущий HackRF reference: `../portapack-mayhem.strijar/hackrf`, commit
`b80cddb56bbfd01c9a951dc5000826b53f463767`. Отдельного `../hackrf` здесь нет;
в предыдущих итерациях использовался commit `13dacd81e6c97f5b07928ed4362846c40d6a4f7f`.

- [Mayhem portapack_hal.hpp](../portapack-mayhem.strijar/firmware/common/portapack_hal.hpp),
  [gpio.hpp](../portapack-mayhem.strijar/firmware/common/gpio.hpp) и
  [board.cpp](../portapack-mayhem.strijar/firmware/chibios-portapack/boards/PORTAPACK_APPLICATION/board.cpp):
  pin mapping и SCU; [gpio.cpp](../portapack-mayhem.strijar/firmware/common/gpio.cpp) — VAA polarity.
- [portapack_io.hpp](../portapack-mayhem.strijar/firmware/common/portapack_io.hpp) и
  [portapack_io.cpp](../portapack-mayhem.strijar/firmware/common/portapack_io.cpp):
  MCU GPIO3[8:15] ↔ CPLD ↔ 16-bit LCD bus; IO_STBX=P2_0, ADDR=P2_1,
  RDX=P2_4, WRX=P2_9, DIR=P2_13. Старший байт защёлкивается по падающему WRX.
- [lcd_ili9341.cpp](../portapack-mayhem.strijar/firmware/common/lcd_ili9341.cpp):
  reset 1/10/120 ms, `lcd_init_pp`, 240×320, COLMOD=0x55, MADCTL=0xd8,
  Sleep Out 120 ms, CASET/PASET/RAMWR и TN/IPS gamma. Ветка 320×480 не переносилась.
- [H4M top.vhd](../portapack-mayhem.strijar/hardware/portapack_h4m/CPLD/AG256SL100/top.vhd):
  IO register bits 0 reset LCD, 1 reset audio, 2 SYSOFF, 6 REF_EN, 7 backlight.
  SYSOFF сохраняется равным 0; отдельного GPIO удержания питания не предполагается.
- [H4M Power_Switch_Schematic.pdf](../portapack-mayhem.strijar/hardware/portapack_h4m/Power_Switch_Schematic.pdf):
  BQ24075/MAX17055; схема просмотрена визуально. Ревизия реальной платы не подтверждена.
- [HackRF memory map](../portapack-mayhem.strijar/hackrf/firmware/common/LPC4320_M4_memory.ld),
  [DFU build](../portapack-mayhem.strijar/hackrf/firmware/hackrf-common.cmake),
  [DFU header](../portapack-mayhem.strijar/hackrf/firmware/dfu.py),
  [linker с data LMA](../portapack-mayhem.strijar/hackrf/firmware/libopencm3/lib/lpc43xx/m4/libopencm3_lpc43xx.ld):
  банки и упаковка; соседний `ram_only.ld` для загрузки ELF не использован.
- [libopencm3 LPC43xx register headers](../portapack-mayhem.strijar/hackrf/firmware/libopencm3/include/libopencm3/lpc43xx/memorymap.h)
  и соседние `cgu.h`, `ccu.h`, `rgu.h`, `creg.h`, `gpio.h`, `scu.h`: адреса и поля.
- [NXP UM10503 rev. 2.4](https://community.nxp.com/pwmxy87654/attachments/pwmxy87654/lpc/35170/1/UM10503.pdf):
  таблица 10 — SRAM; §5.3 — ROM header/USB boot/shadow mapping; §11.4.8 — ETB.
  ETBCFG=1 открывает последние 16 KiB для AHB. XIP-окна 0x14000000/0x80000000
  в первом образе не используются.

Аппаратные подсистемы Mayhem не импортированы. В `boards/h4m/lcd.cpp` сохранены
copyright и GPL-2.0-or-later notice заимствованной последовательности/логики;
текст GPL v2 находится в [licenses/GPL-2.0.txt](licenses/GPL-2.0.txt).
Lacon и шрифт сохраняют свои notices в submodule, включая
[OFL](lacon/examples/bitmap_font/OFL-Montserrat.txt) и
[Font Awesome](lacon/examples/bitmap_font/LICENSE-FontAwesome5.txt).
Общая лицензия нового проекта не выбиралась.

## Локальные контрольные сборки

Build-каталоги игнорируются Git. Сохранённые в них исторические DFU — локальные
артефакты, не отдельные targets и не обязательные зависимости проекта.
Для последнего A/B использован build-scrollbar-baseline: текущие исходники,
но object_scroll.cpp взят из dbb54c8. Временный baseline.cmake через deferred
замену SOURCES сохраняет порядок файлов; настройки clock/IPS/оптимизации равны
основной сборке. Он не меняет исходники submodule.

Контрольный input ELF/BIN/DFU: 107064/67376/67616, text/rodata 66952;
остальные секции как у текущего input. CRC B4680C67 против F3C918A4 у текущего.
Для существующей локальной контрольной сборки:


Эти файлы не входят в checkout. Для повторного создания контрольной сборки нужны
этот исходник из dbb54c8 и отдельный CMake override только для него; обычный
checkout всегда собирает текущую закреплённую ревизию Lacon.

## Следующий минимальный шаг

Выполнить ручной XIP-тест ниже. Для RAM подтверждены Next/Previous на каждый
щелчок, удержание Select и быстрые вращения. Первый XIP загрузился, но
владелец сообщил о сильном замедлении; следующий шаг — тест fast SPIFI.
SD loader, SDK/ABI, DSP/IPC и запуск M0 core не входят в текущий этап.

## XIP: первый запуск из SPI Flash

`portaos_input_xip` — тот же экран входов, но код, константы и векторы находятся
в cached SPIFI window 0x14000000. В Flash по offset 0 лежат MSP и Thumb reset
vector. Headerless ROM boot описан в [NXP UM10503 §5.3.6.4](https://community.nxp.com/pwmxy87654/attachments/pwmxy87654/lpc/22545/1/UM10503.pdf).
Boot ROM настраивает SPIFI и читает начальные векторы через 0x80000000;
reset vector переводит исполнение на cached адрес. DFU header/suffix этому BIN
не добавляются; RAM DFU packer такой адрес reset отклоняет.

Startup устанавливает M4MEMMAP и VTOR в 0x14000000, удерживает M0APP reset,
включает FPU, копирует data из Flash в SRAM1 и функцию настройки SPIFI
в SRAM0, очищает bss и вызывает
конструкторы через существующий runtime. В memory-режиме до C++ заполняется
резерв стека. Полного framebuffer нет; аппаратные адаптеры остаются в PortaOS.

В XIP нельзя выключать PLL1, питающий SPIFI. Поэтому RAM-последовательность
настройки clocks исключена из XIP target. Сохраняются настройки ROM:
IRC ×24 → PLL1 288 MHz, IDIVC /3 → M4 96 MHz, IDIVB /9 → SPIFI 32 MHz.
Чтением регистров проверяются источник, делители, PLL lock и SPIFI MCINIT.
Неожиданные настройки дают e009 до LCD; fallback ROM 18 MHz пока не поддержан.
Первый образ с сохранением ROM-настроек загрузился, но владелец сообщил о
сильном замедлении и P, не помещающемся в строке. Точные значения пока неизвестны.

Теперь `PORTAOS_XIP_FAST_SPIFI=ON` (по умолчанию) применяет настройки
Mayhem configure_spifi: SCU P3_3..P3_8 = 0xf3, SPIFI CTRL = 0x6001ffff
(prefetch, длинный timeout, sampling falling edge/feedback), IDIVB /3 → 96 MHz.
Перенастройка выполняется из `.ramfunc` в SRAM0 при отключённых IRQ, после
проверки ROM clock tree и включения SCU clock. Функция с literal pool занимает
100 байт, не вызывает Flash-код. DSB/ISB окружают перенастройку; readback
CTRL/IDIVB проверяется (e00a при несовпадении). PLL1 и M4 clock не меняются.
SPIFI не сбрасывается, CMD/MCMD и Flash status registers не переписываются.
Никаких erase/program команд в PortaOS нет. Владелец сообщил для fast-образа S104/O141/F16 и D73/L67/P73 ms.
Сумма S/O/F около 261 ms; тип события (press/release) не уточнён.
L/P и D уже входят в O и S, повторно к сумме не добавляются.
Без численной ROM-серии эффект одной настройки SPIFI не вычисляем.

Заимствованные настройки и порядок операций — из Mayhem board.cpp, лицензия
этого файла Apache-2.0. Notices сохранены в [spifi.cpp](platform/lpc4320/spifi.cpp),
полный текст — [Apache-2.0.txt](licenses/Apache-2.0.txt). Общая лицензия PortaOS
не выбиралась; Lacon не менялся.

### Сборка


Опция по умолчанию OFF; при ON обязательна частота input 96 MHz.
Существующие RAM targets продолжают создавать BIN/DFU; XIP создаёт ELF/BIN/MAP,
без DFU. XIP validator проверяет размер ≤1 MiB, MSP и все 79 handler vectors.
Не добавлен формат образа приложения или будущий SDK.

Для отдельного измерения памяти:


Для A/B с ROM-настройками, но с читаемым P в ms:


ROM-вариант ELF/BIN: 104928/67616 байт, `.ramfunc` отсутствует. Первоначальный
аппаратный замер относился к ROM-варианту со старой строкой P в us.

### Бюджет памяти GCC 15.2.1

TN, 96 MHz M4, fast render ON; размеры в байтах:

| Артефакт/секция | RAM timing | XIP timing | XIP memory |
|---|---:|---:|---:|
| ELF | 104692 | 109192 | 109552 |
| BIN | 67600 | 67776 | 67864 |
| DFU | 68128 | — | — |
| `.vectors` | 320, SRAM0 | 320, Flash | 320, Flash |
| `.text` + rodata | 67176, SRAM0 | 67248, Flash | 67340, Flash |
| `.ramfunc`, SRAM0; LMA в Flash | 0 | 100 | 100 |
| `.ARM.exidx` | 8, SRAM0 | 8, Flash | 8, Flash |
| `.data`, SRAM1; LMA в образе | 96 | 96 | 96 |
| `.bss`, SRAM1 | 4040 | 4040 | 4048 |
| `.heap`, SRAM1 | 16384 | 16384 | 16384 |
| `.stack`, SRAM1 | 8192 | 8192 | 8192 |
| SRAM0, включая ROM DFU padding | 68096 | 100 | 100 |
| SRAM1 с резервами | 28712 | 28712 | 28720 |
| Flash, из 1048576 | 0 для RAM-образа | 67776 | 67864 |

SRAM0 0x10000000..0x10018000 занята на 100 байт в fast XIP. SRAM1 остаётся
0x10080000..0x1008a000; промежуток heap–stack 12248/12240 байт (timing/memory).
Три AHB/ETB банка не используются. Heap/stack резервы не сокращены по
предыдущим аппаратным показаниям: XIP может изменить глубину/время обработки IRQ.

### Ручная запись и восстановление

**Запись через hackrf_spiflash стирает всю SPI Flash, включая Mayhem.**
Команды выполняет владелец. До записи сохранить полный backup и иметь
проверенный DFU firmware для своей ранней HackRF One, предоставляющий USB API
hackrf_spiflash. PortaOS этот USB API не реализует. ROM DFU позволяет загрузить
такой firmware в RAM для восстановления после неудачного XIP boot.

Начать из штатного Mayhem в HackRF mode либо из проверенного HackRF USB firmware.
При нескольких устройствах добавить `-d SERIAL` ко всем hackrf_spiflash командам.
Ниже — синтаксис установленного локально hackrf_spiflash (проверен через -h):


Затем обычный reset без кнопки DFU. Ожидается экран входов; проверить Select,
направления, каждый щелчок и быстрые вращения. Образ memory записывается так же,
но путь `build-xip-memory/portaos_input_xip.bin`, длина readback 67864 байта.
Размеры readback надо обновлять при изменении BIN.

В новых версиях hackrf_spiflash может быть проверка совместимости по HackRF USB
metadata, которой у PortaOS нет. Локальный reference поддерживает `-i` для её
явного отключения, установленная утилита такого ключа не имеет. Использовать
`-i` только если он есть в `hackrf_spiflash -h` и выбран именно pre-r6 HackRF One.

Если XIP не загрузился или нужен возврат Mayhem: войти кнопками в ROM DFU,
вручную загрузить проверенный HackRF USB DFU в RAM и восстановить backup.
`/path/to/known-good-hackrf-one.dfu` ниже — путь владельца, не файл PortaOS:


После успешного сравнения — reset. Чтобы временно вернуться к RAM-тесту PortaOS,
можно вместо этого загрузить `build-xip/portaos_input_test.dfu` через ROM DFU;
это не восстанавливает Flash. Сначала полезно записать RAM S/O/F для Select
press/release и обычного поворота; после XIP boot повторить те же действия.
Сравнивать только одну версию/настройки, и отдельно сверить memory ON.
Не считать прежние RAM показатели подтверждением XIP. Более медленный SPIFI
может изменить задержку IRQ и частоту обслуживания входов — это часть теста.

### Выполненные программные проверки и reference

Обе XIP-сборки собраны без предупреждений. Проверены ELF VMA/LMA, startup,
копирование data/очистка bss, векторы и сохранение clock tree по disassembly.
Пробные линковки с уменьшенной Flash и увеличенным heap отклонены linker ASSERT.
RAM BIN всех трёх targets побитно совпали с предыдущими GCC 15.2.1 образами.
9 host-тестов, 3 DFU-теста и 3 XIP-теста прошли, DFU CRC корректны.
В том числе проверена XIP-строка P=1006 ms, ранее это было бы 1006000 us.
ROM boot и fast XIP аппаратно подтверждены; численные времена fast XIP
приведены выше. Пики памяти XIP ещё не получены. Flash агентом не записывалась.

- [Mayhem portapack.cpp](../portapack-mayhem.strijar/firmware/application/portapack.cpp):
  boot clock tree; [board.cpp __early_init](../portapack-mayhem.strijar/firmware/chibios-portapack/boards/PORTAPACK_APPLICATION/board.cpp)
  описывает те же настройки ROM. Настройки configure_spifi адаптированы в отдельной SRAM-функции PortaOS.
- [memory_map.hpp](../portapack-mayhem.strijar/firmware/common/memory_map.hpp) и
  [lpc43xx.inc](../portapack-mayhem.strijar/firmware/chibios-portapack/os/hal/platforms/LPC43xx/lpc43xx.inc):
  cached/uncached SPIFI windows; [HackRF LPC4320 map](../portapack-mayhem.strijar/hackrf/firmware/common/LPC4320_M4_memory.ld):
  1 MiB Flash и SRAM banks.
- [cgu.h](../portapack-mayhem.strijar/hackrf/firmware/libopencm3/include/libopencm3/lpc43xx/cgu.h),
  [spifi.h](../portapack-mayhem.strijar/hackrf/firmware/libopencm3/include/libopencm3/lpc43xx/spifi.h):
  адреса/поля проверок clocks и MCINIT.
- [hackrf_spiflash.c](../portapack-mayhem.strijar/hackrf/host/hackrf-tools/src/hackrf_spiflash.c):
  backup/readback, full-chip erase перед записью и флаг совместимости новых версий.
- [xip.ld](platform/lpc4320/xip.ld), [startup.S](platform/lpc4320/startup.S),
  [platform.cpp](platform/lpc4320/platform.cpp): реализация PortaOS; Lacon не менялся.


## Проверка CLIMIT и cached/uncached

Проверка ELF текущего fast-образа: reset 0x14000141, GUI и bitmap шрифта
находятся в cached window 0x14000000. M4MEMMAP/VTOR также указывают туда.
Uncached window — 0x80000000, согласно Mayhem lpc43xx.inc/memory_map.hpp.
Сам выбор окна не исключает ограничение аппаратного кэша через CLIMIT.

[UM10503 §23.6.5](https://community.nxp.com/pwmxy87654/attachments/pwmxy87654/lpc/22545/1/UM10503.pdf)
определяет CLIMIT (0x40003010) как верхнюю границу кэшируемых смещений,
отсчитываемых от начала Flash. Reset value — 0x08000000. При L=0 кэшируемой
области нет; при L≥0x00100000 покрыта вся наша 1 MiB Flash. Значение после
ROM boot зависит от варианта запуска. Владелец сообщил L=10000000; это
значение не ограничивает нашу Flash. В этом тесте CLIMIT только читается.


После сравнения — обычный reset. Это статический экран вместо теста входов;
кнопки не обрабатываются. Режим имеет приоритет над memory diagnostics.
Он показывает:

| Поле | Смысл |
|---|---|
| L | CLIMIT, 8 hex цифр, без префикса 0x |
| T | SPIFI CTRL, 8 hex цифр; после fast setup ожидается 6001FFFF |
| M | SPIFI MCMD, 8 hex цифр — команда чтения, оставленная ROM |
| C | cached: 4096 чтений 32-bit, время в us |
| U | uncached: тот же цикл и адреса внутри Flash, время в us |
| Data | совпадение 32-bit FNV-хэшей данных двух серий |

Тест исполняется из SRAM0 до включения input IRQ. Оба измерения вызывают
одну функцию: прогрев первых 16 слов, затем 4096 volatile чтений по кругу
из этих 64 байт; время DWT включает цикл/хэш и barriers. Вначале читается
cached 0x14000000, затем uncached 0x80000000. Источник — начало нашего образа,
новых массивов Flash/RAM для теста не добавлено. Регистры снимаются до чтений.
Измерение проверяет повторные **data loads** небольшого блока; оно не является
измерением промахов instruction cache или скорости всего GUI. Совпадение
хэшей не является исчерпывающим тестом целостности всей Flash. C≈U само по себе
не доказывает отключённый кэш: результат нужно читать вместе с L/T/M.

Для контрольной сборки с настройками ROM и тем же probe:


В fast probe ELF/BIN **100816/63672 B**. Размещение:
Flash `.vectors` 320, `.text`/rodata 62984, `.ARM.exidx` 8;
SRAM0 `.ramfunc` 260 B (также LMA во Flash); SRAM1 `.data` 96 (LMA Flash),
`.bss` 3904, heap 16384, stack 8192 — всего **28576 B** с резервами.
AHB/ETB не используются. Меньший размер относительно input test связан
с отсутствием Group/Button/очереди входов в этом статическом экране.

Проверены обе сборки, векторы, SRAM VMA/LMA и disassembly: измерительный цикл,
его литералы и вызовы остаются в SRAM. Девять host-тестов проходят, включая
ширину hex-строк и времён probe. Аппаратный замер владельца:
L=10000000, T=2009FFFF, M=EB130000, C=426 us, U=426 us, Data: same.
Вариант образа уточняется: локальный build-xip-cache имеет FAST=ON,
его SRAM-функция записывает и проверяет T=6001FFFF до включения LCD.
Поэтому считать этот замер подтверждением fast-настроек пока нельзя.
Reference регистров: [spifi.h](../portapack-mayhem.strijar/hackrf/firmware/libopencm3/include/libopencm3/lpc43xx/spifi.h).
Реализация: [spifi_probe.cpp](platform/lpc4320/spifi_probe.cpp),
[cache_test.cpp](system/cache_test.cpp). Следующий шаг — уточнить записанный
вариант и сравнить readback с BIN командами выше; GUI остаётся в Flash.

### Если readback возвращает Pipe error

Владелец получил `hackrf_spiflash_read() failed: Pipe error (-1000)`
на запросе 63672 B; совпадение Flash с BIN пока не проверено.
В локальном HackRF reference host делит чтение на блоки до 256 B,
а firmware допускает неполный последний блок, поэтому некратность
63672 размеру страницы сама по себе не объясняет отказ.
Reference: [host read loop](../portapack-mayhem.strijar/hackrf/host/hackrf-tools/src/hackrf_spiflash.c),
[USB read handler](../portapack-mayhem.strijar/hackrf/firmware/hackrf_usb/usb_api_spiflash.c).

После запуска HackRF USB firmware в RAM, без reset в PortaOS:


Нужны оба вывода. Если уже первый блок даёт Pipe error, увеличение длины
или её округление не устранит причину; сначала проверить активную USB
прошивку и совместимость host/firmware. PortaOS не реализует HackRF USB API.

Получен ответ устройства: HackRF One, firmware c95f6035/API 1.13,
libhackrf 0.5 (version unknown). Чтение 256 B вывело Reading без сообщения
об ошибке; размер файла и exit status пока не сообщены. Следующий тест:


Это проверяет readback целыми страницами; причина отказа неполного чтения
пока не установлена. Команды только читают Flash.

## XIP: сравнение горячего кода в SRAM0

Уточнение аппаратных результатов: файл 63544 B соответствовал ROM probe.
После смены образа владелец подтвердил T=6001FFFF; L=10000000,
M=EB130000, C=U=426 us, Data: same остались прежними. Fast CTRL теперь
подтверждён. Чтение 65536 B прошло; предыдущий отказ 63672 B пока не объяснён.
Равенство C/U не измеряет стоимость исполнения GUI из Flash.

Опция PORTAOS_XIP_RAM_HOT_CODE=ON переносит только .text пяти объектов
Lacon: bitmap_font, draw_blend_rgb565, style, object_style, object_layout.
Четыре из них уже выбраны измерениями для -O2 в cmake/lacon-speed.cmake;
layout добавлен для сравнения L. Константы, bitmap шрифта, оставшийся GUI
и системный код остаются во Flash. Это эксперимент с размещением, не
утверждение о причине задержек и не подтверждённое ускорение.
Lacon не изменён; выбор делает сгенерированный CMake linker script.
Startup копирует .ramfunc до C++ и при FAST_SPIFI=OFF тоже.


После успешного сравнения — reset и замеры S/O/F, D/L/P отдельно при
нажатии/отпускании Select. Это снова экран входов, а не статический probe.
Для контрольного input использовать build-xip/portaos_input_xip.bin с
RAM_HOT_CODE=OFF, FAST_SPIFI=ON, CACHE_DIAGNOSTICS=OFF. Оба BIN — XIP,
не DFU. Размеры readback актуальны только для указанных сборок; округлять
длину чтения вверх до 256 B, сравнивать ровно размер BIN.

GCC 15.2.1 ELF/BIN: **113844/68168 B**. Размещение:

| Банк | Секции | Байты |
|---|---|---:|
| Flash | vectors / text+rodata / exidx | 320 / 59376 / 8 |
| SRAM0 | ramfunc (копия из Flash) | 8368 |
| SRAM1 | data / bss / heap / stack | 96 / 4040 / 16384 / 8192 |

SRAM1 с резервами 28712 B; Flash также хранит загрузочные копии ramfunc/data.
AHB/ETB не используются. ASSERT границ банков сохранены; ELF проверен:
bitmap_glyph=100005D4, blend_glyph=10000DB0, update_layout=10001F70;
glyph_bitmap=1400A0C4, reset=14000141 (Thumb). Векторы остаются во Flash.
Проверены FAST ON/OFF и копирование startup, 9 host-, 3 DFU-, 3 XIP-теста;
RAM input BIN совпадает с прежним. Владелец подтвердил D5/L3/P13 и S15/O16/F11 ms; press/release не уточнён.

Изменены CMakeLists.txt, platform/lpc4320/xip.ld, platform/lpc4320/startup.S,
README.md, TODO.md, BRINGUP.md. Карта банков сверена с локальными
[Mayhem memory_map.hpp](../portapack-mayhem.strijar/firmware/common/memory_map.hpp)
и [HackRF linker map](../portapack-mayhem.strijar/hackrf/firmware/common/LPC4320_M4_memory.ld).

## DMR Voice: первый M4 payload

По следующему указанию владельца начат этап 1 TODO_DMR. Платформа M0/200 MHz,
hello/Exit/restart подтверждена владельцем **на предыдущей сборке**. Новая
сборка ниже пока проверена только программно. Она добавляет настоящий
AMBE decoder/FEC на M4 и Lacon GUI/Exit на M0, без RF и аудио.

### Сборка и ручная загрузка

```sh
export PATH=$HOME/toolchain/xpack-arm-none-eabi-gcc-15.2.1-1.1/bin:$PATH
cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=cmake/arm-none-eabi.cmake \
  -DCMAKE_C_FLAGS= -DCMAKE_CXX_FLAGS= -DCMAKE_ASM_FLAGS= \
  -DPython3_EXECUTABLE=/usr/bin/python3.11 -DPORTAOS_MEMORY_DIAGNOSTICS=OFF
cmake --build build -j4
cmake --build build/host -j4
ctest --test-dir build/host --output-on-failure
python3.11 tools/test_dmr_decoder.py
```

Для записи XIP владелец входит в ROM DFU и сначала загружает свою проверенную
HackRF USB firmware в RAM (заменить путь ниже своим), затем записывает Flash:

```sh
dfu-util --device 1fc9:000c --alt 0 --download /path/to/known-good-hackrf-one.dfu
hackrf_spiflash -i -w build/portaos.bin
```

`portaos.bin` не подавать в dfu-util. Автоматической прошивки Flash/CPLD или
записи SD не выполнялось. На SD скопировать новые `build/apps/hello.app` и
`build/apps/dmr_voice.app`. После штатного reset открыть DMR:

1. `M4 AMBE: PCM OK`, `6 frames / 960 samples`, `FNV: 77FD6BAD`.
2. Exit → `APP returned 42`, затем повторный DMR с тем же результатом.
3. Hello → `M4 link OK`, Exit → 42.

Это проверяет LPC4320 mailbox/Stop/park, которые не эмулируются одиночным
Cortex-M4 QEMU. Результат на устройстве ещё не подтверждён.

### Артефакты и банки

| Файл | Размер, B |
|---|---:|
| `build/portaos.bin` | 131040 |
| `build/portaos.elf` (M0) | 186888 |
| `build/portaos_m4.elf` | 12100 |
| `build/apps/hello.app` | 1524 |
| `build/apps/dmr_voice.app` | 65192 |
| `build/apps/dmr_voice/dmr.elf` (M0) | 37904 |
| `build/apps/dmr_voice/dsp.elf` (M4) | 80872 |

| Банк/адрес | Секции/резерв, B |
|---|---|
| Flash M4 `0x14000000` | vectors 320, text 2568, build-id 36, exidx 8; LMA ramfunc 220 |
| Flash M0 `0x14004000` | vectors 192, text 114328, build-id 36, exidx 8, init_array 4; LMA data 88 |
| AHB0 `0x20000000..0x20008000` | M0 data 88, bss 4128, heap 16384, MSP 8192; промежуток heap–stack 3976 |
| AHB1 `0x20008000..0x2000c000` | DMR M0 code 944; data/bss 0; GUI объекты используют M0 heap |
| ETB `0x2000c000..0x2000e000` | M0 app PSP 8192 |
| ETB `0x2000e000..0x20010000` | mailbox reserve 256, M4 bss 24 от `0x2000e100`, M4 MSP 4096 от `0x2000f000` |
| SRAM0 `0x10000000..0x10018000` | M4 DMR code/rodata 64136; заменяет временный clock ramfunc после boot |
| SRAM1 `0x10080000..0x1008a000` | M4 DMR data 0, bss 2048; PSP 8192 от `0x10088000`; свободно до PSP 30720 |

Linker ASSERT контролируют границы/стек; DSP ELF проверяется на неопакованные
секции, undefined symbols и relocations. Исключения/RTTI не используются в
freestanding DSP payload; его linker отбрасывает unwind metadata libc/libgcc.
Lacon настройки не менялись. Здесь нет измерений пиков стека/времени на железе.

### Что изменилось и что проверено

- `apps/dmr_voice/`: M0 GUI, M4 payload, build/linker, реальные Mayhem decoder/FEC,
  фиксированные frames, provenance и контракт контейнера/lifecycle.
- `CMakeLists.txt`, `tools/m4_identity.py`, `tools/check_dual_core.py`: сборка apps,
  M4 build-id включён в M0 и проверяется при старте/сборке.
- `storage/app_image.*`, `tools/app_pack.py`: v2 header 52 B, M4 segments и PSP;
  ABI остаётся 2. Старые контейнеры/build-id отвергаются до mapping.
- `platform/lpc4320/{boot_m4.cpp,platform_m0.cpp,core_link.hpp,m4_payload.hpp}`,
  `system/{dsp_abi.hpp,app_abi.hpp,sd_browser.cpp}`: Start/Stop/park/generation,
  M4 PSP bridge, таймаут без повторного использования app RAM.
- `platform/lpc4320/{startup.S,startup_m0.S,boot_trace.*}`, `system/main.cpp`:
  удалены временные stage-пробы штатного boot; фатальная LED-индикация и
  выключение LED при входе в браузер сохранены для отладки без SWD.
- `tools/test_app*`, `tools/test_dmr_fec.cpp`, `tools/host-tests/CMakeLists.txt`,
  `tools/test_dmr_decoder.py`, `tools/dmr_oracle/`: проверки контейнера, загрузки,
  FEC и настоящего M4 decoder/payload.
- README/TODO/TODO_DMR/BRINGUP обновлены. Lacon submodule и Mayhem не изменены.

Все 19 host-тестов проходят. Загрузка v2 проверена на FAT16/FAT32, включая
M4 code/BSS, оба CRC прохода, изменение SD после validation, readback,
неверные банки/стек/ядро/build-id. FEC тест исправляет до трёх ошибок A,
отвергает четыре, проверяет B и незащищённый C.
QEMU даёт побитно тот же PCM, что исходный Mayhem: 6 кадров / 960 samples,
повторный reset; реальный dsp_entry через PSP bridge проходит Stop, раннюю
отмену и повторный вход. Проверяются восстановленные CONTROL/MSP/PSP.
ARM-сборка проверяет vectors, ISA/ABI, clock ramfunc без Flash calls,
582 M0 imports и связь двух build-id.

### Reference и ограничения

Происхождение каждой импортированной части, лицензии, исходные JSON и PCM
эталон — [apps/dmr_voice/SOURCES.md](apps/dmr_voice/SOURCES.md).
Контракт и точные поля — [CONTAINER.md](apps/dmr_voice/CONTAINER.md).
Локальные аппаратные reference прежние:
[clock manager](../portapack-mayhem.strijar/firmware/application/clock_manager.cpp),
[core control](../portapack-mayhem.strijar/firmware/application/core_control.cpp),
[CREG events/CGU](../portapack-mayhem.strijar/firmware/common/lpc43xx_cpp.hpp),
[GPIO/LED](../portapack-mayhem.strijar/firmware/common/gpio.hpp),
[board/remap](../portapack-mayhem.strijar/firmware/chibios-portapack/boards/PORTAPACK_APPLICATION/board.cpp).
M4 bridge ссылается на локальные ChibiOS ARMCMx `chcore_v7m.c`, `crt0.c`, `nvic.h`;
реализация PortaOS не включает RTOS.

Текущий DSP не владеет DMA/IRQ/I2S/RF и не меняет clocks; общий GPIO/control
latch и GUI принадлежат M0. Остановка кооперативна, timeout/fault фатален.
Статус PCM публикуется однократно, потокового snapshot ещё нет. Это проверка
переноса на фиксированных данных, не полноценный приёмник и не подтверждение
разборчивости речи. Следующий шаг после аппаратного PCM/Exit/restart —
определение H4M кодека и I2S output, затем непрерывный подтверждённый речевой набор.

## Временная загрузка без CRC и устранение лишних чтений

Владелец подтвердил DMR PCM OK / Exit 42 / повторный вход / hello; сообщил
около 15 секунд до окна. По его запросу `PORTAOS_APP_VERIFY` временно OFF:
после разбора metadata сразу загружается payload, без предварительного полного
чтения, CRC payload и RAM readback. Границы, entry/стеки, build-id и ошибки I/O
проверяются; BSS обнуляется. Полная проверка доступна с опцией ON.

Дополнительно `Fat::load` переиспользует имеющийся буфер сектора: прежние
128-байтные запросы загрузчика повторно читали 512 B с SD. Регрессия на настоящем
loader/FAT пути: для 1317 B было 32 чтения данных, стало 6 с двумя проходами
или 3 с одним. Кэш инвалидируется при close/open/mount/list и перед неудачным
I/O. Добавлено одно 32-битное поле, дополнительного секторного буфера нет.
Локальный reference того же подхода:
[FatFs move_window](../portapack-mayhem.strijar/firmware/chibios-portapack/ext/fatfs/src/ff.c).
Аппаратные регистры/SD clocks и Lacon не менялись.

```sh
cmake -S . -B build -DPORTAOS_APP_VERIFY=OFF
cmake --build build -j4
# Владелец, после загрузки проверенной HackRF USB firmware через ROM DFU:
hackrf_spiflash -i -w build/portaos.bin
# Вернуть полную проверку: cmake -S . -B build -DPORTAOS_APP_VERIFY=ON
```

DFU-команда остаётся приведённой выше; XIP BIN нельзя подавать в dfu-util.
Обновить на SD оба apps из новой сборки из-за build-id.
BIN 131152 B; ELF M0/M4 186892/12100 B; hello.app 1524 B,
dmr_voice.app 65192 B. M0 Flash text 114440 B; остальные секции/банки и
M4 payload как в таблице предыдущей итерации. Дополнительные 4 B Fat находятся
в динамическом объекте, статические data/bss и резервы не выросли.

Изменены `CMakeLists.txt`, `storage/{fat,app_image,app_load}.{cpp,hpp}`,
`system/sd_browser.cpp`, `tools/test_app_load.{cpp,py}`, README/TODO/TODO_DMR,
CONTAINER и этот отчёт. 19 host-тестов проходят; проверены оба режима,
пропуск неверного CRC только в быстром режиме, ошибки I/O/map/build-id,
копирование/BSS для M0/M4 и число физических чтений на FAT16/FAT32.
ARM-сборка и проверки ELF/imports проходят. Следующий шаг — проверить запуск
DMR на устройстве; точное ускорение пока не измерено.

## Start DSP после первого показа окна

Владелец подтвердил загрузку за 2 секунды, сообщил медленную отрисовку и
попросил запускать M4 после окна. DMR теперь создаёт виджеты, выполняет первый
синхронный gui.pump/refresh, затем вызывает Context::dsp_start(dsp_cookie).
Loader предоставляет одноразовый Start с проверенными metadata и по-прежнему
выполняет Stop/park при возврате app. ABI остаётся 2, оба apps пересобраны.
После decode M4 использует WFE; Stop публикуется M0 перед DSB/SEV, событие
между проверкой условия и WFE не теряется. Убраны непрерывные обращения M4
к resident Flash в ожидании. Их влияние на отрисовку — гипотеза, не аппаратный замер.

Изменены `system/{app_abi.hpp,sd_browser.cpp}`, `apps/dmr_voice/{main.cpp,dsp.cpp}`,
`tools/test_dmr_gui.cpp`, host CMake и документы. Новый host-тест использует
настоящий DMR GUI и Display: Start только после завершения первой отрисовки,
при ошибке flush Start не вызывается. Предыдущие 19 тестов и PCM/PSP QEMU
проходят. Межъядерный WFE/SEV и скорость LCD проверяются владельцем.
Reference: синхронный [Display](lacon/src/display/display.cpp),
[M0 Stop/SEV](platform/lpc4320/platform_m0.cpp),
[Mayhem core control](../portapack-mayhem.strijar/firmware/application/core_control.cpp).

```sh
cmake --build build -j4
# Владелец, с проверенной HackRF USB firmware в RAM:
hackrf_spiflash -i -w build/portaos.bin
```

Порядок ROM DFU и команда dfu-util прежние, приведены выше. Обновить оба apps
на SD. BIN 131168 B, ELF M0/M4 191124/12100 B, hello.app 1524 B,
dmr_voice.app 65240 B; DMR M0 ELF 37952 B, M4 ELF 80872 B.
M0 Flash text 114456 B, DMR M0 code 992 B; остальные секции/банки без изменений
от предыдущей таблицы (M4 code 64136, BSS 2048, PSP 8192 B).
Следующий шаг — первый показ окна, PCM OK и Exit/restart на устройстве.

## Исправление зависания Exit после WFE

Владелец сообщил 2 секунды загрузки и зависание Exit с семью RX-вспышками.
Семь — общий fatal M0; по одному этому сигналу нельзя отличить e033 Stop
 timeout от других ошибок. Регрессия появилась после добавления WFE.
Заменено на DSB/WFI с прежним resident-контрактом IRQ1 enabled / PRIMASK=1:
M0 SEV фиксируется LPC4320 в M0APPTXEVENT и pending IRQ1 M4. Resident очищает
старый Start latch и pending **до ACK**, после которого M0 может отправить Stop.
Это исключает пустой цикл на pending Start и очистку нового Stop после ACK.

Изменены `apps/dmr_voice/dsp.cpp`, `platform/lpc4320/boot_m4.cpp`,
`tools/dmr_oracle/main.cpp` и документы. Reference:
[Mayhem m0apptxevent](../portapack-mayhem.strijar/firmware/common/lpc43xx_cpp.hpp),
[resident idle](platform/lpc4320/boot_m4.cpp).
QEMU проверяет pending IRQ1 между проверкой Stop и ожиданием, PRIMASK=1,
SEVONPEND=0; PCM/reset/PSP/повторный вход проходят. Старая WFE-версия этот
QEMU-тест тоже проходит: аппаратный LPC4320 CREG/TXEV сбой не воспроизведён.
Аппаратный Exit новой сборки пока не подтверждён.

```sh
cmake --build build -j4
# Владелец, с проверенной HackRF USB firmware в RAM:
hackrf_spiflash -i -w build/portaos.bin
```

ROM DFU/dfu-util — как выше. Обновить оба apps на SD: изменился M4 build-id,
а значит и связанный M0 build-id. BIN 131168 B, ELF M0/M4 191124/12100 B,
hello.app 1524 B, dmr_voice.app 65244 B, DSP ELF 80876 B.
M4 Flash text 2592 B; SRAM0 DSP code 64140 B; остальные секции и банки
из предыдущей таблицы не изменились. Загрузка с SD не менялась, ожидаемые
2 секунды не относятся к этой правке. Следующий шаг — Exit 42, повторный DMR
и hello на устройстве. SPI Flash/SD агентом не записывались.


### Результат владельца после исправления WFI

«Да, все работает. Повторный запуск тоже. Ничего не виснет».
Exit и повторный запуск подтверждены на устройстве; новых бинарников в этой
итерации не собирали. Размеры, банки и команды остаются указанными выше.
Изменены только README.md, TODO.md, TODO_DMR.md и этот отчёт.
Следующий шаг — определение аудиокодека H4M и I2S output по этапу 2.

## Первый аудиопуть DMR: codec control и I2S/GPDMA

Этап 2 начат после подтверждённого владельцем WFI/Exit/restart. **Новая аудио-
сборка пока проверена только программно.** M0 управляет кодеком, audio PLL,
pinmux/control latch и громкостью. M4 отправляет PCM через I2S0/GPDMA channel 2.
RF TX/RX, SGPIO и RF clocks не включались; Lacon/Mayhem не изменены.

### Проверка на устройстве

```sh
export PATH=$HOME/toolchain/xpack-arm-none-eabi-gcc-15.2.1-1.1/bin:$PATH
cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=cmake/arm-none-eabi.cmake \
  -DPython3_EXECUTABLE=/usr/bin/python3.11 -DPORTAOS_APP_VERIFY=OFF \
  -DPORTAOS_MEMORY_DIAGNOSTICS=OFF
cmake --build build -j4
cmake --build build/host -j4
ctest --test-dir build/host --output-on-failure
python3.11 tools/test_dmr_decoder.py
```

Как и раньше, запись выполняет владелец. Если нужна загрузка HackRF USB firmware
через ROM DFU, заменить путь своим проверенным DFU-образом:

```sh
dfu-util --device 1fc9:000c --alt 0 --download /path/to/known-good-hackrf-one.dfu
hackrf_spiflash -i -w build/portaos.bin
```

Сам `portaos.bin` — XIP, не DFU RAM-образ. Обновить **оба** apps на SD:
`build/apps/hello.app` и `build/apps/dmr_voice.app`, поскольку поменялись
контексты ABI 2 и build-id обоих ядер. Агент Flash/CPLD/SD не записывал.

В DMR ожидается `WM8731 / 24 kHz` либо `AK4951 / 24 kHz`. Кодек определяется
ответом I2C, для AK дополнительно readback interface register; отсутствующий
кодек не считается успехом. Сначала полностью выводится окно, потом
инициализируется кодек и вызывается M4 Start.

Ожидаемый звук: тон 1 кГц длительностью 100 мс, затем очень короткий тихий
AMBE-фрагмент (6 кадров, 120 мс). Это проверка аудиотракта, не речевая фраза.
Громкость по умолчанию 7/10 (-18 dB), 0 — mute. Replay повторяет тон/кадры
с новым generation/reset decoder. После окончания: `M4 AMBE: PCM OK` /
`Playback complete`. Проверить volume 0 и Replay, затем увеличить громкость,
Replay, Exit → 42, повторный вход и hello. Ошибки обнаружения, PLL, I2C,
DMA и timeout показываются как ошибки, а не как завершённое воспроизведение.

### Реализация и проверки

- M0: проверка WM8731 по reset-write ACK, AK4951 по ACK/readback регистра 5;
  output-only codec setup, PLL0AUDIO 12.288 MHz / IDIVD=2 → MCLK 6.144 MHz,
  I2S master stereo PCM16 24 kHz. Микрофон/ADC не включаются.
- M4: gain ×4 с насыщением, linear ×3, packed stereo. Предварительно заполненный
  буфер 2883 words, включая нулевой хвост. Тон использует тот же буфер.
- DMA one-shot channel 2, peripheral 10 / I2S0 DMAREQ2. Никаких app ISR/LLI.
  M4 SysTick временно будит masked WFI каждые 10 мс для контроля Stop/error/
  timeout 300 мс. Это SysTick M4, M0 input по-прежнему использует RITIMER.
- В конце DMA отключается, очищаются channel pointers/LLI/status, SysTick,
  восстанавливается DMAMUX. Если active не снимается, resident не публикует
  park и RAM не переиспользуется. Exit: M0 codec mute → Stop/park → codec
  reset/audio PLL off. Replay возможен только после park.
- 20 host-тестов проходят. Настоящий DMR GUI проверен на first flush → Start,
  отсутствие Start при ошибке flush/codec detection, volume/mute, Replay,
  отображение ошибки audio service и Exit.
- QEMU: raw PCM по-прежнему побитно совпадает с исходным Mayhem, FNV `77fd6bad`;
  gain/interpolation/stereo FNV `989ecbe5`. Реальный M4 audio service проверен
  с моделируемыми LPC-периферийными регистрами и настоящим SysTick/WFI:
  completion/error/timeout/cancel, очистка pointers, запрет park при stuck DMA.
  Эта модель не заменяет проверку физического I2S/кодека/слышимого звука.

### Размеры и банки

| Артефакт | Размер, B |
|---|---:|
| `build/portaos.bin` | 132856 |
| `build/portaos.elf` (M0) | 192176 |
| `build/portaos_m4.elf` | 12508 |
| `build/apps/hello.app` | 1524 |
| `build/apps/dmr_voice.app` | 66864 |
| DMR M0 ELF | 39892 |
| DMR M4 ELF | 81324 |

| Банк/адрес | Секции/резерв, B |
|---|---|
| Flash M4 `0x14000000` | vectors 320, text 3664, build-id 36, exidx 8; LMA ramfunc 220 |
| Flash M0 `0x14004000` | vectors 192, text 116140, build-id 36, exidx 8, init_array 4; LMA data 88 |
| AHB0 `0x20000000..0x20008000` | M0 data 88, bss 4136, heap 16384, MSP 8192; heap–stack gap 3968 |
| AHB1 `0x20008000..0x2000c000` | DMR M0 code 2244, data/bss 0; GUI использует M0 heap |
| ETB `0x2000c000..0x2000e000` | M0 app PSP 8192 |
| ETB upper | mailbox reserve 256, M4 bss 24 от `0x2000e100`, MSP 4096 от `0x2000f000` |
| SRAM0 `0x10000000..0x10018000` | DMR M4 code/rodata 64508 |
| SRAM1 `0x10080000..0x1008a000` | DMR M4 bss 13584 (decoder + общий tone/PCM buffer), PSP 8192 от `0x10088000` |

Стековые/временные замеры на устройстве не добавлялись; текущая компоновка
проверяется linker ASSERT и ELF validation. Непрерывный PCM ring/underrun и
длинная подтверждённая речь ещё не реализованы. Буфер первого воспроизведения
позже заменяется потоковым ring, а не наращивается для полной RF-записи.

### Файлы и reference

Новые: `boards/h4m/audio.{cpp,hpp}`, `platform/lpc4320/audio_m4.{cpp,hpp}`,
`tools/dmr_oracle/audio_hw.cpp`. Изменены `CMakeLists.txt`, `boards/h4m/lcd.*`
(audio reset bit с сохранением остальных latch bits), `boot_m4.cpp`,
`system/{app_abi.hpp,dsp_abi.hpp,sd_browser.cpp}`, `apps/dmr_voice/{main.cpp,dsp.cpp}`,
`tools/test_dmr_gui.cpp`, `tools/dmr_oracle/main.cpp`, `tools/test_dmr_decoder.py`
и README/TODO/TODO_DMR/CONTAINER/SOURCES/BRINGUP.

Точное происхождение и notices — [SOURCES.md](apps/dmr_voice/SOURCES.md).
Основные локальные аппаратные reference:
[WM8731](../portapack-mayhem.strijar/firmware/common/wm8731.cpp),
[AK4951](../portapack-mayhem.strijar/firmware/common/ak4951.cpp),
[audio](../portapack-mayhem.strijar/firmware/application/audio.cpp),
[audio PLL](../portapack-mayhem.strijar/firmware/application/clock_manager.cpp),
[I2S](../portapack-mayhem.strijar/firmware/common/i2s.hpp),
[DMR output](../portapack-mayhem.strijar/firmware/baseband/dmr/voice_output.cpp),
[GPDMA](../portapack-mayhem.strijar/firmware/common/gpdma.hpp),
[control latch](../portapack-mayhem.strijar/firmware/common/portapack_io.cpp),
[pin mux](../portapack-mayhem.strijar/firmware/chibios-portapack/boards/PORTAPACK_APPLICATION/board.cpp).
Следующий минимальный шаг — владелец подтверждает название кодека, звук,
volume/mute, Replay и Exit/restart. После этого — непрерывная речевая
последовательность и streaming PCM, прежде чем подключать RF.

## Исправление Audio DMA error и зависания Exit

Владелец сообщил `Audio DMA error`, зависание Exit без мигания RX,
название кодека «WM8732». Слышимый звук и успешный выход новой аудиоверсии
пока не подтверждены.

В исходниках обнаружены две ошибки порядка:

- DMA канал включался раньше снятия I2S DAO.STOP. Первый DMA запрос мог
  обратиться к ещё недоступному FIFO. Теперь сначала запускается I2S, затем
  DSB и включение DMA. Буфер остаётся в SRAM1, burst/DMAMUX не менялись.
- Exit сначала отключал BASE_AUDIO, затем обращался к CCU2 CLK_AUDIO.
  Теперь CCU обрабатывается до отключения base/PLL. Отдельный флаг исключает
  доступ к CCU при ранней ошибке PLL lock. Audio/DMA clocks отключаются
  отдельными AUTO/RUN writes; включение ветви — прямой записью.

Аппаратные основания: [NXP UM10503 rev 1.8](https://community.nxp.com/pwmxy87654/attachments/pwmxy87654/lpc/22545/1/UM10503.pdf),
§43.4/43.6.1 (STOP/FIFO), §13.2 и §13.5.3 (CCU доступ и AUTO/RUN),
§3.6 (доступ bus masters к SRAM). Локальные reference:
[Mayhem I2S shutdown](../portapack-mayhem.strijar/firmware/common/i2s.hpp),
[Mayhem branch clock helpers](../portapack-mayhem.strijar/firmware/chibios-portapack/os/hal/platforms/LPC43xx/lpc43xx.c).
Lacon и reference-репозитории не изменены.

`python3.11 tools/test_dmr_decoder.py`: модель теперь допускает немедленный
DMA write после enable, проверяет STOP/RESET и доступ к CCU при выключенном
base clock. До изменений соответствующие проверки падали с exit 10 и 51;
после проходят. В тесте вызывается настоящий boards/h4m/audio.cpp, I2C
подменён WM ACK fixture; два prepare/mute/shutdown проходят. Это проверка
последовательности регистров, не измерение физической шины и не доказательство
устранения обоих симптомов на железе. 20 host-тестов проходят, raw PCM прежний
`77fd6bad`, сборка и ELF/контейнерные проверки успешны.

Изменённые в этой итерации файлы: `boards/h4m/audio.cpp`,
`platform/lpc4320/audio_m4.cpp`, `tools/dmr_oracle/{audio_hw.cpp,main.cpp}`,
`tools/test_dmr_decoder.py`, README/TODO/TODO_DMR/BRINGUP.md.
C++ отформатирован clang-format 17 с конфигом semantic-c-cpp-spacing,
затем выполнена проверка смысловых пустых строк.

Сборка и ручная загрузка владельцем:

```sh
export PATH=$HOME/toolchain/xpack-arm-none-eabi-gcc-15.2.1-1.1/bin:$PATH
cmake --build build -j4
# Если устройство в ROM DFU, сначала проверенная HackRF USB firmware в RAM:
dfu-util --device 1fc9:000c --alt 0 --download /path/to/known-good-hackrf-one.dfu
hackrf_spiflash -i -w build/portaos.bin
```

На SD заменить **оба** файла `build/apps/hello.app` и
`build/apps/dmr_voice.app`: build-id изменился. BIN — 132888 B,
ELF M0/M4 — 192256/12508 B; hello.app — 1524 B, DMR app — 66864 B.
Секции по банкам:

| Банк | Секции/резерв, B |
|---|---|
| Flash M4 0x14000000 | vectors 320, text 3664, build-id 36, exidx 8; LMA ramfunc 220 |
| Flash M0 0x14004000 | vectors 192, text 116172, build-id 36, exidx 8, init_array 4; LMA data 88 |
| AHB0 | M0 data 88, bss 4136, heap 16384, MSP 8192; gap 3968 |
| AHB1 | DMR M0 code 2244, data/bss 0 |
| ETB | M0 PSP 8192, mailbox reserve 256, M4 bss 24, M4 MSP 4096 |
| SRAM0 | DMR M4 code 64508; boot ramfunc 220 временно до app |
| SRAM1 | DMR M4 bss 13584, data 0, PSP 8192 |

Следующий минимальный тест: DMR → звук/Replay → Exit → повторный DMR → hello.
При сохранении ошибки DMA Exit должен вернуть браузер с `APP DSP failed`;
при успешном воспроизведении ожидается `APP returned 42`. Агент устройство
не прошивал. Непрерывный PCM/RF остаётся следующим этапом после проверки.

## DMA error сохраняется: снимок до cleanup

Владелец подтвердил отсутствие зависания Exit и `APP DSP failed` в браузере.
`Audio DMA error` осталась: предыдущая гипотеза о запуске FIFO не объяснила
весь аппаратный сбой. Изменять bank/burst/DMAMUX без новых данных не стали.

Временная диагностика: resident M4 сохраняет SRCADDR, CONTROL, CONFIG и I2S
STATE при ошибке до очистки канала. GUI после park показывает четыре
шестнадцатеричные строки S/C/F/I. Нужен один запуск и значения этих строк;
это снимок ошибки, без серии измерений. После локализации удалить диагностику.
Exit по-прежнему должен возвращать браузер с `APP DSP failed`.

Сборка и ручная загрузка:

```sh
export PATH=$HOME/toolchain/xpack-arm-none-eabi-gcc-15.2.1-1.1/bin:$PATH
cmake --build build -j4
# Если требуется ROM DFU → проверенная HackRF USB firmware в RAM:
dfu-util --device 1fc9:000c --alt 0 --download /path/to/known-good-hackrf-one.dfu
hackrf_spiflash -i -w build/portaos.bin
```

Заменить на SD `build/apps/hello.app` и `build/apps/dmr_voice.app`.
Размеры: BIN 132920 B, ELF M0/M4 192256/12508 B, hello.app 1524 B,
DMR app 67008 B. Секции: Flash M0 text 116208 B, Flash M4 text 3712 B,
AHB1 DMR code 2388 B. Остальные секции/резервы банков — как в предыдущей
таблице: AHB0 data/bss/heap/MSP 88/4136/16384/8192 B; ETB M4 bss/MSP
24/4096 B, M0 PSP 8192 B, mailbox reserve 256 B; SRAM0 DSP code 64508 B;
SRAM1 DSP bss/PSP 13584/8192 B. Снимок занимает 16 B внутри резерва mailbox;
системный BSS и размеры банков не выросли. ABI остаётся 2, build-id обновлён.

Проверки: сборка/ELF, 20 host-тестов, QEMU PCM и snapshot-after-cleanup проходят.
GUI-тест сверяет четыре значения и высоту текста ≤80 px. Модель не воспроизводит
неустановленную причину аппаратной DMA error. Файлы итерации:
`system/dsp_abi.hpp`, `platform/lpc4320/{core_link.hpp,boot_m4.cpp,platform_m0.cpp,audio_m4.cpp}`,
`apps/dmr_voice/main.cpp`, `tools/{test_dmr_gui.cpp,dmr_oracle/audio_hw.cpp}`
и README/TODO/TODO_DMR/BRINGUP.md. Форматирование — semantic-c-cpp-spacing.
Регистры сверены с локальными [GPDMA](../portapack-mayhem.strijar/firmware/common/gpdma.hpp)
и [I2S](../portapack-mayhem.strijar/firmware/common/i2s.hpp).
Lacon не изменён; устройство агентом не прошивалось.

## Кандидат исправления DMA: burst четыре слова

Аппаратный снимок владельца: S=`10080034`, C=`864a495b`, F=`00000a94`,
I=`00000007`. В C остаток `0x95b`=2395 из 2403 слов тона: завершены восемь
записей. F.E=0, Active=0; источник сдвинут на 52 B (DMA читает с опережением).
I показывает пустой FIFO при позднем опросе, а не доказывает отсутствие записей.

Основная гипотеза — переполнение FIFO восьми слов порцией 32 слова. Параметр
burst `4`, перенесённый из локального Mayhem, кодирует 32, не четыре.
В `audio_m4.cpp` SBSIZE/DBSIZE изменены на код `1` (четыре слова), согласованный
с TX depth=4. Остальные настройки DMA, банк PCM и тактирование не менялись.
Основание — [UM10503, table 347, chapter 43](https://community.nxp.com/pwmxy87654/attachments/pwmxy87654/lpc/22545/1/UM10503.pdf),
локальные [GPDMA Control](../portapack-mayhem.strijar/firmware/common/gpdma.hpp)
и [DMR reference](../portapack-mayhem.strijar/firmware/baseband/dmr/voice_output.cpp).
Это вывод из снимка, ещё не подтверждённый повторным тестом на устройстве.

QEMU-модель дополнена проверкой размера burst против свободных мест FIFO,
с воспроизведением снимка при превышении. `python3.11 tools/test_dmr_decoder.py`
падал до исправления (exit 10), после проходит. Это модель ограничения ёмкости,
не точная симуляция задержек шин. 20 host-тестов, сборка/ELF проходят,
PCM FNV прежний `77fd6bad`. Диагностика S/C/F/I пока оставлена.

Файлы итерации: `platform/lpc4320/audio_m4.cpp`,
`tools/dmr_oracle/audio_hw.cpp`, README/TODO/TODO_DMR/BRINGUP.md.
C++: clang-format 17 с конфигом semantic-c-cpp-spacing и смысловые пустые строки.
Lacon и Mayhem не менялись. Размеры прежние: BIN 132920 B, ELF M0/M4
192256/12508 B, hello.app 1524 B, DMR app 67008 B; build-id новый.
Секции по банкам прежние: Flash M0/M4 text 116208/3712 B,
AHB0 data/bss/heap/MSP 88/4136/16384/8192 B; AHB1 DMR code 2388 B;
ETB M0 PSP 8192 B, mailbox reserve 256 B, M4 bss/MSP 24/4096 B;
SRAM0 DSP code 64508 B; SRAM1 DSP bss/PSP 13584/8192 B.

```sh
export PATH=$HOME/toolchain/xpack-arm-none-eabi-gcc-15.2.1-1.1/bin:$PATH
cmake --build build -j4
# При необходимости ROM DFU → проверенная HackRF USB firmware в RAM:
dfu-util --device 1fc9:000c --alt 0 --download /path/to/known-good-hackrf-one.dfu
hackrf_spiflash -i -w build/portaos.bin
```

Заменить оба `.app` на SD. Следующий тест: тон/AMBE, Replay, Exit, повторный
запуск. При сохранении ошибки сообщить новый снимок S/C/F/I. Агент Flash/SD
не записывал. Потоковый PCM/RF пока не разрабатывался.

## Playback complete без звука: исправление SCU pinmux

Владелец подтвердил Playback complete после изменения burst; звука во встроенном
динамике нет даже после Volume 10 + Replay. Найдена конкретная ошибка:
SCU адреса `0x40086300/304/308` относятся к P6_0/1/2, а аудиолинии подключены
к P3_0/1/2. Шаг групп SCU равен 0x80. Исправлено на
`0x40086180/184/188`. Значения режимов 0x42/0x40/0 и CLK2 не менялись.

Reference: [Mayhem board.cpp, PortaPack Audio](../portapack-mayhem.strijar/firmware/chibios-portapack/boards/PORTAPACK_APPLICATION/board.cpp),
[HackRF/libopencm3 scu.h](../hackrf/firmware/libopencm3/include/libopencm3/lpc43xx/scu.h).
Тот же шаг групп уже использован в [lcd.cpp](boards/h4m/lcd.cpp).
Прежняя настройка оставляла физические аудиолинии без нужного pinmux, хотя
внутренний I2S/DMA мог завершать передачу.

В QEMU проверяются правильные P3 pinmux и неизменность трёх P6 регистров.
Тест до исправления падал с кодом 53, после проходит; 20 host-тестов,
сборка/ELF и PCM oracle проходят. Звук на устройстве ещё не подтверждён.
Изменены `boards/h4m/audio.cpp`, `tools/dmr_oracle/audio_hw.cpp`,
README/TODO/TODO_DMR/BRINGUP.md; C++ отформатирован по semantic-c-cpp-spacing.
Lacon и reference не менялись.

```sh
export PATH=$HOME/toolchain/xpack-arm-none-eabi-gcc-15.2.1-1.1/bin:$PATH
cmake --build build -j4
# Если устройство в ROM DFU, сначала проверенная HackRF USB firmware в RAM:
dfu-util --device 1fc9:000c --alt 0 --download /path/to/known-good-hackrf-one.dfu
hackrf_spiflash -i -w build/portaos.bin
```

Заменить оба `.app` на SD. Размеры прежние, build-id новый: BIN 132920 B,
ELF M0/M4 192256/12508 B, hello.app 1524 B, DMR app 67008 B.
Секции по банкам прежние: Flash M0/M4 text 116208/3712 B;
AHB0 data/bss/heap/MSP 88/4136/16384/8192 B; AHB1 DMR code 2388 B;
ETB M0 PSP 8192 B, mailbox reserve 256 B, M4 bss/MSP 24/4096 B;
SRAM0 DSP code 64508 B; SRAM1 DSP bss/PSP 13584/8192 B.
Следующий минимальный тест — слышимый тон, Replay, Exit и повторный вход.
Прошивку/SD агент не записывал. RF/потоковая речь ещё не реализованы.

## Непрерывная речь: 178 кадров и очередь DMA

Владелец подтвердил слышимый тон и короткий шумоподобный PCM после исправления
SCU. Новый вариант воспроизводит непрерывный локальный `.amb`-образец вместо
двух несвязанных троек кадров. 178 кадров × 160 samples при 8 kHz = 3,56 s.
Эталонный PCM получен исходным Mayhem под QEMU и побитно совпадает с переносом.
Происхождение, ISC notice fixture, hashes и преобразование битов описаны в
[SOURCES.md](apps/dmr_voice/SOURCES.md). Полная речь в RAM не распаковывается.

M4 producer декодирует по три кадра (60 ms), gain ×2, linear ×3, stereo 24 kHz.
Три app-буфера занимают 17328 B с промежутками между ними. Resident содержит
четыре LLI: три PCM и конечный нулевой блок. После освобождения PCM-буфера он
заполняется и только затем присоединяется к хвосту. При опоздании/гонке чтения
LLI DMA уходит в тишину; сервис возвращает `Audio underrun`, а не повторяет
старый PCM. Нет RTOS, app ISR или общего framebuffer. Noexcept fill callback
не требует exception runtime M4; настройки C++ Lacon не менялись.

Программные проверки:

- 20 host-тестов проходят; GUI дополнительно проверен на underrun/producer error.
- QEMU выполняет настоящий callback приложения и PSP bridge: полная речь,
  ранняя отмена, Stop после шести речевых кадров, повторный запуск.
- PCM raw FNV `808b18a7`; packed stereo/gain/interpolation FNV `2e009add`.
  Прежние шесть channel frames остаются FEC self-test (`77fd6bad`).
- Модель читает настоящие resident LLI: полный/короткий поток, end, producer
  delay, late-link race, DMA error, stall timeout, cancel, producer error,
  quiesce и запрет park при stuck DMA. Sticky TC не завершает поток преждевременно.
- Сборка/ELF/контейнерные проверки проходят. Модель не подтверждает реальный
  запас времени декодера, доступ DMA к resident LLI или слышимость на устройстве.

Сборка, проверки и ручная загрузка владельцем:

```sh
export PATH=$HOME/toolchain/xpack-arm-none-eabi-gcc-15.2.1-1.1/bin:$PATH
cmake --build build -j4
cmake --build build/host -j4
ctest --test-dir build/host --output-on-failure
python3.11 tools/test_dmr_decoder.py
# Если требуется ROM DFU → проверенная HackRF USB firmware в RAM:
dfu-util --device 1fc9:000c --alt 0 --download /path/to/known-good-hackrf-one.dfu
hackrf_spiflash -i -w build/portaos.bin
```

Скопировать на SD **оба** новых приложения: `build/apps/hello.app` и
`build/apps/dmr_voice.app`. ABI остаётся 2 без совместимости; M4 DspContext
расширен до 28 B, оба build-id обновлены. Контракт — [CONTAINER.md](apps/dmr_voice/CONTAINER.md).
После первой отрисовки — прежний тон 100 ms, затем речевой образец 3,56 s,
padding последнего блока до 60 ms, нулевой хвост 60 ms и
`Speech PCM OK / Playback complete`. Речь длится 3,56 s, PCM с padding — 3,60 s.
Между тоном и речью возможна пауза предварительного декодирования; внутри
речевой последовательности DMA работает непрерывно.

Сравнение на компьютере:
[тот же PCM 24 kHz stereo/gain](build/dmr_oracle/speech-playback.wav),
[raw decoder 8 kHz mono](build/dmr_oracle/speech-reference.wav).
Эти WAV создаёт oracle; их не требуется копировать на SD. Автор/транскрипт
локального образца неизвестны, разборчивость и темп ещё должен оценить владелец.
Минимальный аппаратный тест: сравнить речь с WAV, Replay, mute, Exit **во время**
речи, повторный вход и hello. При underrun сообщить текст ошибки; замеры стека
и производительности не добавлялись. RF ещё не реализован.

| Артефакт | Размер, B |
|---|---:|
| `build/portaos.bin` | 132920 |
| `build/portaos.elf` (M0) | 192256 |
| `build/portaos_m4.elf` | 16980 |
| `build/apps/hello.app` | 1524 |
| `build/apps/dmr_voice.app` | 68600 |
| DMR M0 ELF | 40196 |
| DMR M4 ELF | 82976 |

| Банк/адрес | Секции/резерв, B |
|---|---|
| Flash M4 0x14000000 | vectors 320, text 4376, build-id 36, exidx 8; LMA ramfunc 220 |
| Flash M0 0x14004000 | vectors 192, text 116208, build-id 36, exidx 8, init_array 4; LMA data 88 |
| AHB0 | M0 data 88, bss 4136, heap 16384, MSP 8192; gap 3968 |
| AHB1 | DMR M0 code 2468, data/bss 0 |
| ETB | M0 PSP 8192, mailbox reserve 256, M4 bss 120 от 0x2000e100, MSP 4096 |
| SRAM0 | DMR M4 code 66020; временный boot ramfunc 220 до загрузки app |
| SRAM1 | DMR M4 bss 19376 (PCM queue + decoder), data 0; PSP 8192 от 0x10088000 |

Изменены `system/dsp_abi.hpp`, `platform/lpc4320/{audio_m4.cpp,audio_m4.hpp,boot_m4.cpp}`,
`apps/dmr_voice/{build.py,main.cpp,dsp.cpp}`, `tools/{test_dmr_gui.cpp,test_dmr_decoder.py}`,
`tools/dmr_oracle/{main.cpp,audio_hw.cpp}`; добавлены `apps/dmr_voice/speech.hpp`
и `tools/dmr_oracle/speech-reference.pcm`. Обновлены README/TODO/TODO_DMR,
SOURCES/CONTAINER/BRINGUP. Новому M0 GUI понадобился Thumb-1 switch helper:
подключён `-lgcc` для приложения. C++ отформатирован по semantic-c-cpp-spacing.

Локальные аппаратные references: [GPDMA LLI/control](../portapack-mayhem.strijar/firmware/common/gpdma.hpp),
[audio DMA](../portapack-mayhem.strijar/firmware/baseband/audio_dma.cpp),
[DMR output](../portapack-mayhem.strijar/firmware/baseband/dmr/voice_output.cpp).
Lacon и Mayhem не изменены. Агент Flash/CPLD/SD не записывал.


## Подтверждение потокового звука и нормальный Exit

Владелец подтвердил звук без прерываний, правильный темп, повторный запуск
и Exit во время проигрывания без зависания. При отмене GUI возвращал `-5`:
он требовал завершённого PCM self-test даже при явном выходе пользователя.
Обычная отмена теперь возвращает `42`, включая Exit до подготовки кодека.
Ошибки настройки/volume и завершившегося PCM self-test сохраняют ошибочный
результат; launcher по-прежнему останавливает M4 и проверяет его DSP result.
Новый код `42` при отмене пока проверен программно, не владельцем.

Сборка и 20 host-тестов проходят. GUI-регрессия воспроизводила ошибку до
исправления; добавлены случаи Exit при running DSP и до codec setup.
SHA-256 подтвердил неизменность `portaos.bin` и `hello.app`.
Достаточно заменить на SD `build/apps/dmr_voice.app`; DFU/перепрошивка для
этого исправления не нужны. Команды сборки и проверки:

```sh
export PATH=$HOME/toolchain/xpack-arm-none-eabi-gcc-15.2.1-1.1/bin:$PATH
cmake --build build -j4
cmake --build build/host --target test_dmr_gui -j4
ctest --test-dir build/host --output-on-failure
```

Размеры: DMR app **68624 B**, M0 app ELF **40220 B**, AHB1 `.code` **2492 B**
(+24 B), `.data/.bss` 0. BIN **132920 B**, M0 firmware ELF **192256 B**,
M4 firmware ELF **16980 B**, M4 app ELF **82976 B**, hello **1524 B**.
Остальные секции Flash/AHB0/ETB/SRAM0/SRAM1 неизменны; карта банков приведена
в предыдущем разделе. Аппаратные настройки не менялись; references:
[DMA](../portapack-mayhem.strijar/firmware/baseband/audio_dma.cpp),
[voice output](../portapack-mayhem.strijar/firmware/baseband/dmr/voice_output.cpp).

В этой итерации изменены `apps/dmr_voice/main.cpp`, `tools/test_dmr_gui.cpp`,
README, TODO, TODO_DMR, BRINGUP и `apps/dmr_voice/SOURCES.md`.
Lacon и Mayhem не изменены; Flash/CPLD/SD агент не записывал.
Следующая минимальная проверка — Exit во время речи → `APP returned 42`.
После неё следующий этап плана — PHY/DMR на записи IQ, без включения RF.


### Подтверждение исправленного Exit владельцем

Владелец подтвердил успешную проверку исправления: Exit во время речи
возвращает `42`. Обновлены README, TODO и TODO_DMR. Код и артефакты
не менялись, повторная сборка и загрузка не требуются; размеры, команды
и карта банков остаются приведёнными выше. Следующий шаг — этап 3
TODO_DMR: PHY и DMR-протокол на записи IQ.

## DMR PHY на реальных IQ-фрагментах

Начат этап 3 после подтверждения звука и Exit. Перенесён минимальный участок
19,2 kHz complex IQ → discriminator → RRC → sync/timing → 264-bit burst.
Алгоритмы взяты из локального Mayhem; заменён только lifetime API:
`dmr_phy_rx_init(storage, size, config)` вместо ChibiOS allocation.
Память принадлежит вызывающему коду, требуется выравнивание 8 B; недостаточный
размер/неверное выравнивание отклоняются. PHY state занимает 3608 B на M4
и 3640 B на x86-64. Это ещё не подключение PHY к рабочему приложению.

Проверены две реальные записи HackRF, уже использованные для channel-frame
fixtures. Их Fs 2 MHz отличается от Fs 2,4576 MHz Mayhem: подготовка
CF32 19,2 kHz выполняется исходным host frontend из соседнего libdmr-wip
с liquid-dsp. Три аппаратно ориентированных Mayhem decimator-а этим тестом
не проверены и в этой итерации не переносились. Источники и SHA256 —
[apps/dmr_voice/SOURCES.md](apps/dmr_voice/SOURCES.md#первый-участок-phy-192-khz--burst).

Результаты `python3.11 tools/test_dmr_phy.py`:

- Оба bursts: все 132 dibit, относительный slot и позиции 623/735 совпадают
  с исходным Mayhem и сохранёнными JSON; шесть извлечённых channel frames
  совпадают с входом существующего FEC/PCM oracle.
- Host: одинаковый результат для цельного IQ и блоков 1/129/257 samples;
  reset/reacquisition, NaN/Inf внутри burst, отсутствие ложных bursts на
  нулевом IQ. Проверены недостаточный/невыровненный storage и конечный guard.
- Cortex-M4 QEMU: оба набора IQ по два раза, все dibit/позиции/slot, reset
  посреди незавершённого burst и последующий повторный приём проходят.
- PHY oracle отдельный: не доказывает общий RAM/PSP layout audio+PHY,
  производительность LPC4320, декодирование CC/SRC/DST/privacy или RF RX.

Воспроизводимая сборка и проверка (host cc, liquid-dsp, ARM GCC и QEMU):

```sh
python3.11 tools/test_dmr_phy.py
# Обычная firmware-сборка при необходимости:
export PATH=$HOME/toolchain/xpack-arm-none-eabi-gcc-15.2.1-1.1/bin:$PATH
cmake --build build -j4
```

Скрипт читает внешние repositories/fixtures, пишет только `build/dmr_phy`.
В этой итерации firmware не пересобиралась, DFU/Flash/SD загрузка не нужна.
Рабочие BIN/app не менялись: BIN 132920 B, firmware ELF M0/M4 192256/16980 B,
hello 1524 B, DMR app 68624 B, DMR ELF M0/M4 40220/82976 B.
Новый **проверочный** QEMU ELF `build/dmr_phy/phy.elf` — 46080 B:

| QEMU memory | Секции, B |
|---|---|
| ROM от 0 | vectors 8, text/rodata 33252 (включая обе IQ-таблицы), exidx 8 |
| RAM от 0x20000000 | data 520, bss 4496 (включая storage reserve 4096) |
| RAM конец | linker ASSERT сохраняет 16 KiB под stack |

Это карта QEMU, не LPC4320. Банки рабочей firmware неизменны:

| Банк LPC4320 | Секции/резерв, B |
|---|---|
| Flash M4 | vectors 320, text 4376, build-id 36, exidx 8, LMA ramfunc 220 |
| Flash M0 | vectors 192, text 116208, build-id 36, exidx 8, init_array 4, LMA data 88 |
| AHB0 | data 88, bss 4136, heap 16384, MSP 8192; gap 3968 |
| AHB1 | DMR M0 code 2492, data/bss 0 |
| ETB | M0 PSP 8192, mailbox reserve 256, M4 bss 120, MSP 4096 |
| SRAM0 | DMR M4 code 66020; boot ramfunc 220 до загрузки app |
| SRAM1 | DMR M4 bss 19376, data 0, PSP 8192 |

Добавлены `apps/dmr_voice/phy/{include/dmr,src}` (точный перечень в SOURCES),
`tools/dmr_phy/{frontend.c,check.c,m4.c}`, `tools/test_dmr_phy.py`.
Обновлены README, TODO, TODO_DMR, SOURCES и BRINGUP. Lacon/Mayhem не изменены.
Новых аппаратных решений нет; локальные references:
[PHY rx](../portapack-mayhem.strijar/firmware/baseband/dmr/src/phy/rx.c),
[исходный processor/decimators](../portapack-mayhem.strijar/firmware/baseband/proc_dmr_voice.cpp),
[call info](../portapack-mayhem.strijar/firmware/baseband/dmr/call_info.cpp).
Следующий минимальный шаг — три decimator-а 2,4576 MHz → 19,2 kHz,
затем LC/call info и объединённый M4 payload. RF TX не включался.

## DMR frontend: три ступени снижения частоты

Добавлен `apps/dmr_voice/frontend.{hpp,cpp}`: Fs/4 down → /8 → /8 → /2,
вход 2,4576 MHz IQ8, выход 19,2 kHz IQ16. Фиксированный вызов потребляет
128 complex samples и возвращает один; частичные блоки не принимает.
State 352 B принадлежит объекту, heap и промежуточного большого IQ буфера нет.
Коэффициенты/округление/насыщение — из Mayhem, M4 использует SMLALD.
После пропуска данных/retune нужно сбрасывать frontend вместе с PHY.

Программные результаты:

- Под Cortex-M4 QEMU исходные три Mayhem decimator-а и перенос побитно
  совпали на всех выходных IQ16: нули, PRNG, предельные значения, Fs/4,
  импульс и две производные реальные записи. Проверен reset того же объекта.
- Host scalar даёт те же hashes, что M4 SIMD. Исходный Mayhem компилируется
  из соседнего repository, test-only `hal.h` подключает только его definitions.
- Два исходных 2 MHz CS8 fixture пересчитаны SciPy 768/625, канал перенесён
  на +Fs/4 и квантован IQ8. Это не новый RF-захват при 2,4576 MHz.
- После frontend → PHY на host оба bursts совпали со всеми исходными
  132 dibit (позиции 601/713 с новой фильтрацией). Повторно прошёл PHY oracle
  host/M4 для исходных 19,2 kHz fixtures и reset/разрывов IQ.
- Это ещё не единый frontend/PHY/audio M4 payload. CC/SRC/DST/privacy,
  общий RAM/stack layout, реальная скорость на LPC4320 и RF RX не проверены.

Команда сборки и всех новых проверок (дополнительно нужны NumPy/SciPy):

```sh
python3.11 tools/test_dmr_frontend.py
# Обычная firmware-сборка при необходимости:
export PATH=$HOME/toolchain/xpack-arm-none-eabi-gcc-15.2.1-1.1/bin:$PATH
cmake --build build -j4
```

Frontend пока не включён в рабочий app. DFU/Flash/SD загрузка не требуется,
firmware не пересобиралась. Рабочие размеры прежние: BIN 132920 B,
firmware ELF M0/M4 192256/16980 B, hello 1524 B, DMR app 68624 B,
DMR ELF M0/M4 40220/82976 B. Карта LPC4320 Flash/AHB0/AHB1/ETB/SRAM0/SRAM1
из предыдущего раздела не менялась.

Новый проверочный `build/dmr_frontend/frontend.elf` — **16000 B**:

| Банк QEMU | Секции/резерв, B |
|---|---|
| ROM | vectors 8, text/rodata 4916 (от адреса 64), exidx 8 |
| RAM 0x20000000 | data 4, bss 5128 |
| Верх RAM | прежний linker ASSERT резервирует 16 KiB stack |

Сам перенесённый frontend object: code 706 B, const taps 176 B; глобальные
data/bss 0, 352 B state выделяет владелец объекта. Размер object code — не
прогноз окончательного payload, linker может изменить результат объединения.
QEMU читает производные IQ через semihosting, не держит всю запись в RAM/ROM.

В этой итерации добавлены `apps/dmr_voice/frontend.{hpp,cpp}`,
`tools/dmr_frontend/{hal.h,check.cpp}`, `tools/test_dmr_frontend.py`.
Обновлены README, TODO, TODO_DMR, SOURCES, BRINGUP. Новые C++-файлы прошли
clang-format 17 с конфигурацией semantic-c-cpp-spacing и semantic spacing pass.
Lacon и Mayhem не изменены; аппаратные записи агент не выполнял.

References: [decimators](../portapack-mayhem.strijar/firmware/baseband/dsp_decimate.cpp),
[taps](../portapack-mayhem.strijar/firmware/common/dsp_fir_taps.hpp),
[DMR chain](../portapack-mayhem.strijar/firmware/baseband/proc_dmr_voice.cpp).
Происхождение/лицензии и преобразование IQ — [SOURCES.md](apps/dmr_voice/SOURCES.md).
Следующий минимальный шаг — burst/LC и call info, затем объединённый M4 payload.

## DMR Full/embedded LC и информация о вызове

Перенесены C-декодеры Full LC и embedded LC из Mayhem. Добавлен CallInfo:
CC, SRC/DST, group/private, выбранная относительная TDMA-фаза, EMB privacy,
таймаут 9600 samples при 19,2 kHz (0,5 s). State принадлежит объекту, 176 B
на M4, без heap/RTOS. Пока это отдельная проверяемая часть, не рабочий app.

Старые ID обнуляются при неверном/неподдержанном LC, смене CC/privacy, пропуске
selected burst и reset. Чужой slot не меняет вызов и не обновляет его возраст.
Terminator очищает вызов; небольшой timing drift не ломает embedded LC,
дубликаты игнорируются. После retune/IQ-loss вызывающий код сбрасывает всю цепь.

Проверки `python3.11 tools/test_dmr_call.py` прошли:

- Host с перенесёнными C декодерами и отдельно с исходными Mayhem C файлами.
- Cortex-M4 QEMU с теми же сценариями для нового CallInfo.
- Full LC group/private, protected/нестандартный LC, terminator, ошибка RS,
  исправление двух slot-type битов; known embedded center words и исправление
  одного payload бита; полный embedded LC, неверный payload и защищённый EMB.
- CC, SRC/DST, другая фаза, privacy, повтор, reset, timeout/большой elapsed,
  пропуск burst, дубликат и дрейф времени на один sample между фрагментами.

Fixtures генерируются внешним локальным libdmr encoder в build; это не RF TX.
Логика нового CallInfo проверяется ожидаемым поведением, сравнение с reference
относится к C декодерам. Данные не доказывают IDs/разборчивость живого RF-вызова.
Ограничения: Full LC BPTC пока без коррекции (RS проверяет результат), privacy
определяется по EMB; PI header/service options и очистка реальной PCM-очереди
при privacy ещё не подключены. Полный frontend/PHY/call/audio payload впереди.

Сборка и проверка:

```sh
python3.11 tools/test_dmr_call.py
# Обычная firmware-сборка при необходимости:
export PATH=$HOME/toolchain/xpack-arm-none-eabi-gcc-15.2.1-1.1/bin:$PATH
cmake --build build -j4
```

Firmware/app не пересобирались и не менялись; DFU/Flash/SD загрузка не нужна.
BIN 132920 B; firmware ELF M0/M4 192256/16980 B; hello 1524 B;
DMR app 68624 B, DMR ELF M0/M4 40220/82976 B.
Новый **проверочный** `build/dmr_call/m4.elf` — **12532 B**:

| Банк QEMU | Секции/резерв, B |
|---|---|
| ROM | vectors 8, text/rodata 5512, exidx 8 |
| RAM 0x20000000 | data 0, bss 8; CallInfo и test frames на stack |
| Верх RAM | прежний linker ASSERT оставляет 16 KiB stack |

Рабочая карта LPC4320 неизменна:

| Банк | Секции/резерв, B |
|---|---|
| Flash M4 | vectors 320, text 4376, build-id 36, exidx 8, LMA ramfunc 220 |
| Flash M0 | vectors 192, text 116208, build-id 36, exidx 8, init_array 4, LMA data 88 |
| AHB0 | data 88, bss 4136, heap 16384, MSP 8192; gap 3968 |
| AHB1 | DMR M0 code 2492, data/bss 0 |
| ETB | M0 PSP 8192, mailbox reserve 256, M4 bss 120, MSP 4096 |
| SRAM0 | DMR M4 code 66020; boot ramfunc 220 до загрузки app |
| SRAM1 | DMR M4 bss 19376, data 0, PSP 8192 |

Добавлены `apps/dmr_voice/call_info.{hpp,cpp}`,
`apps/dmr_voice/phy/include/dmr/{data.h,embedded.h}`,
`apps/dmr_voice/phy/src/{data.c,embedded.c}`,
`tools/dmr_call/{fixtures.c,check.cpp}`, `tools/test_dmr_call.py`.
Обновлены README, TODO, TODO_DMR, SOURCES, BRINGUP. Новые C++ оформлены
clang-format 17 + semantic-c-cpp-spacing. Lacon/Mayhem не изменены.
References: [call info](../portapack-mayhem.strijar/firmware/baseband/dmr/call_info.cpp),
[LC](../portapack-mayhem.strijar/firmware/baseband/dmr/src/data.c),
[embedded LC](../portapack-mayhem.strijar/firmware/baseband/dmr/src/embedded.c),
[lifecycle](../portapack-mayhem.strijar/firmware/baseband/dmr/voice_output.cpp).
Следующий минимальный шаг — общий M4 payload на тестовом IQ с проверкой
RAM/PSP, передачи AMBE в декодер и очистки PCM при reset/privacy.

## Объединённый M4 payload: frontend, PHY, LC, AMBE и audio

Компоненты теперь включены в один `dmr_voice.app`. После первой отрисовки
окна и опорного тона M4 проверяет frontend на PRNG, затем заранее включённые
1536 IQ16 samples → PHY burst → три AMBE frame → 480 PCM samples. PCM hash
`32b01950` совпадает с исходным Mayhem reference. Короткий IQ PCM не выводится
в динамик: после reset идёт прежняя непрерывная речь 178 кадров/3,56 s.
GUI показывает `IQ + speech PCM OK / Playback complete` только после успеха.

Владелец подтвердил: обновлённый app работает на устройстве. Отдельные проверки
отмены именно во время IQ-паузы и overflow ниже подтверждены программно,
не отдельным аппаратным отчётом. Непрерывного live RX → audio пока нет.

Pipeline имеет один pending burst PCM (960 B). Перед decode проверяются
все три FEC frame. Privacy, плохой FEC, timeout, data/terminator, gap и reset
очищают PCM и vocoder state. Чужой slot не трогает выбранный pending PCM.
Непрочитанный burst вызывает явный overflow и очистку, а не незаметную замену.
Это очистка producer buffer, не flush уже опубликованных resident DMA блоков:
IQ self-test выполняется до speech DMA, их одновременная работа — следующий шаг.

Большие state хранятся в app BSS; placement-new используется без heap,
чтобы не хранить весь объект с ненулевыми CallInfo initializers в `.data`.
C99 complex bridge остаётся в C; новая системная связка — C++.
Один global vocoder означает только одного активного decoder producer.
ABI 2/DspContext/firmware build-id не менялись.

Программные проверки прошли:

- Firmware/app build, ELF/контейнерные проверки и 20 host-тестов; GUI проверяет
  новый успех и `IQ PCM test failed`.
- `test_dmr_decoder.py` включает frontend/PHY/LC oracle. На M4 полные IQ8 двух
  производных реальных записей идут через frontend → PHY → CallInfo → AMBE FEC
  → decoder; PCM совпадает с прямыми известными channel frames после reset.
- Pipeline проверен на privacy, плохой FEC, timeout, gap, foreign slot,
  LC/terminator, overflow и reset pending PCM.
- Реальный dsp_entry через PSP bridge: полный проход, ранняя отмена, отмена
  speech DMA, отмена внутри IQ self-test, последующий повторный запуск.
  Нижние 64 B guard в PSP 8192 B сохраняются; замер stack peak не добавлялся.
- Прежние reference PCM, speech PCM, interpolation/gain и DMA lifecycle/error
  проверки проходят. Хеш речи остаётся `808b18a7`; звук не ускорен.

Сборка и проверки:

```sh
export PATH=$HOME/toolchain/xpack-arm-none-eabi-gcc-15.2.1-1.1/bin:$PATH
cmake --build build -j4
cmake --build build/host --target test_dmr_gui -j4
ctest --test-dir build/host --output-on-failure
python3.11 tools/test_dmr_decoder.py
```

Заменить на SD **только** `build/apps/dmr_voice.app`. SHA256 проверил, что
`portaos.bin` и `hello.app` побитно прежние; DFU/перепрошивка не требуется.
Агент SD/Flash/CPLD не записывал. После тона возможна пауза IQ-проверки,
затем прежняя речь. Дополнительные ошибки: -21 PHY storage/init,
-22 frontend self-test, -23 IQ PCM self-test. Exit остаётся 42.

| Артефакт | Размер, B |
|---|---:|
| `build/portaos.bin` | 132920 |
| firmware M0/M4 ELF | 192256 / 16980 |
| `build/apps/hello.app` | 1524 |
| `build/apps/dmr_voice.app` | 87744 |
| DMR M0/M4 ELF | 40336 / 109420 |
| `apps/dmr_voice/iq_fixture.iq16` | 6144 |

| Банк LPC4320 | Секции/резерв, B |
|---|---|
| Flash M4 | vectors 320, text 4376, build-id 36, exidx 8; LMA ramfunc 220 |
| Flash M0 | vectors 192, text 116208, build-id 36, exidx 8, init_array 4; LMA data 88 |
| AHB0 | data 88, bss 4136, heap 16384, MSP 8192; gap 3968 |
| AHB1 | DMR M0 code 2592, data/bss 0 |
| ETB | M0 PSP 8192, mailbox reserve 256, M4 bss 120, MSP 4096 |
| SRAM0 | DMR M4 code/rodata 84520 из 98304; свободно 13784 |
| SRAM1 | DMR M4 data 520 + bss 24816 = 25336 из 32768; свободно 7432 |
| SRAM1 от 0x10088000 | отдельный PSP 8192 |

Linker ASSERT контролируют CODE 96 KiB и DATA 32 KiB перед PSP; packed
sections проверены build.py. 520 B `.data` появились с используемым libm/newlib.

Добавлены `apps/dmr_voice/{pipeline.hpp,pipeline.cpp,receiver.h,receiver.c,
iq_test.cpp,iq_fixture.S,iq_fixture.iq16}`, `phy/include/dmr/voice.h`,
`phy/src/voice.c`, `tools/dmr_oracle/pipeline.cpp`. Изменены app
`{build.py,dsp.cpp,main.cpp,call_info.hpp,call_info.cpp}`,
`tools/{test_dmr_decoder.py,test_dmr_frontend.py,test_dmr_gui.cpp}`,
`tools/dmr_oracle/main.cpp`. Обновлены README/TODO/TODO_DMR/SOURCES/CONTAINER/BRINGUP.
C++ прошёл clang-format 17 + semantic spacing. Lacon/Mayhem не изменены.
Reference: [voice extraction](../portapack-mayhem.strijar/firmware/baseband/dmr/src/voice.c),
[C99 bridge](../portapack-mayhem.strijar/firmware/baseband/dmr/receiver.c),
[lifecycle](../portapack-mayhem.strijar/firmware/baseband/dmr/voice_output.cpp).
IQ происхождение/SHA256 — [SOURCES.md](apps/dmr_voice/SOURCES.md).

Остаются PI header/service options, непрерывная RX→PCM/DMA очередь с flush
при retune/privacy, реальный RF input и проверка полного вызова с LC на IQ.
Следующий минимальный шаг — согласовать обслуживание RX и audio в M4,
сохранив GUI на M0 и запрет RF TX.


## DMR resident audio service и flush

Добавлен bounded AudioService callback между DMA polls и вокруг fill.
При callback SysTick будит M4 через 1 ms, без него остаются 10 ms.
AudioFlush=2 выполняет mute → halt/disable → проверку quiesce → очистку всех
PCM slots/gaps. Stop приоритетнее flush; stuck DMA сохраняет ownership.
DMR перед прежней речью проверяет этот путь на тишине. GUI остаётся на M0.
Live RX producer, privacy/retune flush и RF input ещё не подключены.

Сборка, 20 host-тестов и Cortex-M4 QEMU проверки прошли. Проверены 18 stream
сценариев, включая flush до/после prefill, при playback и после refill,
restart без старого PCM, callback error, Stop и slow-service underrun.
Speech checksum остаётся 808b18a7. QEMU использует отдельное RAM window для
PCM, поскольку LPC SRAM1 не отображается на MPS2; это не модель электрического I2S.
Владелец подтвердил новую сборку: «Да, работает без изменений».
Отдельные аппаратные fault/underrun сценарии этим подтверждением не покрыты.

```sh
export PATH=$HOME/toolchain/xpack-arm-none-eabi-gcc-15.2.1-1.1/bin:$PATH
cmake --build build -j4
cmake --build build/host --target test_dmr_gui -j4
ctest --test-dir build/host --output-on-failure
python3.11 tools/test_dmr_decoder.py
```

Контракт audio_stream изменён при сохранённом ABI 2; build-id M4 обновлён.
Обновлять firmware и оба приложения вместе: `hello.app`, `dmr_voice.app`.
Владелец выполняет запись, агент Flash/SD/CPLD не записывал.
Если требуется восстановление через ROM DFU, сначала загрузить известную
рабочую HackRF USB firmware в RAM, затем записать XIP BIN:

```sh
dfu-util --device 1fc9:000c --alt 0 --download /path/to/known-good-hackrf-one.dfu
hackrf_spiflash -i -w build/portaos.bin
```

`portaos.bin` не является DFU RAM образом.

| Артефакт | Размер, B |
|---|---:|
| build/portaos.bin | 132920 |
| firmware M0/M4 ELF | 192256 / 17100 |
| build/apps/hello.app | 1524 |
| build/apps/dmr_voice.app | 87932 |
| DMR M0/M4 ELF | 40380 / 109556 |

| Банк LPC4320 | Секции/резерв, B |
|---|---|
| Flash M4 | vectors 320, text 4544, build-id 36, exidx 8; LMA ramfunc 220 |
| Flash M0 | vectors 192, text 116208, build-id 36, exidx 8, init_array 4; LMA data 88 |
| AHB0 | data 88, bss 4136, heap 16384, MSP 8192; gap 3968 |
| AHB1 | DMR M0 code 2652, data/bss 0 |
| ETB | M0 PSP 8192, mailbox reserve 256, M4 bss 128, MSP 4096 |
| SRAM0 | DMR M4 code/rodata 84648 из 98304; свободно 13656 |
| SRAM1 | DMR M4 data 520 + bss 24816 = 25336 из 32768; свободно 7432 |
| SRAM1 от 0x10088000 | отдельный PSP 8192 |

Изменены `system/dsp_abi.hpp`, `platform/lpc4320/audio_m4.{hpp,cpp}`,
`apps/dmr_voice/{dsp.cpp,main.cpp}`, `tools/dmr_oracle/{main.cpp,audio_hw.cpp}`,
`tools/{test_dmr_gui.cpp,test_dmr_decoder.py}`, README/TODO/TODO_DMR/BRINGUP,
`apps/dmr_voice/{CONTAINER.md,SOURCES.md}`. C++ отформатирован clang-format 17
и semantic spacing. Lacon и Mayhem не изменены.
Аппаратные reference: [I2S registers](../portapack-mayhem.strijar/firmware/common/i2s.hpp),
[audio lifecycle](../portapack-mayhem.strijar/firmware/baseband/dmr/voice_output.cpp).
Следующий минимальный шаг — RX producer/event servicing через AudioService,
с последующим подключением privacy/retune к quiescent flush. RF TX запрещён.

## DMR: общий GPDMA перед RX

Первый шаг интеграции RX/audio: clock/reset общего GPDMA перенесён из каждого
вызова audio_play/audio_stream в resident M4 bootstrap после TIMER0 и до M0.
Аудио управляет только каналом 2, его TC/error и полем peripheral 10 DMAMUX.
Остановка/flush звука больше не выключает контроллер и не возвращает устаревшие
значения чужих полей DMAMUX. Контроллер остаётся включённым до перезагрузки.

Перед park проверяются ENABLE/ACTIVE всех восьми каналов. Наследованная
активная передача или reset timeout при boot дают e204; активный DMA при
возврате payload — прежний e031. При ошибке quiesce аудио сохраняет ownership.
M0 не управляет GPDMA; общий DMA IRQ пока не включён.

Программные проверки прошли:

- ARM firmware/оба apps, ISA/ABI, linker ASSERT, две таблицы векторов,
  SRAM clock transition, PSP bridge, импорты и отказ по неверному build-id.
- Все 20 host-тестов; 1 combine-cores, 3 DFU и 3 XIP теста.
- Cortex-M4 QEMU 6.2: прежние PHY/frontend/LC/PCM/lifecycle проверки,
  18 stream-сценариев и 5 one-shot исходов с моделируемым активным каналом 0.
  Проверяются сохранность его регистров, TC/error, clock/reset/config и mux,
  в том числе изменение чужого mux поля из AudioService. Отдельно проверены
  занятый канал 2, наследованный ENABLE/ACTIVE, timeout reset, несовместимый
  endian config, отключённый clock и park guard для всех восьми каналов.
  PCM speech FNV остаётся 808b18a7, короткий decoder fixture — 77fd6bad.

QEMU моделирует Cortex-M4/SysTick/WFI; LPC4320 peripheral registers моделирует
oracle. Проверка не доказывает аппаратную пропускную способность RX/audio.
Новая сборка на устройстве ещё не подтверждена владельцем.

В текущем окружении системный QEMU 4.2 не поддерживает mps2-an386.
QEMU 6.2 собран отдельно из официального qemu-6.2.0.tar.xz в
`/tmp/portaos-qemu/build/qemu-system-arm`, системная версия не заменялась.
Заголовки pixman распакованы в /tmp, системные зависимости агентом не ставились.
Python-скрипты теперь запускают дочерние тесты через sys.executable.
PYTHONNOUSERSITE=1 нужен в этом окружении: пользовательский NumPy 1.24
несовместим с системным SciPy 1.3.3; используется согласованная системная пара.

```sh
export PATH=/tmp/portaos-qemu/build:$HOME/toolchain/xpack-arm-none-eabi-gcc-15.2.1-1.1/bin:$PATH
cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=cmake/arm-none-eabi.cmake \
  -DCMAKE_C_FLAGS= -DCMAKE_CXX_FLAGS= -DCMAKE_ASM_FLAGS= \
  -DPORTAOS_MEMORY_DIAGNOSTICS=OFF
cmake --build build -j4
cmake --build build/host -j4
ctest --test-dir build/host --output-on-failure
PYTHONNOUSERSITE=1 python3 tools/test_dmr_decoder.py
python3 tools/test_combine_cores.py
python3 tools/test_dfu.py
python3 tools/test_xip.py
```

Обновлять firmware, hello.app и dmr_voice.app вместе: resident M4 build-id
изменился. ABI остаётся 2, DspContext — 28 B; payload код и RAM прежние.
Владелец выполняет загрузку при работающей HackRF USB firmware в RAM:

```sh
hackrf_spiflash -i -w build/portaos.bin
```

При восстановлении через ROM DFU сначала загрузить проверенную USB firmware:

```sh
dfu-util --device 1fc9:000c --alt 0 --download /path/to/known-good-hackrf-one.dfu
```

Текущий portaos.bin — XIP, не DFU RAM-образ. На SD заменить оба apps.
Аппаратный сценарий: обычный boot → DMR, тон/речь и IQ + speech PCM OK,
Replay, Exit во время речи → 42, повторный DMR и hello → M4 link OK.
Агент не выполнял запись Flash/SD/CPLD или аппаратную загрузку.

| Артефакт | Размер, B |
|---|---:|
| build/portaos.bin | 132920 |
| firmware M0/M4 ELF | 192256 / 17568 |
| build/apps/hello.app | 1524 |
| build/apps/dmr_voice.app | 87932 |
| DMR M0/M4 ELF | 40380 / 109556 |

| Банк LPC4320 | Секции/резерв, B |
|---|---|
| Flash M4 | vectors 320, text 4760, build-id 36, exidx 8; LMA ramfunc 220 |
| Flash M0 | vectors 192, text 116208, build-id 36, exidx 8, init_array 4; LMA data 88 |
| AHB0 | data 88, bss 4136, heap 16384, MSP 8192; gap 3968 |
| AHB1 | DMR M0 code 2652, data/bss 0; hello code/data/bss 1428/4/12 |
| ETB | M0 app PSP 8192, mailbox reserve 256, M4 bss 128, MSP 4096 |
| SRAM0 | DMR M4 code/rodata 84648 из 98304; свободно 13656 |
| SRAM1 | DMR M4 data 520 + bss 24816 = 25336 из 32768; свободно 7432 |
| SRAM1 от 0x10088000 | отдельный PSP 8192 |

Добавлены `platform/lpc4320/dma_m4.{hpp,cpp}`. Изменены
`platform/lpc4320/{boot_m4.cpp,audio_m4.cpp}`, `CMakeLists.txt`,
`tools/dmr_oracle/audio_hw.cpp`, `tools/{test_dmr_decoder.py,test_dmr_frontend.py}`,
`README.md`, `TODO.md`, `TODO_DMR.md`, `BRINGUP.md`,
`apps/dmr_voice/{CONTAINER.md,SOURCES.md}`.
C++: clang-format-18 с конфигом semantic-c-cpp-spacing, затем смысловые пустые
строки. Lacon 2aea2b8 и Mayhem fd78b3b не изменены.
AGENTS.md обновлён отдельным предшествующим шагом по указанию владельца.

Аппаратные reference локального Mayhem:
[clock/reset/config](../portapack-mayhem.strijar/firmware/common/gpdma.hpp),
[каналы и DMAMUX](../portapack-mayhem.strijar/firmware/common/portapack_dma.hpp),
[RX descriptors](../portapack-mayhem.strijar/firmware/baseband/baseband_dma.cpp),
[RX snapshot/backlog](../portapack-mayhem.strijar/firmware/baseband/dmr/rx_thread.cpp),
[CPLD SRAM prerequisite](../portapack-mayhem.strijar/firmware/common/cpld_update.cpp).
Notices и происхождение — apps/dmr_voice/SOURCES.md и новый dma_m4.cpp.

Следующий минимальный шаг — разместить RX ring/snapshot вместе с PCM и
подготовить обслуживание, которое выдерживает интервал IQ DMA 0,833 ms.
Сейчас 17328 B audio buffers плюс 16384 B RX ring и 4096 B snapshot не
помещаются в SRAM1 вместе с Pipeline и PSP; свободно лишь 7432 B до PSP.
Текущий AudioService остаётся кооперативным и не гарантирует этот deadline.
RF clocks/tuning, SGPIO capture и состояние CPLD после cold boot ещё не
подключены/не проверены. Mayhem загружает и проверяет volatile CPLD SRAM;
рабочие LCD и audio не подтверждают эту конфигурацию. RF TX запрещён.

## DMR: компактное аудио и сверка памяти с Mayhem

После сверки с Mayhem убран основной избыточный буфер PortaOS: три
60 ms блока stereo PCM занимали 17328 B. Теперь три 10 ms блока с прежними
4-word gaps занимают 2928 B, экономия **14400 B SRAM1**. Stream опрашивает
DMA каждый 1 ms независимо от AudioService; one-shot сохраняет 10 ms.

Вокодер по-прежнему декодирует 160 mono PCM samples на кадр (20 ms). Speech
хранит кадр на PSP и отдаёт две половины, сохраняя previous sample для
интерполяции. Последний ramp выдаётся один раз, даже при точном заполнении
последнего речевого слота. Тон генерируется по слотам, большой one-shot буфер
больше не нужен. Речь остаётся 178 кадров / 3,56 s, последующая тишина короче.

### Сверка reference и банков

| Потребитель | Mayhem по локальным исходникам | PortaOS сейчас / RX-план |
|---|---|---|
| RX DMA ring | 4 × 2048 IQ8 = 16384 B | Сохраняем 16384 B, пока не выделен |
| Snapshot IQ | 2048 IQ8 = 4096 B | Сохраняем 4096 B, пока не выделен |
| PCM ring | 640 × int16 = 1280 B, shared SRAM0 | Отдельного playback ring пока нет; Pipeline содержит pending PCM 960 B |
| Audio DMA | 2 × 32 stereo words = 256 B | 3 × (240 + 4) words = 2928 B |
| PCM decoder frame | 160 × int16 = 320 B на стеке service | 320 B на PSP в Speech между fill |
| IQ scratch | 256 IQ16 = 1024 B, shared SRAM0 | Нет отдельного постоянного блока; incremental Frontend принимает 128 IQ8 |
| Стеки M4 | main 4096 B, ISR 1024 B, RX thread 2048 B + ChibiOS overhead | PSP 8192 B в SRAM1, resident MSP 4096 B в ETB |

Mayhem размещает PCM/IQ scratch (всего 2304 B) в shared memory верхних 8 KiB
SRAM0, а snapshot — в верхних 4 KiB SRAM1. Нижние 32 KiB SRAM1 его linker
делит между data/BSS, main/ISR/RX stacks и heap. В PortaOS верхние 8 KiB SRAM1
заняты PSP: адрес snapshot 0x10089000 нельзя копировать из reference.
Полного DMR ELF/MAP Mayhem в локальном build нет; сравнение не выдаётся за
измерение всех его runtime allocations. Общий heap не складывается с объектами,
которые уже входят в него.

По **фактическому ELF PortaOS** SRAM1 data+BSS = 520 + 10416 = 10936 B:

| Состав BSS | B |
|---|---:|
| audio_samples | 2928 |
| vocoder state | 2048 |
| Pipeline (PHY 3608, Frontend 352, LC, pending PCM и служебные поля) | 5128 |
| newlib __sf | 312 |
| Всего BSS | 10416 |

Реально свободно **21832 B SRAM1 до PSP**. Проектные RX ring + snapshot
занимают 20480 B; после них остаётся **1352 B**, до будущих RX control/LLI
структур. В SRAM0 дополнительно свободно **13636 B**. Таким образом, общего
дефицита RAM нет; прежний вывод касался только SRAM1 при больших stereo
буферах. RX ring/snapshot не уменьшаются, стеки сохраняют прежние резервы.
Место под будущие массивы не занято фиктивными объектами/секциями.

Буферы Mayhem по 32 слова обслуживаются IRQ каждые 1,33 ms, вокодер работает
в вытесняемом foreground. Нынешний PortaOS audio — masked/cooperative service;
простое уменьшение слотов до 32 words не переносит эти временные гарантии.
10 ms slots оставлены как проверенный программно промежуточный этап.
Следующий минимальный шаг — приоритетное RX обслуживание и отделение вокодера
от него; затем компактный IRQ audio по модели Mayhem. RTOS не требуется.

### Проверки и загрузка

ARM-сборка, linker/ISA/двухъядерные векторы/PSP/exports проверки, все 20
host-тестов и полный Cortex-M4 QEMU oracle прошли. Проверены неизменные
PHY/frontend/LC/PCM, границы fill, окончание на границе слота, отмена тона,
отмена после половины кадра и последующий restart; PSP 8 KiB с guard цел.
18 DMA stream-сценариев проверяют новый 1 ms период с callback и без него,
flush/timeout/underrun/late-link/error/Stop и сохранность соседнего DMA канала.
Decoder PCM FNV 808b18a7 прежний; stereo WAV с новым padding имеет FNV d6e299dd.
Это не замер длительности decode на LPC4320 и не аппаратная приёмка.

```sh
export PATH=/tmp/portaos-qemu/build:$HOME/toolchain/xpack-arm-none-eabi-gcc-15.2.1-1.1/bin:$PATH
cmake --build build -j4
cmake --build build/host -j4
ctest --test-dir build/host --output-on-failure
PYTHONNOUSERSITE=1 python3 tools/test_dmr_decoder.py
```

Обновлять firmware и оба apps вместе: ABI 2 и размер DspContext прежние,
но размер borrowed buffers изменился; resident build-id обновлён.
Владелец выполняет запись при работающей HackRF USB firmware в RAM:

```sh
hackrf_spiflash -i -w build/portaos.bin
```

Для восстановления через ROM DFU сначала загрузить проверенную USB firmware:

```sh
dfu-util --device 1fc9:000c --alt 0 --download /path/to/known-good-hackrf-one.dfu
```

portaos.bin — XIP, не DFU RAM-образ. Аппаратный сценарий: тон, непрерывная речь
без underrun, Replay, Exit во время речи → 42, повторный DMR и hello.
Владелец подтвердил текущую 10 ms сборку: «Проверил — работает». Отдельные
сценарии из списка выше и число повторений не перечислены; fault/underrun
проверки отдельно не подтверждены. Live RF RX не подключён.
Flash/SD/CPLD агентом не записывались.

| Артефакт | Размер, B |
|---|---:|
| build/portaos.bin | 132920 |
| firmware M0/M4 ELF | 192256 / 17568 |
| build/apps/hello.app | 1524 |
| build/apps/dmr_voice.app | 87952 |
| DMR M0/M4 ELF | 40380 / 109640 |

| Банк LPC4320 | Секции/резерв, B |
|---|---|
| Flash M4 | vectors 320, text 4736, build-id 36, exidx 8; LMA ramfunc 220 |
| Flash M0 | vectors 192, text 116208, build-id 36, exidx 8, init_array 4; LMA data 88 |
| AHB0 | data 88, bss 4136, heap 16384, MSP 8192; gap 3968 |
| AHB1 | DMR M0 code 2652, data/bss 0; hello code/data/bss 1428/4/12 |
| ETB | M0 app PSP 8192, mailbox reserve 256, resident M4 bss 128, MSP 4096 |
| SRAM0 | M4 payload code/rodata 84668 из 98304; свободно 13636 |
| SRAM1 | M4 payload data 520 + bss 10416 из 32768; свободно 21832 |
| SRAM1 от 0x10088000 | отдельный PSP 8192 |

Изменены `system/dsp_abi.hpp`, `platform/lpc4320/audio_m4.cpp`,
`apps/dmr_voice/dsp.cpp`, `tools/dmr_oracle/{main.cpp,audio_hw.cpp}`,
`tools/test_dmr_decoder.py`, README/TODO/TODO_DMR/BRINGUP,
`apps/dmr_voice/{CONTAINER.md,SOURCES.md}`. C++ отформатирован clang-format-18
и semantic spacing. Изменений Lacon/Mayhem нет.

Reference: [PCM ring](../portapack-mayhem.strijar/firmware/baseband/dmr/voice_pcm.hpp),
[audio DMA/IRQ](../portapack-mayhem.strijar/firmware/baseband/dmr/voice_output.cpp),
[RX ring/snapshot](../portapack-mayhem.strijar/firmware/baseband/dmr/rx_thread.cpp),
[shared PCM/IQ](../portapack-mayhem.strijar/firmware/common/portapack_shared_memory.hpp),
[раскладка shared](../portapack-mayhem.strijar/firmware/common/memory_map.hpp),
[DMR stacks/heap linker](../portapack-mayhem.strijar/firmware/baseband/vocoder/dmr_voice.ld).

## DMR: очередь AMBE и разделение контекстов

RX producer больше не вызывает FEC/вокодер: он публикует до девяти сжатых
AMBE channel frames. Foreground consumer декодирует один кадр 160 samples
в собственный PCM. Только короткие операции очереди маскируют IRQ; decoder
работает с исходным PRIMASK вызывающего кода. Generation защищает от выдачи
устаревшего PCM после privacy/reset/gap/timeout/overflow. Decoder state
меняется только consumer. При FEC error старого поколения новый вызов сохраняется.

Pipeline уменьшен с 5128 до 4272 B. После будущих RX ring 16384 B и snapshot
4096 B в SRAM1 остаётся 2208 B до будущих control/LLI; стеки не уменьшены.
Эти массивы пока не выделены. Reference —
[Mayhem voice_output.hpp](../portapack-mayhem.strijar/firmware/baseband/dmr/voice_output.hpp),
[voice_output.cpp](../portapack-mayhem.strijar/firmware/baseband/dmr/voice_output.cpp),
[RX ring/snapshot](../portapack-mayhem.strijar/firmware/baseband/dmr/rx_thread.cpp).
Lacon и Mayhem не изменялись, аппаратных регистров эта итерация не добавляет.

ARM-сборка и проверки linker/ISA/exports/PSP, 20 host-тестов и полный QEMU
oracle прошли. Оба полных IQ fixtures дают прежний PCM. Проверены wrap,
предел очереди, overflow, invalid FEC, privacy/reset/timeout/gap, новый вызов
во время старого decode, сохранение PRIMASK 0/1. Двенадцать случаев используют
настоящий PendSV из app PSP с переходом на MSP; guard PSP цел. Инъекции идут
на границах вызова вокодера, не внутри его ASM. Masked случаи проверяют
логические interleavings. Это не замер производительности и не аппаратный RX.
Speech FNV 808b18a7 прежний. Владелец подтвердил версию очереди:
«Работает, продолжай». Отдельные сценарии не перечислены.

```sh
export PATH=/tmp/portaos-qemu/build:$HOME/toolchain/xpack-arm-none-eabi-gcc-15.2.1-1.1/bin:$PATH
cmake --build build -j4
cmake --build build/host -j4
ctest --test-dir build/host --output-on-failure
PYTHONNOUSERSITE=1 python3 tools/test_dmr_decoder.py
```

На уже подтверждённой firmware с компактным аудио достаточно заменить
`build/apps/dmr_voice.app` на SD вручную. Полная установка firmware, если нужна,
выполняется владельцем под HackRF USB firmware:

```sh
hackrf_spiflash -i -w build/portaos.bin
```

Это XIP, не ROM DFU RAM-образ; восстановление описано выше. Проверка на
устройстве: DMR → тон → `IQ + speech PCM OK`, речь, Replay, Exit → 42,
повторный запуск. Агент Flash/SD/CPLD не записывал.

| Артефакт | Размер, B |
|---|---:|
| build/portaos.bin | 132920 |
| firmware M0/M4 ELF | 192256 / 17568 |
| build/apps/hello.app | 1524 |
| build/apps/dmr_voice.app | 88312 |
| DMR M0/M4 ELF | 40380 / 109788 |

| Банк LPC4320 | Секции/резерв, B |
|---|---|
| Flash M4 | vectors 320, text 4736, build-id 36, exidx 8; LMA ramfunc 220 |
| Flash M0 | vectors 192, text 116208, build-id 36, exidx 8, init_array 4; LMA data 88 |
| AHB0 | data 88, bss 4136, heap 16384, MSP 8192; gap 3968 |
| AHB1 | DMR M0 code 2652, data/bss 0; hello code/data/bss 1428/4/12 |
| ETB | M0 app PSP 8192, mailbox reserve 256, resident M4 bss 128, MSP 4096 |
| SRAM0 | M4 payload code/rodata 85028 из 98304; свободно 13276 |
| SRAM1 | M4 payload data 520 + bss 9560 из 32768; свободно 22688 |
| SRAM1 от 0x10088000 | отдельный PSP 8192 |

Изменены `apps/dmr_voice/{pipeline.hpp,pipeline.cpp,iq_test.cpp}`,
`tools/dmr_oracle/{pipeline.cpp,main.cpp,startup.S}`, `tools/test_dmr_decoder.py`,
README/TODO/TODO_DMR/BRINGUP и `apps/dmr_voice/{CONTAINER.md,SOURCES.md}`.
C++ обработан clang-format-18 и semantic spacing.

Следующий минимальный шаг — resident RX IRQ и SGPIO/GPDMA с контролем потерь,
затем связать generation с публикацией PCM/audio flush и безопасным Stop.
Pre-r6 RF-службы ещё отсутствуют. Production M4 service пока кооперативный
с masked IRQ; ни приоритетный аппаратный RX, ни live RF здесь не заявлены.

## DMR: разрешённые IRQ в DSP

Владелец подтвердил предыдущую очередь AMBE: «Работает, продолжай».
Эта итерация снимает оставшееся глобальное маскирование IRQ при выполнении
DSP: resident `dsp_call` разрешает IRQ перед PSP bridge, запрещает после
возврата и только затем выполняется проверка park. Idle остаётся masked WFI.
IRQ1 очищает M0 TXEV latch, SysTick возвращается в audio polling. Обработчики
находятся во Flash, app pointers не удерживают. Stop остаётся в mailbox;
проверка Stop перед audio WFI защищена коротким InterruptGuard от потери wake.

Это подготовка приоритетного RX. SGPIO, DMA RX IRQ и RF ещё не подключены,
audio остаётся polling с 10 ms slots. Частота, банки, ABI 2 и стековые резервы
не менялись. Новый build-id требует **firmware и оба apps вместе**.
Владелец подтвердил IRQ-сборку: «Работает, продолжай»; отдельные сценарии не перечислены.

ARM-сборка и ELF/linker/ISA/exports проверки прошли; vector audit теперь
проверяет SysTick и IRQ1 M4. Все 20 host-тестов проходят. Полный QEMU oracle
проверяет PCM, очередь и PendSV, реальные IRQ1/SysTick с PSP, три повторных
IRQ dispatch с masked return, а также audio one-shot/stream/flush/Stop/error
с разрешёнными IRQ. В сценариях Stop публикуется mailbox и pend IRQ1.
PSP guard цел. CREG/DMA/I2S моделируются; электрический RX и deadlines этим
не проверяются. Speech FNV 808b18a7 прежний.

```sh
export PATH=/tmp/portaos-qemu/build:$HOME/toolchain/xpack-arm-none-eabi-gcc-15.2.1-1.1/bin:$PATH
cmake --build build -j4
cmake --build build/host -j4
ctest --test-dir build/host --output-on-failure
PYTHONNOUSERSITE=1 python3 tools/test_dmr_decoder.py
```

Владелец записывает образ под работающей HackRF USB firmware:

```sh
hackrf_spiflash -i -w build/portaos.bin
```

Вручную заменить на SD `build/apps/hello.app` и `build/apps/dmr_voice.app`.
BIN — XIP, не ROM DFU RAM-образ; восстановление описано выше.
Проверить hello/Exit, DMR → `IQ + speech PCM OK`, тон/речь, Exit во время речи
→ 42 и повторный запуск. Агент Flash/SD/CPLD не записывал.

| Артефакт | Размер, B |
|---|---:|
| build/portaos.bin | 132920 |
| firmware M0/M4 ELF | 192256 / 17804 |
| hello.app / dmr_voice.app | 1524 / 88312 |
| DMR M0/M4 ELF | 40380 / 109788 |

| Банк LPC4320 | Секции/резерв, B |
|---|---|
| Flash M4 | vectors 320, text 4808, build-id 36, exidx 8; LMA ramfunc 220 |
| Flash M0 | vectors 192, text 116208, build-id 36, exidx 8, init_array 4; LMA data 88 |
| AHB0 | data 88, bss 4136, heap 16384, MSP 8192; gap 3968 |
| AHB1 | DMR M0 code 2652, data/bss 0; hello code/data/bss 1428/4/12 |
| ETB | M0 app PSP 8192, mailbox reserve 256, resident M4 bss 128, MSP 4096 |
| SRAM0 | payload code 85028 из 98304; свободно 13276 |
| SRAM1 | payload data 520 + bss 9560 из 32768; свободно 22688 |
| SRAM1 от 0x10088000 | PSP 8192 |

После будущих ring/snapshot 20480 B остаётся 2208 B SRAM1.
Изменены `platform/lpc4320/{dispatch_m4.hpp,dispatch_m4.cpp,boot_m4.cpp,
startup.S,audio_m4.cpp}`, CMakeLists.txt, `tools/check_dual_core.py`,
`tools/test_dmr_decoder.py`, `tools/dmr_oracle/{main.cpp,audio_hw.cpp,startup.S}`,
README/TODO/TODO_DMR/BRINGUP и `apps/dmr_voice/{CONTAINER.md,SOURCES.md}`.
C++ обработан clang-format и semantic spacing; Lacon и Mayhem не изменялись.

Reference: [IRQ1](../portapack-mayhem.strijar/firmware/chibios-portapack/os/hal/platforms/LPC43xx_M4/lpc43xx_m4.h),
[CREG latch](../portapack-mayhem.strijar/firmware/common/lpc43xx_cpp.hpp),
[RX lifecycle](../portapack-mayhem.strijar/firmware/baseband/dmr/rx_thread.cpp).
Следующий минимальный шаг — channel 0 RX DMA IRQ, SGPIO и ring/snapshot
с контролем потерь и остановкой до park; затем RF-службы pre-r6 и live audio.

## DMR: RX DMA channel 0

Предыдущая IRQ-сборка подтверждена владельцем: «Работает, продолжай».
Добавлен resident DMA transport для фиксированного RX 2,4576 MHz: канал 0,
четыре LLI по 1024 words (2048 IQ8), SGPIO REG_SS[0] → memory, burst 1,
IRQ2. Указатель LLI проверяется до вычисления индекса, app callback в IRQ нет.
Кольцо 16384 B и snapshot 4096 B передаёт будущий caller; массивы пока не
выделены и текущий DMR self-test DMA RX не запускает. Start означает armed,
а не подтверждение сигнала. SGPIO/pinmux/clocks/CPLD/RF здесь не настраиваются.

Backlog допускает три читаемых блока, считает пропуски и объединённые
completions. Snapshot публикуется только при проверенных active/sequence/time
до и после copy. Sticky TC не считает полные обороты: при неизвестной фазе
DMA уже три block periods могут скрыть полный оборот. Service gap >= 499998
TIMER0 ticks (~2,5 ms при 200 MHz), stalled source и неоднозначный индекс дают
ошибку -3; точное число пропущенных оборотов не выдумывается. Будущий consumer
должен сбрасывать Pipeline/audio при missed/fault; эта связь ещё впереди.

Stop отключает IRQ2/channel interrupts, выставляет HALT, ждёт ACTIVE до 10 ms,
затем выключает канал и очищает только его регистры/flags. Остальные IRQ при
ожидании сохраняют исходную доступность. При timeout ownership/ring остаются,
park запрещён; повторный Stop может завершить cleanup. Caller должен заранее
остановить SGPIO requests. Audio channel 2, его flags и DMAMUX field сохраняются.
Приоритеты IRQ2/M0 TXEV/SysTick — 0x40/0xc0/0xe0. Размер DspContext стал 40 B,
ABI 2 и контейнер v2 сохранены, совместимость определяется новым build-id.

ARM-сборка, linker/ISA/exports/vector audit и 20 host-тестов проходят.
`tools/test_rx_dma.py`: настоящий Cortex-M4 IRQ2, MMIO/DMA/W1C моделируются.
Проверены границы буферов, LLI/control, порядок/wrap/coalescing/backlog,
перезапись на post-copy границе, полный оборот/таймаут, timer wrap, error,
invalid LLI, pending IRQ после polling, stuck ACTIVE, Stop/restart и сохранность
channel 2. Полный DMR QEMU oracle также прошёл: PCM/FEC/PHY/LC/PSP, IRQ1/SysTick,
audio stream/flush/Stop/error. Новый RX test включён в общий decoder script.
Электрический SGPIO, одновременная пропускная способность RX/audio и реальное
время DSP не проверены. Владелец подтвердил сборку RX DMA: «Работает, продолжай».
Self-test RX не включал, поэтому аппаратный RX этим не подтверждён.

```sh
export PATH=/tmp/portaos-qemu/build:$HOME/toolchain/xpack-arm-none-eabi-gcc-15.2.1-1.1/bin:$PATH
cmake --build build -j4
cmake --build build/host -j4
ctest --test-dir build/host --output-on-failure
python3 tools/test_rx_dma.py
PYTHONNOUSERSITE=1 python3 tools/test_dmr_decoder.py
```

Обновить firmware и оба apps вместе. Владелец выполняет запись при работающей
HackRF USB firmware в RAM:

```sh
hackrf_spiflash -i -w build/portaos.bin
```

На SD вручную заменить `hello.app` и `dmr_voice.app` из build/apps.
BIN — XIP, не ROM DFU RAM-образ; восстановление описано выше. Аппаратный
сценарий пока прежний: hello, DMR → `IQ + speech PCM OK`, речь, Exit → 42 и
повторный запуск. Он проверит отсутствие регрессии resident, но не RX DMA,
который ещё не включается приложением. Агент Flash/SD/CPLD не записывал.

| Артефакт | Размер, B |
|---|---:|
| portaos.bin | 132920 |
| firmware M0/M4 ELF | 192256 / 19364 |
| hello.app / dmr_voice.app | 1524 / 88312 |
| DMR M0/M4 ELF | 40380 / 109788 |

| Банк LPC4320 | Секции/резерв, B |
|---|---|
| Flash M4 | vectors 320, text 6488, build-id 36, exidx 8; LMA ramfunc 220 |
| Flash M0 | vectors 192, text 116208, build-id 36, exidx 8, init_array 4; LMA data 88 |
| AHB0 | data 88, bss 4136, heap 16384, MSP 8192; gap 3968 |
| AHB1 | DMR M0 code 2652, data/bss 0; hello code/data/bss 1428/4/12 |
| ETB | M0 app PSP 8192, mailbox reserve 256, resident M4 bss 232, MSP 4096 |
| SRAM0 | payload code 85028 из 98304; свободно 13276 |
| SRAM1 | payload data 520 + bss 9560 из 32768; свободно 22688 |
| SRAM1 от 0x10088000 | PSP 8192 |

Resident BSS вырос на 104 B в ETB; резервы стеков прежние. После будущих
ring/snapshot остаётся 2208 B SRAM1, LLI уже находятся в resident ETB.
Изменены `platform/lpc4320/{rx_dma_m4.hpp,rx_dma_m4.cpp,boot_m4.cpp,startup.S}`,
`system/dsp_abi.hpp`, CMakeLists.txt, `tools/{check_dual_core.py,test_rx_dma.py,
test_dmr_decoder.py}`, `tools/dmr_oracle/{rx_dma.cpp,startup.S}`,
README/TODO/TODO_DMR/BRINGUP, `apps/dmr_voice/{CONTAINER.md,SOURCES.md}`.
C++ обработан clang-format и semantic spacing; Lacon/Mayhem не изменялись.

Reference: [DMA descriptors](../portapack-mayhem.strijar/firmware/baseband/baseband_dma.cpp),
[RX snapshot](../portapack-mayhem.strijar/firmware/baseband/dmr/rx_thread.cpp),
[backlog](../portapack-mayhem.strijar/firmware/baseband/rx_dma_backlog.hpp),
[DMAMUX/channel](../portapack-mayhem.strijar/firmware/common/portapack_dma.hpp),
[MMIO layout](../portapack-mayhem.strijar/firmware/chibios-portapack/os/hal/platforms/LPC43xx/lpc43xx.inc),
[SGPIO reference](../portapack-mayhem.strijar/firmware/common/baseband_sgpio.cpp).
Следующий минимальный шаг — SGPIO RX и pre-r6 prerequisites, затем
приоритетный IQ producer → Pipeline с реакцией на missed/fault и audio flush.

## DMR: SGPIO pre-r6

Владелец подтвердил предыдущую сборку RX DMA: «Работает, продолжай».
Self-test тогда не запускал RX; это подтверждение отсутствия регрессии.
Теперь DspContext::rx_start подготавливает SGPIO pre-r6, запускает DMA и
только затем снимает HOST_DISABLE. rx_stop сначала выставляет DISABLE,
останавливает counters, затем выполняет DMA halt/quiesce. При stuck slices
или DMA ownership сохраняется и park запрещён. RF TX не добавлен.

BASE_PERIPH получает IDIVC 200 MHz, CCU SGPIO включается с ACK, reset 57
ожидается с timeout 10 ms. До clock/reset ACK нет изменений pins/slices.
Активный чужой base source или inherited running slices не перенастраиваются.
Pinmux SGPIO0..11 сверён с pre-r6 Mayhem: P0_0/1, P1_15/16, P6_3/6, P2_2,
P1_0, P9_6, P4_3, P1_14/17. Data/clock/capture — входы, только DISABLE и
DIRECTION — выходы; DIRECTION всегда 0. Срез A принимает байты, H формирует
DMA request. SGPIO12/13 inversion/sync ещё относятся к будущему RF adapter.
После Stop clocks остаются включены и pins остаются RX/disabled.

Сборка, ELF/linker/ISA/vector checks, 20 host-тестов и полный QEMU oracle
прошли. Новый тест моделирует SGPIO clocks/reset/pinmux/slices и проверяет
clock/reset failure, порядок arm/enable и disable/halt, bad buffer, stuck DMA,
stuck slices, запрет park/restart при ownership и успешную повторную остановку.
Прежние RX DMA/IRQ2 и DMR/audio/IRQ1/SysTick тесты проходят; PCM не изменился.
SGPIO MMIO и DMA — модель, а IRQ2 исполняется на Cortex-M4 QEMU.

Владелец подтвердил SGPIO-сборку: «Работает, продолжай». Текущий DMR self-test
новый RX путь не вызывает; физический RX этим не подтверждён. Sample clock, RF tuning/gain и CPLD prerequisite ещё не
настроены; значение Start=0 означает запуск transport, не наличие валидного
IQ. Никаких записей CPLD/SD/Flash агентом не выполнялось.

```sh
export PATH=/tmp/portaos-qemu/build:$HOME/toolchain/xpack-arm-none-eabi-gcc-15.2.1-1.1/bin:$PATH
cmake --build build -j4
cmake --build build/host -j4
ctest --test-dir build/host --output-on-failure
PYTHONNOUSERSITE=1 python3 tools/test_dmr_decoder.py
```

Обновлять firmware и оба apps вместе (новый build-id, ABI 2/DspContext 40 B
прежние). Владелец под работающей HackRF USB firmware в RAM выполняет:

```sh
hackrf_spiflash -i -w build/portaos.bin
```

На SD вручную заменить hello.app и dmr_voice.app из build/apps. BIN — XIP,
не DFU RAM-образ; восстановление описано выше. Проверка пока прежняя:
hello, DMR → `IQ + speech PCM OK`, речь, Exit → 42, повторный запуск.
Этот сценарий проверяет регрессию resident/app, но не физический RX.

| Артефакт | Размер, B |
|---|---:|
| portaos.bin | 132920 |
| firmware M0/M4 ELF | 192256 / 19988 |
| hello.app / dmr_voice.app | 1524 / 88312 |
| DMR M0/M4 ELF | 40380 / 109788 |

| Банк LPC4320 | Секции/резерв, B |
|---|---|
| Flash M4 | vectors 320, text 7504, build-id 36, exidx 8; LMA ramfunc 220 |
| Flash M0 | vectors 192, text 116208, build-id 36, exidx 8, init_array 4; LMA data 88 |
| AHB0 | data 88, bss 4136, heap 16384, MSP 8192; gap 3968 |
| AHB1 | DMR M0 code 2652, data/bss 0; hello code/data/bss 1428/4/12 |
| ETB | M0 app PSP 8192, mailbox reserve 256, resident M4 bss 232, MSP 4096 |
| SRAM0 | payload code 85028 из 98304; свободно 13276 |
| SRAM1 | payload data 520 + bss 9560 из 32768; свободно 22688 |
| SRAM1 от 0x10088000 | PSP 8192 |

Footprint RAM не вырос (новый флаг укладывается в padding BSS), стеки прежние.
После будущих ring/snapshot остаётся 2208 B SRAM1.
Изменены `platform/lpc4320/{sgpio_m4.hpp,sgpio_m4.cpp,boot_m4.cpp}`,
`system/dsp_abi.hpp`, CMakeLists.txt, `tools/test_rx_dma.py`,
`tools/dmr_oracle/rx_dma.cpp`, README/TODO/TODO_DMR/BRINGUP,
`apps/dmr_voice/{CONTAINER.md,SOURCES.md}`. C++ обработан clang-format и semantic
spacing; Lacon/Mayhem не изменялись.

Reference: [SGPIO slices](../portapack-mayhem.strijar/firmware/common/baseband_sgpio.cpp),
[pin map](../portapack-mayhem.strijar/firmware/common/gpio.hpp),
[board pinmux](../portapack-mayhem.strijar/firmware/chibios-portapack/boards/PORTAPACK_APPLICATION/board.cpp),
[base clock](../portapack-mayhem.strijar/firmware/application/portapack.cpp),
[MMIO](../portapack-mayhem.strijar/firmware/chibios-portapack/os/hal/platforms/LPC43xx/lpc43xx.inc).
Следующий минимальный шаг — pre-r6 RF/sample-clock и проверка CPLD prerequisite,
затем приоритетная доставка IQ в Pipeline с missed/fault → audio flush.

## DMR: sample clock pre-r6

Предыдущая SGPIO-сборка подтверждена владельцем: «Работает, продолжай».
Уточнён текущий boot route: reset после DFU + HackRF firmware. В локальном
HackRF USB startup есть `cpld_jtag_sram_load` с SRAM write+verify; это объясняет
возможное наследование gateware после MCU reset, но не доказывает версию и
совместимость образа владельца. LCD и текущий self-test RF CPLD не проверяют.
PortaOS не выполняет JTAG/CPLD записи; будущий prerequisite ещё не закрыт.

Добавлен M0 Si5351C service для фиксированного DMR sample clock: MS0 точно
800 MHz / (162 + 73/96) = 4,9152 MHz. CLK0 /2 = 2,4576 MHz для MAX5864;
CLK1 CPLD — inverted 4,9152 MHz, CLK2 SGPIO — normal 4,9152 MHz, оба из MS0
group. PLLA/CLK7 и source/divider boot-профиля проверяются до записи. Сервис
не трогает PLL, reset PLL, CLK7 или IF clocks CLK4/5. Readback проверяет каждый
write; общий output mask сохраняет все биты, кроме CLK0/1/2.

M0 Context расширен 44→48 B новым callback `sample_clock_prepare`; ABI 2,
M4 DspContext 40 B и контейнер v2 прежние. При partial failure выключаются
sample outputs; если cleanup не подтверждён, ownership сохраняется. Launcher
после M4 park/audio shutdown выключает sample clocks; неудача даёт `e034`.
Текущий self-test callback не вызывает: RF/CPLD и IF clocks ещё не готовы.
Это не заявление о наличии IQ или измеренной частоте на физических выводах.

ARM-сборка, linker/ISA/exports и полный Cortex-M4 QEMU oracle прошли.
21 host-тест проходит: новый sample_clock проверяет точную рациональную
частоту по обратному декодированию P1/P2/P3, R_DIV/group/phase, изоляцию PLL/CLK7,
отказ на каждой I/O операции prepare, readback mismatch, несовпадение boot
reference, повторный prepare и retry cleanup. I2C bus в этом тесте — модель
регистров Si5351; электрическая I2C/частоты новой службы на железе не проверены.
Новая сборка аппаратно ещё не подтверждена. RAM footprint/стеки прежние.

```sh
export PATH=/tmp/portaos-qemu/build:$HOME/toolchain/xpack-arm-none-eabi-gcc-15.2.1-1.1/bin:$PATH
cmake --build build -j4
cmake --build build/host -j4
ctest --test-dir build/host --output-on-failure
PYTHONNOUSERSITE=1 python3 tools/test_dmr_decoder.py
```

Из-за M0 Context/build-id обновлять firmware и оба apps вместе. Владелец под
работающей HackRF USB firmware в RAM выполняет:

```sh
hackrf_spiflash -i -w build/portaos.bin
```

На SD вручную заменить hello.app/dmr_voice.app из build/apps. BIN — XIP,
не DFU RAM-образ; ROM DFU восстановление описано выше. Проверка пока прежняя:
hello, DMR → `IQ + speech PCM OK`, речь, Exit → 42 и повторный запуск. Этот
сценарий не вызывает sample-clock prepare и не подтверждает физический RX.
Агент Flash/SD/CPLD не записывал.

| Артефакт | Размер, B |
|---|---:|
| portaos.bin | 133920 |
| firmware M0/M4 ELF | 193260 / 19988 |
| hello.app / dmr_voice.app | 1524 / 88312 |
| DMR M0/M4 ELF | 40380 / 109788 |

| Банк LPC4320 | Секции/резерв, B |
|---|---|
| Flash M4 | vectors 320, text 7504, build-id 36, exidx 8; LMA ramfunc 220 |
| Flash M0 | vectors 192, text 117204, build-id 36, exidx 8, init_array 4; LMA data 88 |
| AHB0 | data 88, bss 4136, heap 16384, MSP 8192; gap 3968 |
| AHB1 | DMR M0 code 2652, data/bss 0; hello code/data/bss 1428/4/12 |
| ETB | M0 app PSP 8192, mailbox reserve 256, resident M4 bss 232, MSP 4096 |
| SRAM0 | payload code 85028 из 98304; свободно 13276 |
| SRAM1 | payload data 520 + bss 9560 из 32768; свободно 22688 |
| SRAM1 от 0x10088000 | PSP 8192 |

После будущих ring/snapshot остаётся 2208 B SRAM1.
Изменены `boards/h4m/{sample_clock.hpp,sample_clock.cpp,clock_bus.hpp,clock_bus.cpp}`,
`system/{app_abi.hpp,sd_browser.cpp}`, CMakeLists.txt, `tools/test_sample_clock.cpp`,
`tools/host-tests/CMakeLists.txt`, README/TODO/TODO_DMR/BRINGUP,
`apps/dmr_voice/{CONTAINER.md,SOURCES.md}`. C++ обработан clang-format и semantic
spacing. Lacon/Mayhem не изменялись.

Reference: [частоты/phase/group](../portapack-mayhem.strijar/firmware/application/clock_manager.cpp),
[Si5351 encoding](../portapack-mayhem.strijar/firmware/application/hw/si5351.hpp),
[выходы pre-r6](../portapack-mayhem.strijar/firmware/common/hackrf_hal.hpp),
[HackRF USB startup](../portapack-mayhem.strijar/hackrf/firmware/hackrf_usb/hackrf_usb.c),
[CPLD SRAM loader](../portapack-mayhem.strijar/hackrf/firmware/common/cpld_jtag.c),
[Mayhem SRAM verify](../portapack-mayhem.strijar/firmware/common/cpld_xilinx.cpp).
Следующий минимальный шаг — IF clocks и pre-r6 RF power/SSP/tuning/gain;
проверить CPLD prerequisite перед подключением приоритетного live IQ producer.

## DMR RF power и SSP1 pre-r6

Владелец подтвердил предыдущую clock-сборку («Работает, продолжай»).
Её self-test не включал RF clocks: это не аппаратное подтверждение RX.
По указанию владельца отдельную аппаратную проверку промежуточных неиспользуемых
служб не запрашиваем; проверяем железо при существенной интеграции.

Добавлен M0 `rf_bus`: VAA soft-start через MCPWM, безопасный начальный
Receive/Mid/bypass RF path с выключенными усилителями и TX, IF CLK4/5 40 MHz,
SSP1 polling для MAX2837/MAX5864. ADC API допускает только shutdown/RX.
SPI completion означает завершение передачи контроллером, не наличие чипа.
MAX2837 ещё не настроен, RFFC5072 serial/tuning не реализован; live RX отсутствует.
Callback Context 48 B переименован в `rf_bus_prepare`; DMR self-test его не вызывает.

Для MCPWM APB1 временно переключается с IRC 12 MHz на IDIVC 200 MHz при
idle I2C, остановленных DMA и masked IRQ, затем восстанавливается. PWM 512 ticks,
начальная скважность 4/512, семь шагов с паузой 200 us сохраняют близкую к
Mayhem длительность импульса (~20 ns) и периода (~2,56 us), но не являются
измеренным аппаратным результатом. SSP1: MAX2837 16 bit/12,5 MHz,
MAX5864 8 bit/20 MHz. Stop после park отключает ADC, clocks/SSP1 и VAA;
ошибка сохраняет ownership и приводит к e034. PLLA/CLK7 не изменяются.

Сборка, штатные linker/ISA/import проверки и точечный host test sample_clock
прошли. Тест расширен на MS4/MS5 40 MHz, phase/drive и сохранность CLK7.
Полный QEMU/host набор повторно не запускался; новый power/SSP путь на железе
не проверен. Новых тестовых подсистем не добавляли.

```sh
export PATH=$HOME/toolchain/xpack-arm-none-eabi-gcc-15.2.1-1.1/bin:$PATH
cmake --build build -j4
cmake --build build/host --target test_sample_clock -j4
build/host/test_sample_clock
```

Сейчас перепрошивка не требуется. При следующем аппаратном этапе владелец
под работающей HackRF USB firmware выполняет:

```sh
hackrf_spiflash -i -w build/portaos.bin
```

Вместе обновить SD файлами `build/apps/hello.app` и `build/apps/dmr_voice.app`.
BIN — XIP SPI Flash, не DFU RAM. Агент Flash/SD/CPLD не записывал.

| Артефакт | Размер, B |
|---|---:|
| portaos.bin | 135928 |
| firmware M0/M4 ELF | 198216 / 19988 |
| hello.app / dmr_voice.app | 1524 / 88312 |
| DMR M0/M4 ELF | 40380 / 109788 |

| Банк LPC4320 | Секции/резерв, B |
|---|---|
| Flash M4 | vectors 320, text 7504, build-id 36, exidx 8; LMA ramfunc 220 |
| Flash M0 | vectors 192, text 119216, build-id 36, exidx 8, init_array 4; LMA data 88 |
| AHB0 | data 88, bss 4136, heap 16384, MSP 8192; gap 3968 |
| AHB1 | DMR M0 code 2652, data/bss 0; hello code/data/bss 1428/4/12 |
| ETB | M0 app PSP 8192, mailbox reserve 256, resident M4 bss 232, MSP 4096 |
| SRAM0 | payload code 85028 из 98304; свободно 13276 |
| SRAM1 | payload data 520 + bss 9560 из 32768; свободно 22688 |
| SRAM1 от 0x10088000 | PSP 8192 |

После будущих IQ ring/snapshot остаётся 2208 B SRAM1. Размеры RAM-секций
не выросли относительно предыдущего отчёта, BIN +2008 B.

Изменены `boards/h4m/{rf_bus.hpp,rf_bus.cpp,sample_clock.hpp,sample_clock.cpp}`,
`system/{app_abi.hpp,sd_browser.cpp}`, CMakeLists.txt, `tools/test_sample_clock.cpp`,
AGENTS/README/TODO/TODO_DMR/BRINGUP и `apps/dmr_voice/{CONTAINER.md,SOURCES.md}`.
C++ оформлен по semantic-c-cpp-spacing. Lacon и Mayhem не изменялись.

Reference: [VAA soft-start](../portapack-mayhem.strijar/firmware/common/gpio.cpp),
[pinout](../portapack-mayhem.strijar/firmware/common/gpio.hpp),
[RF path](../portapack-mayhem.strijar/firmware/application/rf_path.cpp),
[radio SPI](../portapack-mayhem.strijar/firmware/application/radio.cpp),
[MAX2837](../portapack-mayhem.strijar/firmware/application/hw/max2837.cpp),
[MAX5864](../portapack-mayhem.strijar/firmware/application/hw/max5864.cpp),
[IF clocks](../portapack-mayhem.strijar/firmware/application/clock_manager.cpp),
[CCU addresses](../portapack-mayhem.strijar/hackrf/firmware/libopencm3/include/libopencm3/lpc43xx/ccu.h).
Следующий минимальный шаг — MAX2837/RFFC5072 tuning/gain/LPF, затем CPLD
prerequisite и реальный IQ producer → DSP/audio с контролем потерь.

## DMR MAX2837 RX

Следующий участок этапа 4: минимальная M0 RX-служба MAX2837.
`rf_bus_prepare` после ADC shutdown записывает начальную карту MAX2837,
читает обратно 12 стабильных конфигурационных регистров и оставляет standby.
При SPI/readback failure выключает MAX2837, пытается очистить RF bus и возвращает
-6. Cleanup после M4 park сбрасывает программную готовность MAX2837.

Внутренняя configure рассчитывает PLL для LO 2,3–2,7 GHz от 40 MHz reference,
задаёт LNA 0..40 dB /8, VGA 0..62 dB /2 и фиксированный LPF RX 1,75 MHz.
Проверяет границы до I/O; настройка проходит в standby, RX не включает.
Высокая дробная часть и integer/band записываются до младшей fractional части,
которая запускает обновление PLL. Ошибка снимает готовность и переводит shutdown.
Readback подтверждает конфигурацию, не PLL lock и не физический приём.

DMR self-test всё ещё не вызывает rf_bus_prepare. Полная настройка RF зависит
от RFFC5072, routing, Fs/4/IQ inversion и CPLD. Configure ещё не имеет caller
и удаляется linker GC; её исходник скомпилирован для ARM и проверен host-тестом.
Отдельная перепрошивка этого промежуточного шага не требуется.

ARM-сборка и её штатные linker/ISA/import проверки прошли. Выполнен один
целевой test_max2837: PLL round-trip на границах диапазонов, кодирование всех
допустимых gain, порядок commit, недопустимые аргументы без I/O, failure каждого
обмена, readback mismatch и invalidate. SPI в нём — модель, не железо.
Полный host/QEMU набор повторно не запускался. Аппаратных подтверждений нет.

```sh
export PATH=$HOME/toolchain/xpack-arm-none-eabi-gcc-15.2.1-1.1/bin:$PATH
cmake --build build -j4
cmake -S tools/host-tests -B build/host
cmake --build build/host --target test_max2837 -j4
build/host/test_max2837
```

При следующем аппаратном этапе владелец под работающей HackRF USB firmware:

```sh
hackrf_spiflash -i -w build/portaos.bin
```

Вместе обновить `build/apps/hello.app` и `build/apps/dmr_voice.app` на SD.
BIN — XIP SPI Flash, не DFU RAM. Агент Flash/SD/CPLD не записывал.

| Артефакт | Размер, B |
|---|---:|
| portaos.bin | 136352 |
| firmware M0/M4 ELF | 198968 / 19988 |
| hello.app / dmr_voice.app | 1524 / 88312 |
| DMR M0/M4 ELF | 40380 / 109788 |

| Банк LPC4320 | Секции/резерв, B |
|---|---|
| Flash M4 | vectors 320, text 7504, build-id 36, exidx 8; LMA ramfunc 220 |
| Flash M0 | vectors 192, text 119640, build-id 36, exidx 8, init_array 4; LMA data 88 |
| AHB0 | data 88, bss 4136, heap 16384, MSP 8192; gap 3968 |
| AHB1 | DMR M0 code 2652, data/bss 0; hello code/data/bss 1428/4/12 |
| ETB | M0 app PSP 8192, mailbox reserve 256, resident M4 bss 232, MSP 4096 |
| SRAM0 | payload code 85028 из 98304; свободно 13276 |
| SRAM1 | payload data 520 + bss 9560 из 32768; свободно 22688 |
| SRAM1 от 0x10088000 | PSP 8192 |

BIN +424 B; размеры RAM-секций прежние. Будущие IQ ring/snapshot оставляют
2208 B SRAM1. Linker ASSERT сохранены; startup/clock tree/карта банков не менялись.

Изменены `boards/h4m/{max2837.cpp,max2837.hpp,rf_bus.cpp,rf_bus.hpp}`,
CMakeLists.txt, `tools/test_max2837.cpp`, `tools/host-tests/CMakeLists.txt`,
README/TODO/TODO_DMR/BRINGUP, `apps/dmr_voice/{CONTAINER.md,SOURCES.md}`.
C++ оформлен по semantic-c-cpp-spacing. Lacon/Mayhem не изменялись.

Reference: [MAX2837 init/PLL/filter/gain](../portapack-mayhem.strijar/firmware/application/hw/max2837.cpp),
[register fields/defaults](../portapack-mayhem.strijar/firmware/application/hw/max2837.hpp),
[gain/filter ranges](../portapack-mayhem.strijar/firmware/application/hw/max283x.hpp),
[pre-r6 RF GPIO](../portapack-mayhem.strijar/firmware/common/gpio.hpp),
[следующий RFFC5072](../portapack-mayhem.strijar/firmware/application/hw/rffc507x.cpp),
[его serial](../portapack-mayhem.strijar/firmware/application/hw/rffc507x_spi.cpp).
Следующий минимальный шаг — RFFC5072 и RX routing с согласованным Fs/4/IQ
inversion; затем подключение live IQ producer и осмысленная проверка на железе.

## DMR RFFC5072 и RX tuning

Добавлены RFFC5072 three-wire GPIO/reset/init/readback/PLL и связанная RX-служба.
Context 48 B, ABI 2 прежние; callback теперь `rf_prepare(frequency, lna, vga)`.
Допускаются 100–1000 MHz, LNA 0..40/8 dB, VGA 0..62/2 dB. Частоты за пределами
этого начального VHF/UHF диапазона отвергаются до I/O. Это не универсальный RF API.

Для Fs=2,4576 MHz analog=RF−614400 Hz; LO2=2650000000−analog/7,
LO1=analog+LO2. RFFC PLL использует первый divider, поднимающий VCO до 2,7 GHz,
prescaler /2 до 3,2 GHz, /4 выше; reference 40 MHz. Перед записью PLL ENBL=0,
после ENBL=1 запускает calibration. MAX2837 получает LO2, gain и RX LPF 1,75 MHz.
RX low-pass routing вставляет первый смеситель, Q_INVERT=1 компенсирует его
инверсию перед существующим DSP сдвигом e^(-j*pi*n/2). RF amp, TX и ANT_BIAS
не включаются. Программирование GPO1 высокого уровня в обоих банках задаёт
ANT_BIAS off; аналоговое состояние при reset/питании аппаратно не измерено.

RFFC bus: P2_6 GPIO5[6] SCLK, P6_4 GPIO3[3] SDATA, P5_4 GPIO2[13] select,
P5_5 GPIO2[14] reset. SDATA input buffer включён, turnaround на read — 2 clocks;
9 address bits +16 data bits +2 idle clocks. Паузы >=1 us на полупериод,
reset 1 us / settling 5 us. Q_INVERT — P1_18 GPIO0[13], SGPIO12.
Stop удерживает reset RFFC до отключения VAA, выключает MAX/ADC и clocks.
Неудачный cleanup сохраняет ownership; launcher после park при повторной
неудаче выдаёт e034. Readback проверяет конфигурацию, не PLL lock.

Успешная подготовка оставляет MAX2837 standby и ADC shutdown. Приложение новый
callback пока не вызывает. Совместимость CPLD и реальный IQ ещё не подтверждены;
перепрошивка сейчас не требуется. Следующий шаг — CPLD prerequisite, включение
RX/ADC и приоритетная доставка IQ в DSP/audio с контролем потерь и stop/flush.
Аппаратная проверка нужна при этой интеграции, а не для dormant callback.

ARM-сборка, штатные linker/ISA/import проверки и один целевой host test RFFC5072
прошли. Тест проверяет divider/prescaler/PLL на границах, disable-before-tune,
GPO1 off, отказ каждого обмена и readback mismatch; GPIO bus в нём заменён
моделью регистров. Электрический serial не проверен. Полный host/QEMU набор
повторно не запускался. Никаких новых аппаратных подтверждений не получено.

```sh
export PATH=$HOME/toolchain/xpack-arm-none-eabi-gcc-15.2.1-1.1/bin:$PATH
cmake --build build -j4
cmake -S tools/host-tests -B build/host
cmake --build build/host --target test_rffc5072 -j4
build/host/test_rffc5072
```

При следующем аппаратном этапе владелец под работающей HackRF USB firmware:

```sh
hackrf_spiflash -i -w build/portaos.bin
```

Одновременно заменить на SD `build/apps/hello.app` и `build/apps/dmr_voice.app`.
BIN — XIP SPI Flash, не DFU RAM. Агент Flash/SD/CPLD не записывал.

| Артефакт | Размер, B |
|---|---:|
| portaos.bin | 138048 |
| firmware M0/M4 ELF | 200292 / 19988 |
| hello.app / dmr_voice.app | 1524 / 88312 |
| DMR M0/M4 ELF | 40380 / 109788 |

| Банк LPC4320 | Секции/резерв, B |
|---|---|
| Flash M4 | vectors 320, text 7504, build-id 36, exidx 8; LMA ramfunc 220 |
| Flash M0 | vectors 192, text 121336, build-id 36, exidx 8, init_array 4; LMA data 88 |
| AHB0 | data 88, bss 4144, heap 16384, MSP 8192; gap 3960 |
| AHB1 | DMR M0 code 2652, data/bss 0; hello code/data/bss 1428/4/12 |
| ETB | M0 app PSP 8192, mailbox reserve 256, resident M4 bss 232, MSP 4096 |
| SRAM0 | payload code 85028 из 98304; свободно 13276 |
| SRAM1 | payload data 520 + bss 9560 из 32768; свободно 22688 |
| SRAM1 от 0x10088000 | PSP 8192 |

BIN +1696 B, BSS M0 +8 B; будущие IQ ring/snapshot оставляют 2208 B SRAM1.
Теперь MAX2837 configure и RFFC configure имеют caller и присутствуют в ELF.
Карты банков, startup, stack, linker ASSERT и boot PLL не изменялись.

Изменены `boards/h4m/{rffc5072.cpp,rffc5072.hpp,rf_bus.cpp,rf_bus.hpp}`,
`system/{app_abi.hpp,sd_browser.cpp}`, CMakeLists.txt, `tools/test_rffc5072.cpp`,
`tools/host-tests/CMakeLists.txt`, README/TODO/TODO_DMR/BRINGUP,
`apps/dmr_voice/{CONTAINER.md,SOURCES.md}`. C++ оформлен по semantic-c-cpp-spacing.
Lacon и Mayhem не изменялись.

Reference: [RFFC PLL/reset](../portapack-mayhem.strijar/firmware/application/hw/rffc507x.cpp),
[register fields/defaults](../portapack-mayhem.strijar/firmware/application/hw/rffc507x.hpp),
[serial](../portapack-mayhem.strijar/firmware/application/hw/rffc507x_spi.cpp),
[pinout](../portapack-mayhem.strijar/firmware/common/gpio.hpp),
[low-band LO](../portapack-mayhem.strijar/firmware/application/tuning.cpp),
[RF−Fs/4](../portapack-mayhem.strijar/firmware/application/receiver_model.cpp),
[RX routing](../portapack-mayhem.strijar/firmware/application/rf_path.cpp),
[Q_INVERT](../portapack-mayhem.strijar/firmware/common/baseband_cpld.cpp).

## DMR CPLD sync аудит

При сверке целого RX-пути найден пропуск HOST_SYNC_EN. В reference CPLD
HOST_CAPTURE зависит от `host_data_enable_i and (host_sync_latched or not
host_sync_enable)`. Унаследованный высокий HOST_SYNC_EN может блокировать
поток до внешнего sync, хотя настройка DMA прошла успешно.

M4 SGPIO prepare теперь до маршрутизации DISABLE/data переводит pre-r6
P4_8/FUNC7 GPIO5[12] в input с pull-down, отключённым pull-up (SCU 0x1f),
сбрасывает output latch только этого бита и сохраняет остальные DIR GPIO5.
Это точный режим pre-r6 board.cpp; внешнюю синхронизацию PortaOS не использует.
Q_INVERT остаётся у M0. До успешного clock/reset эти пины не трогаются.
Никакой записи CPLD gateware не добавлено.

Целевая SGPIO/DMA QEMU-проверка проходит, включая новое inherited GPIO state,
сохранность соседних GPIO5 DIR и Q_INVERT, прежние failures/stop/restart.
Сборка и штатные linker/ISA/import проверки прошли; полный DMR oracle/host
набор повторно не запускался. Физический capture ещё не проверен.

Локальные обычный HackRF USB (без SGPIO_DEBUG) и Mayhem используют
`hackrf/firmware/cpld/sgpio_if/default.xsvf`, SHA256:
`4d72c7a4e8110d05d5dde404d49ab03ea326fc39f12b50857c4fc7929fddf5f8`.
В HackRF USB startup есть SRAM load+verify. Это свидетельство совместимости
локальных сборок, не доказательство содержимого CPLD устройства после reset.
У владельца запрошены версия/путь DFU firmware либо вывод hackrf_info до PortaOS.
Автоматического JTAG read/write не добавляли.

### Проверки перед первым live RX

| Участок | Уже проверено программно | Что подтвердить на железе при интеграции |
|---|---|---|
| Si5351 | Частоты/делители, readback и I/O failure | Успешный prepare; реальный темп IQ |
| MAX2837/RFFC5072 | PLL/gain/порядок commit, readback failure | Обмен с чипами и настройка на известный сигнал |
| SSP1/three-wire GPIO/VAA | Сверка pinout/sequence с reference; электрической модели нет | Нет reset/brownout, readback проходит, повторный запуск |
| SGPIO/DMA | Capture ordering, inherited sync pin, IRQ/ring/loss/stop в модели | IQ поступает; счётчики потерь/темп/порядок I/Q |
| DSP/audio | IQ fixture и прежний речевой self-test | Известный DMR сигнал, sync/CC, затем речь без пропусков |
| Exit/повторный вход | DMA halt/ownership и park при моделируемых ошибках | Выход во время RX/audio, повторный вход без reset |

Не требуются отдельные аппаратные циклы для каждого dormant API. Следующий
минимальный шаг — уточнить фактическую boot firmware и подключить RX producer
с явным контролем отсутствия IQ/потерь, сохранив речевой self-test. Проверка на
железе нужна для связанного пути. Текущий app по-прежнему RF не включает.

```sh
export PATH=/tmp/portaos-qemu/build:$HOME/toolchain/xpack-arm-none-eabi-gcc-15.2.1-1.1/bin:$PATH
cmake --build build -j4
PYTHONNOUSERSITE=1 python3 tools/test_rx_dma.py
```

Сейчас отдельная перепрошивка не нужна. При следующем аппаратном этапе владелец
под работающей HackRF USB firmware выполняет:

```sh
hackrf_spiflash -i -w build/portaos.bin
```

Одновременно заменить `build/apps/hello.app` и `build/apps/dmr_voice.app` на SD.
BIN — XIP SPI Flash, не DFU RAM. Агент Flash/SD/CPLD не записывал.

| Артефакт | Размер, B |
|---|---:|
| portaos.bin | 138048 |
| firmware M0/M4 ELF | 200292 / 20020 |
| hello.app / dmr_voice.app | 1524 / 88312 |
| DMR M0/M4 ELF | 40380 / 109788 |

| Банк LPC4320 | Секции/резерв, B |
|---|---|
| Flash M4 | vectors 320, text 7560, build-id 36, exidx 8; LMA ramfunc 220 |
| Flash M0 | vectors 192, text 121336, build-id 36, exidx 8, init_array 4; LMA data 88 |
| AHB0 | data 88, bss 4144, heap 16384, MSP 8192; gap 3960 |
| AHB1 | DMR M0 code 2652, data/bss 0; hello code/data/bss 1428/4/12 |
| ETB | M0 app PSP 8192, mailbox reserve 256, resident M4 bss 232, MSP 4096 |
| SRAM0 | payload code 85028 из 98304; свободно 13276 |
| SRAM1 | payload data 520 + bss 9560 из 32768; свободно 22688 |
| SRAM1 от 0x10088000 | PSP 8192 |

M4 text +56 B; BIN не вырос из-за существующего промежутка до M0 image.
Размеры RAM прежние. Linker ASSERT, startup, stack и boot clocks не менялись.

Изменены `platform/lpc4320/sgpio_m4.cpp`, `tools/dmr_oracle/rx_dma.cpp`,
README/TODO/TODO_DMR/BRINGUP, `apps/dmr_voice/{CONTAINER.md,SOURCES.md}`.
C++ оформлен по semantic-c-cpp-spacing. Lacon/Mayhem не изменялись.

Reference: [pre-r6 boot GPIO/pin setup](../portapack-mayhem.strijar/firmware/chibios-portapack/boards/PORTAPACK_APPLICATION/board.cpp),
[pinout](../portapack-mayhem.strijar/firmware/common/gpio.hpp),
[CPLD capture gating](../portapack-mayhem.strijar/hackrf/firmware/cpld/sgpio_if/top.vhd),
[Mayhem XSVF selection](../portapack-mayhem.strijar/CMakeLists.txt),
[HackRF XSVF selection](../portapack-mayhem.strijar/hackrf/firmware/hackrf-common.cmake),
[HackRF SRAM load/verify](../portapack-mayhem.strijar/hackrf/firmware/common/cpld_jtag.c).


## Уточнение DFU firmware владельца

Владелец предоставил `hackrf_info` перед запуском PortaOS:

```text
Board ID Number: 2 (HackRF One)
Firmware Version: c95f6035 (API:1.13)
Part ID Number: 0xa000cb3c 0x006a476b
```

Фактическая версия USB firmware теперь известна. Локальный HackRF submodule
имеет HEAD `b80cddb56bbfd01c9a951dc5000826b53f463767`; commit `c95f6035`
в доступной локальной истории не найден. Совпадение её CPLD bitstream с
локальным `sgpio_if/default.xsvf` по этому выводу установить нельзя.
Board ID 2 означает модель HackRF One, а не аппаратную ревизию pre-r6;
Part ID также не является версией gateware. Локальный USB startup выполняет
SRAM load+verify и останавливается при ошибке, однако это свойство изученного
исходника, не доказанное свойство неизвестного бинарника c95f6035.

Для первой RX-интеграции сохраняем рабочий boot route владельца:
DFU + эта HackRF firmware → reset → PortaOS. Не добавляем автоматическую
перепрошивку CPLD. Реальный capture, темп и порядок IQ должны проверяться
при связанном аппаратном запуске; успешная настройка DMA этого не доказывает.
Изменена только документация: TODO.md, TODO_DMR.md, BRINGUP.md.
Пересборка, загрузка и повторные замеры не требуются.


## Сборка DFU c95f6035 найдена

Владелец уточнил источник: `/home/master/r1cbu/portapack-mayhem.strijar/hackrf`.
В соседнем дереве найдены два одинаковых артефакта:

- `build/hackrf/firmware/hackrf_usb/hackrf_usb.dfu`
- `build-gcc921/hackrf/firmware/hackrf_usb/hackrf_usb.dfu`

Оба размером 57884 B, содержат строку `c95f6035`, SHA256
`096866d56508f64f6df547187c942303b6aa935396123152690d3ee12e8e2258`.
Текущий Git HEAD отличается от версии сохранённой сборки; отсутствие старого
commit в доступной истории не означает неизвестное происхождение этих DFU.

Временная повторная генерация CPLD C-данных из текущего
`hackrf/firmware/cpld/sgpio_if/default.xsvf` дала побайтное совпадение с
`build/hackrf/firmware/hackrf_usb/hackrf_cpld_data.c`. Генерация шла только в
/tmp, reference не менялся. В дизассемблированном ELF этой сборки main вызывает
cpld_jtag_sram_load, при false — halt_and_flash; сама функция вызывает SRAM
write и verify. Это проверено по артефактам, а не только текущим исходникам.

В сочетании с сообщённым владельцем источником DFU и hackrf_info c95f6035
это снимает неопределённость происхождения boot firmware и её CPLD initialization.
Сохраняем рабочую последовательность DFU → HackRF firmware → reset → PortaOS.
Отдельная запись CPLD из PortaOS не требуется для этой последовательности.
Физическое сохранение/работа конфигурации после перехода к PortaOS проверяется
первым live IQ; cold boot без предварительной USB firmware этим не подтверждён.

Изменена только документация: TODO.md, TODO_DMR.md, BRINGUP.md.
PortaOS не пересобирался; устройство, Flash, SD и CPLD не записывались.
Следующий шаг — интеграция RX producer/DSP/audio и связанная аппаратная проверка.

## DMR приоритетный RX consumer

Для live RX недостаточно выполнять IQ producer между audio polls: вокодер
может занять foreground дольше допустимого интервала RX. Добавлен отдельный
RX-only consumer через PendSV без RTOS/планировщика. DMA IRQ2 priority 0x40
считает completion/error и ставит PendSV priority 0x80. PendSV может прервать
foreground FEC/вокодер, а DMA IRQ2 может прервать PendSV; повторный PendSV
ждёт завершения текущего вызова. IRQ1=0xc0, SysTick=0xe0.

DspContext 40→44 B: rx_set_worker(callback,cookie), регистрация до RX Start,
только Thread. Consumer должен выполнять ограниченный RX copy/frontend/PHY,
без ожиданий, speech decode, GUI или RX Start/Stop. Подключение самого Pipeline
будет следующим шагом; текущий app worker ещё не регистрирует и RF не включает.
Это не заявление о готовом live RX/audio.

Stop снимает callback/cookie и pending PendSV перед SGPIO pause/DMA halt;
восстанавливает прежний PendSV priority. Неудачный DMA halt сохраняет ring
ownership и запрещает park. Failed Start при незапущенном RX также снимает
предварительно зарегистрированный worker. Повторный Start действующего RX
не отбирает его callback. Resident park проверяет worker и pending exception;
вектор PendSV указывает в resident Flash. M0 Context 48 B, ABI 2 прежние.

Целевая RX QEMU-проверка прошла: реальные PendSV и IRQ2, nested IRQ2 во время
consumer, отсутствие reentry, сохранение s0 при FP-инструкции в обработчике,
Stop до исполнения pending callback, cleanup failed Start и stuck DMA Stop.
Модель проверяет управление, а не физический SGPIO. Сборка и штатные проверки
ISA/vector/linker/import прошли; полный DMR oracle/host набор не повторяли.
Новые аппаратные тесты не запрашивались; текущий self-test новый API не вызывает.

MSP остаётся 4096 B, PSP payload 8192 B. Реальные пиковый стек PHY/PendSV,
время обработки IQ и оставшийся budget audio ещё не измерены. Следующий шаг:
подключить Pipeline к worker, PCM consumer в foreground с epoch/flush,
затем RX/ADC и GUI live mode. Проверять связанный поток на железе после этого.

```sh
export PATH=/tmp/portaos-qemu/build:$HOME/toolchain/xpack-arm-none-eabi-gcc-15.2.1-1.1/bin:$PATH
cmake --build build -j4
PYTHONNOUSERSITE=1 python3 tools/test_rx_dma.py
```

Сейчас отдельная перепрошивка не нужна. Для следующей аппаратной проверки
владелец под работающей HackRF USB firmware выполняет:

```sh
hackrf_spiflash -i -w build/portaos.bin
```

Обновить одновременно SD файлами `build/apps/hello.app` и
`build/apps/dmr_voice.app`. BIN — XIP SPI Flash, не DFU RAM.
Агент Flash/SD/CPLD не записывал.

| Артефакт | Размер, B |
|---|---:|
| portaos.bin | 138048 |
| firmware M0/M4 ELF | 200292 / 24856 |
| hello.app / dmr_voice.app | 1524 / 88312 |
| DMR M0/M4 ELF | 40380 / 109788 |

| Банк LPC4320 | Секции/резерв, B |
|---|---|
| Flash M4 | vectors 320, text 7984, build-id 36, exidx 8; LMA ramfunc 220 |
| Flash M0 | vectors 192, text 121336, build-id 36, exidx 8, init_array 4; LMA data 88 |
| AHB0 | data 88, bss 4144, heap 16384, MSP 8192; gap 3960 |
| AHB1 | DMR M0 code 2652, data/bss 0; hello code/data/bss 1428/4/12 |
| ETB | M0 app PSP 8192, mailbox reserve 256, resident M4 bss 240, MSP 4096 |
| SRAM0 | payload code 85028 из 98304; свободно 13276 |
| SRAM1 | payload data 520 + bss 9560 из 32768; свободно 22688 |
| SRAM1 от 0x10088000 | PSP 8192 |

M4 text +424 B, BSS +8 B; BIN не вырос благодаря промежутку перед M0 image.
IQ ring/snapshot пока не выделены; после их будущего добавления ожидается 2208 B
SRAM1 до дополнительного состояния live consumer. Карта банков/linker ASSERT,
clock tree и DFU/XIP формат прежние; startup vector[14] теперь PendSV_Handler.

Изменены `platform/lpc4320/{rx_worker_m4.hpp,rx_worker_m4.cpp,rx_dma_m4.cpp,
sgpio_m4.cpp,boot_m4.cpp,startup.S,dispatch_m4.cpp}`, `system/dsp_abi.hpp`,
CMakeLists.txt, `tools/{test_rx_dma.py,check_dual_core.py,dmr_oracle/rx_dma.cpp}`,
README/TODO/TODO_DMR/BRINGUP, `apps/dmr_voice/{CONTAINER.md,SOURCES.md}`.
C++ оформлен по semantic-c-cpp-spacing. Lacon/Mayhem не изменялись.

Reference: [Mayhem RX thread/IRQ handoff](../portapack-mayhem.strijar/firmware/baseband/dmr/rx_thread.cpp),
[собственная очередь producer/consumer](apps/dmr_voice/pipeline.cpp),
[DMA ownership](platform/lpc4320/rx_dma_m4.cpp),
[resident startup/вектор](platform/lpc4320/startup.S).

## DMR IQ producer и PCM consumer

Добавлен live_rx на M4: PendSV consumer → RX snapshot → frontend/PHY/Pipeline,
foreground → AMBE FEC/vocoder → PCM 24 kHz stereo через существующий audio_stream.
Один Pipeline переиспользуется между self-test и live. Ring 16384 B и snapshot
4096 B теперь действительно выделены; PCM state 360 B. RX consumer обрабатывает
не больше трёх snapshot за вызов и проверяет Stop между frontend blocks.

При росте missed сбрасывается Pipeline/frontend/PHY и меняется epoch, даже если
copy вернул 0 (отброшенный блок). RX error запоминается для foreground cleanup.
Пустая очередь даёт тишину; готовые кадры декодируются только в Thread.
Смена epoch заставляет audio service вернуть AudioFlush: DMA останавливается,
буферы очищаются, локальный PCM/ramp сбрасывается, output запускается снова.
RX при flush продолжает работать. Stop снимает worker, выключает SGPIO/DMA
и лишь затем сбрасывает Pipeline. Failed stop возвращает -60 без переиспользования
буферов; resident не разрешит park. SysTick при audio также будит RX consumer,
чтобы stall/no-IQ выявлялся даже без новых DMA IRQ.

DspContext 44→48 B: mode=0 self-test, mode=1 live RX. M0 Context/ABI 2 прежние.
Resident пока задаёт mode=0: GUI и устройство продолжают прежний self-test,
RF/ADC автоматически не включаются. Следующий шаг — M0 выбор режима/частоты,
передача mode и согласованный запуск RF/ADC/DSP. Отдельная прошивка сейчас не нужна.

ARM-сборка и M4 oracle прошли. Новая проверка проводит записанный IQ8 через
реальную live_rx/Pipeline до stereo PCM: hash c6ccc60d совпадает с первыми тремя
кадрами исходного Mayhem reference.pcm после gain/interpolation. Отдельно проверены
потери IQ/flush/restart, RX error, Start failure, cancellation, stuck Stop.
RX/audio транспорт в этой проверке моделируется; реальный PendSV/DMA проверяется
существующим отдельным oracle. Прежние speech PCM, frontend/FEC/PHY и audio lifecycle
проверки прошли. Полный host ctest не запускался. Физический RX, скорость обработки
и максимальный стек PendSV пока не подтверждены.

```sh
export PATH=/tmp/portaos-qemu/build:$HOME/toolchain/xpack-arm-none-eabi-gcc-15.2.1-1.1/bin:$PATH
cmake --build build -j4
PYTHONNOUSERSITE=1 python3 tools/test_dmr_decoder.py
```

При следующем аппаратном этапе владелец под работающей HackRF USB firmware:

```sh
hackrf_spiflash -i -w build/portaos.bin
```

Одновременно заменить на SD build/apps/hello.app и build/apps/dmr_voice.app.
BIN — XIP SPI Flash, не DFU RAM. Агент Flash/SD/CPLD не записывал.

| Артефакт | Размер, B |
|---|---:|
| portaos.bin | 138048 |
| firmware M0/M4 ELF | 200292 / 24856 |
| hello.app / dmr_voice.app | 1524 / 89004 |
| DMR M0/M4 ELF | 40380 / 110576 |

| Банк LPC4320 | Секции/резерв, B |
|---|---|
| Flash M4 | vectors 320, text 7984, build-id 36, exidx 8; LMA ramfunc 220 |
| Flash M0 | vectors 192, text 121336, build-id 36, exidx 8, init_array 4; LMA data 88 |
| AHB0 | data 88, bss 4144, heap 16384, MSP 8192; gap 3960 |
| AHB1 | DMR M0 code 2652, data/bss 0; hello code/data/bss 1428/4/12 |
| ETB | M0 app PSP 8192, mailbox reserve 256, resident M4 bss 240, MSP 4096 |
| SRAM0 | payload code 85720 из 98304; свободно 12584 |
| SRAM1 | payload data 520 + bss 30400 из 32768; свободно 1848 |
| SRAM1 от 0x10088000 | PSP 8192 |

DMR app +692 B; DSP BSS +20840 B (ring/snapshot/state). Linker ASSERT проходят;
банки/стеки/startup/boot clocks не изменялись. Новая live функция включена в payload,
а не удалена linker GC, благодаря ветке mode=1 в dsp_entry.

Изменены `apps/dmr_voice/{live_rx.hpp,live_rx.cpp,pipeline.hpp,iq_test.cpp,dsp.cpp,
build.py}`, `system/dsp_abi.hpp`, `platform/lpc4320/dispatch_m4.cpp`,
`tools/{test_dmr_decoder.py,dmr_oracle/main.cpp,dmr_oracle/live_rx.cpp}`,
README/TODO/TODO_DMR/BRINGUP, `apps/dmr_voice/{CONTAINER.md,SOURCES.md}`.
C++ оформлен по semantic-c-cpp-spacing. Lacon/Mayhem не изменялись.

Reference: [RX buffer/thread](../portapack-mayhem.strijar/firmware/baseband/dmr/rx_thread.cpp),
[voice output](../portapack-mayhem.strijar/firmware/baseband/dmr/voice_output.cpp),
[Pipeline](apps/dmr_voice/pipeline.cpp), [audio queue/flush](platform/lpc4320/audio_m4.cpp).

## DMR live RX из GUI

Подключён первый полный путь M0 RF/ADC → M4 SGPIO/DMA/Pipeline → audio.
Приложение при открытии выполняет прежний IQ/речевой self-test. Кнопка Test
повторяет его; RX применяет выбранную частоту, Stop выключает RX, Exit
возвращает в браузер. Энкодер выбирает поле/кнопку, Left/Right выбирают разряд,
Up/Down меняют частоту. Поле в MHz, 100–1000 MHz, начальное значение 433.500000.
Редактирование во время RX применяется только следующим нажатием RX.
LNA/VGA фиксированы 24/32 dB; RF amp, TX и antenna bias выключены.

Launcher включает MAX2837 RX и MAX5864 Receive (0x02) только после успешной
подготовки RF и перед M4 Start. M0 передаёт mode=0/1 через конец mailbox,
старые смещения audio diagnostics сохранены. M4 проверяет mode до dispatch.
Переключение: mute → Stop/park (снятие RX worker, DMA/IRQ) → RF power off →
подготовка нового режима → Start. Codec остаётся подготовлен до выхода из app.
Fatal e033/e034 блокирует освобождение RAM при неподтверждённой остановке.
Context M0 теперь 52 B, DspContext M4 48 B; ABI 2/container v2 прежние,
но same-build проверка требует обновить firmware и оба apps одновременно.

Сборка, linker ASSERT, M0 Thumb-1 soft-float, векторы/границы/импорты проходят.
Host GUI проверяет первый flush, Test→RX→Stop→RX→Test, передачу выбранной
частоты, cleanup после RF/Start ошибок, ошибку DSP, отсутствие кодека и
ранний Exit. Полный DSP oracle проходит: запись IQ через live_rx даёт
stereo PCM c6ccc60d; RX loss/flush/error/cancel/stop, PendSV/IRQ/FPU и прежний
self-test проходят. Это программная проверка, физический RF ещё не проверен.

```sh
export PATH=$HOME/toolchain/xpack-arm-none-eabi-gcc-15.2.1-1.1/bin:$PATH
cmake --build build -j4
cmake --build build/host --target test_dmr_gui -j4
ctest --test-dir build/host -R dmr_gui_start --output-on-failure
PATH=/tmp/portaos-qemu/build:$PATH PYTHONNOUSERSITE=1 python3 tools/test_dmr_decoder.py
```

Сейчас нужен первый аппаратный тест live IQ. Сохранить проверенный boot route:
ROM DFU → HackRF USB firmware c95f6035 из указанного владельцем дерева → reset
в PortaOS. CPLD prerequisite установлен именно для этого маршрута; cold boot
отдельно не подтверждён. Под работающей USB firmware владелец выполняет:

```sh
hackrf_spiflash -i -w build/portaos.bin
```

Также заменить `build/apps/hello.app` и `build/apps/dmr_voice.app` на SD.
Агент Flash/SD/CPLD не записывал. BIN — единый XIP-образ, не DFU RAM.

1. Открыть DMR: прежний звук и `IQ + speech PCM OK`.
2. Выбрать нужную частоту, нажать RX. Даже без DMR-сигнала IQ blocks должен
   расти примерно на 1200/s (Fs 2457600, блок 2048 IQ), Lost — оставаться 0.
   Тишина без подходящего DMR-сигнала ожидаема. Наличие IQ само по себе не
   подтверждает настройку LO, правильную полярность и декодирование речи.
3. Stop → RX → Test → Exit; повторно открыть DMR. При ошибке сообщить точную
   строку `RF prepare: N`, `DSP/RF start failed` или `RX stopped: N`.
4. Затем проверить известный открытый DMR-сигнал. CC/SRC/DST и настройка
   усиления ещё не выведены; их добавление относится к следующему UI шагу.

Ограничения: pre-r6, 100–1000 MHz, фиксированные gains; физические PLL lock,
IQ-полярность, потери/временной запас и максимум стека PendSV ещё не измерены.
Этап 4 не завершён до устойчивого реального приёма речи. Следующий минимальный
шаг — получить аппаратный результат IQ/Stop/restart и устранить выявленный сбой.

| Артефакт | Размер, B |
|---|---:|
| portaos.bin | 138280 |
| firmware M0/M4 ELF | 200612 / 24856 |
| hello.app / dmr_voice.app | 1524 / 89796 |
| DMR M0/M4 ELF | 42292 / 110576 |

| Банк LPC4320 | Секции/резерв, B |
|---|---|
| Flash M4 | vectors 320, text 8000, build-id 36, exidx 8; LMA ramfunc 220 |
| Flash M0 | vectors 192, text 121568, build-id 36, exidx 8, init_array 4; LMA data 88 |
| AHB0 | data 88, bss 4144, heap 16384, MSP 8192; gap 3960 |
| AHB1 | DMR M0 code 3444, data/bss 0; hello code/data/bss 1428/4/12 |
| ETB | M0 app PSP 8192, mailbox reserve 256, resident M4 bss 240, MSP 4096 |
| SRAM0 | payload code 85720 из 98304; свободно 12584 |
| SRAM1 | payload data 520 + bss 30400 из 32768; свободно 1848 |
| SRAM1 от 0x10088000 | PSP 8192 |

В этой итерации изменены `apps/dmr_voice/main.cpp`,
`boards/h4m/rf_bus.{cpp,hpp}`, `system/{app_abi.hpp,dsp_abi.hpp,sd_browser.cpp}`,
`platform/lpc4320/{core_link.hpp,m4_payload.hpp,platform_m0.cpp,boot_m4.cpp}`,
`tools/test_dmr_gui.cpp`, AGENTS/README/TODO/TODO_DMR/BRINGUP,
`apps/dmr_voice/{CONTAINER.md,SOURCES.md}`. C++ оформлен по
semantic-c-cpp-spacing. Submodule Lacon и reference Mayhem не менялись.

Аппаратные решения сверены с локальными
[radio.cpp](../portapack-mayhem.strijar/firmware/application/radio.cpp),
[MAX2837 mode](../portapack-mayhem.strijar/firmware/application/hw/max2837.cpp),
[MAX5864 commands](../portapack-mayhem.strijar/firmware/application/hw/max5864.hpp),
[SGPIO](../portapack-mayhem.strijar/firmware/common/baseband_sgpio.cpp).
GUI использует существующий [Lacon Spinbox](lacon/src/widgets/spinbox.cpp).
Attribution RF-кода сохранена; новых библиотек/подсистем не импортировано.


## DMR RF prepare -1

Владелец сообщил `RF prepare: -1`. Это подтверждает отказ до настройки RF,
но прежний общий код не позволяет установить сработавшее условие.
В исходниках найдено неверное требование: SSP1 CCU clocks должны быть выключены
до prepare. HackRF USB firmware включает SSP1; RUN bit не означает занятость
периферии PortaOS. Такое же требование было для MCPWM внутри power_on.

В `boards/h4m/rf_bus.cpp` убраны эти два ограничения. Инициализация SSP1
(base/branch clocks → reset → engine/IRQ/DMA off) перенесена перед VAA soft-start.
MCPWM по-прежнему сбрасывается до подключения к !VAA_ENABLE. Проверки владения,
остановки RX/audio DMA и направления GPIO сохранены, коды теперь различаются:
-1 owned, -10 активна DMA ch0/ch2, -11 GPIO2[9] не output; -4 SSP1 clock/reset.
RF TX не включается. Успех исправления требует повторной аппаратной проверки.

Сверено с локальными [HackRF SSP init](../portapack-mayhem.strijar/hackrf/firmware/libopencm3/lib/lpc43xx/ssp.c),
[Mayhem SPI start](../portapack-mayhem.strijar/firmware/chibios-portapack/os/hal/platforms/LPC43xx/spi_lld.c),
[VAA soft-start](../portapack-mayhem.strijar/firmware/common/gpio.cpp).
Применён semantic-c-cpp-spacing. Lacon/Mayhem не изменялись.

```sh
cmake --build build -j4
# Владелец, под работающей HackRF USB firmware:
hackrf_spiflash -i -w build/portaos.bin
```

Обновить также оба `build/apps/{hello,dmr_voice}.app` на SD из-за нового build-id.
Сохранить маршрут DFU → проверенная USB firmware → reset. Повторить RX;
ожидаются растущие IQ blocks, либо новый конкретный код отказа. Агент носители
не записывал. Сборка, linker ASSERT, векторы/ISA и импорты прошли; DSP/GUI
не менялись, полный oracle повторно не запускали.

| Артефакт | Размер, B |
|---|---:|
| portaos.bin | 138264 |
| firmware M0/M4 ELF | 200612 / 24856 |
| hello.app / dmr_voice.app | 1524 / 89796 |
| DMR M0/M4 ELF | 42292 / 110576 |

| Банк | Секции/резерв, B |
|---|---|
| Flash M0 | vectors 192, text 121548, build-id 36, exidx 8, init_array 4; LMA data 88 |
| Flash M4 | vectors 320, text 8000, build-id 36, exidx 8; LMA ramfunc 220 |
| AHB0 | data 88, bss 4144, heap 16384, MSP 8192; gap 3960 |
| AHB1 | DMR code 3444, data/bss 0; hello code/data/bss 1428/4/12 |
| ETB | app M0 PSP 8192, mailbox reserve 256, M4 bss 240, MSP 4096 |
| SRAM0 | DSP code 85720 / 98304 |
| SRAM1 | DSP data 520 + bss 30400 / 32768; свободно 1848; PSP 8192 от 0x10088000 |

Изменены `boards/h4m/rf_bus.cpp`, README, TODO, TODO_DMR и BRINGUP.
Live IQ, реальная DMR-речь и аппаратный временной запас пока не подтверждены.


## DMR MAX2837 readback

После исправления SSP1/MCPWM clocks владелец получил `RF prepare: -6`.
Выполнение дошло до MAX2837 init; физический IQ пока не получен. Старый код
не различал SPI write/read и несовпадение регистра, поэтому точная причина
того отказа не установлена.

Найдено отличие от локального [HackRF MAX2837 self-test](../portapack-mayhem.strijar/hackrf/firmware/common/max2837.c):
`max2837_regs_skip_verify` исключает 1,25,27,30,31. PortaOS ошибочно включал
регистр 1 в полное сравнение при init и настройке LNA. Теперь его запись
сохранена, но readback не сравнивается; остальные стабильные регистры
проверяются по-прежнему. Остальные четыре исключения уже не входили в наш набор.
Порядок Shutdown→write→verify→Standby не менялся; SPI speed/pinout также прежние.
Настройка LNA сверена с [Mayhem MAX2837](../portapack-mayhem.strijar/firmware/application/hw/max2837.cpp).

Чтобы следующий отказ не был снова общим -6, init теперь возвращает:

| RF prepare | Причина |
|---|---|
| -(100 + номер регистра) | SPI write не завершён |
| -(200 + номер регистра) | SPI read не завершён |
| -(300 + номер регистра) | Readback не совпал с записанным значением |
| -400 | Не удалось перейти в standby |

Например, -300 — несовпадение регистра 0. Любой отказ снимает ready,
выключает MAX и запускает прежний cleanup RF. Успех SPI не считается
подтверждением PLL lock или живого приёма.

Целевой host-тест подставляет несовпадающий readback регистра 1; init и
настройка LNA проходят. Ошибки write/read и несовпадение стабильного регистра
по-прежнему отклоняются с shutdown. Сборка, linker ASSERT, ISA/векторы и
same-build imports проходят. Полный DSP oracle не повторялся: DSP не менялся.
C++ оформлен по semantic-c-cpp-spacing. Submodules/reference не изменялись.

```sh
cmake --build build -j4
cmake --build build/host --target test_max2837 -j4
ctest --test-dir build/host -R '^max2837$' --output-on-failure
# Владелец под работающей HackRF USB firmware:
hackrf_spiflash -i -w build/portaos.bin
```

Обновить оба `build/apps/{hello,dmr_voice}.app` на SD. Boot route прежний:
DFU → проверенная USB firmware → reset. Следующий минимальный шаг — RX:
рост IQ blocks либо точный новый код ошибки. Агент носители не записывал.
Аппаратный результат исправления, live IQ и DMR-речь пока не подтверждены.

| Артефакт | Размер, B |
|---|---:|
| portaos.bin | 138280 |
| firmware M0/M4 ELF | 200612 / 24856 |
| hello.app / dmr_voice.app | 1524 / 89796 |
| DMR M0/M4 ELF | 42292 / 110576 |

| Банк | Секции/резерв, B |
|---|---|
| Flash M0 | vectors 192, text 121568, build-id 36, exidx 8, init_array 4; LMA data 88 |
| Flash M4 | vectors 320, text 8000, build-id 36, exidx 8; LMA ramfunc 220 |
| AHB0 | data 88, bss 4144, heap 16384, MSP 8192; gap 3960 |
| AHB1 | DMR code 3444, data/bss 0; hello code/data/bss 1428/4/12 |
| ETB | app M0 PSP 8192, mailbox reserve 256, M4 bss 240, MSP 4096 |
| SRAM0 | DSP code 85720 / 98304 |
| SRAM1 | DSP data 520 + bss 30400 / 32768; свободно 1848; PSP 8192 от 0x10088000 |

Изменены `boards/h4m/{max2837.cpp,max2837.hpp,rf_bus.cpp}`,
`tools/test_max2837.cpp`, README, TODO, TODO_DMR, BRINGUP,
`apps/dmr_voice/SOURCES.md`.


## DMR SGPIO Start

Владелец сообщил `RX stopped: -46`. Это live_rx преобразовал SGPIO Start -6;
RF prepare прошёл, но наличие IQ/DMR-речи не подтверждено. Прежний код объединял
несколько причин, поэтому точная сработавшая проверка неизвестна.

В prepare найдено ошибочное требование: работающий BASE_PERIPH должен уже
иметь IDIVC источником. Теперь допустим унаследованный иной источник:
при idle DMA и остановленных slices выбирается IDIVC с AUTOBLOCK, затем
проверяется clock ACK и выполняется reset. Проверка рабочего M4 clock profile
сохранена. Унаследованный активный захват по-прежнему отвергается до изменения
источника; работающую DMA/состояние чужого capture не сбрасываем.

Коды SGPIO Start разделены, на GUI они отображаются так:

| RX stopped | Причина |
|---|---|
| -47 | Рабочий M4 clock profile не соответствует IDIVC |
| -48 | Нет ACK тактовой ветви SGPIO |
| -49 | Нет ACK reset SGPIO |
| -50 | Readback slices/output после Start не совпал |

Целевой QEMU-тест проверяет inherited enabled PLL1 base → IDIVC, ошибочный
M4 profile, clock/reset timeout, прежние SGPIO/DMA start/stop и PendSV/FPU.
Он прошёл. Модель регистров не заменяет проверку физической тактовой схемы.
Сборка, linker ASSERT, ISA/векторы и импорты прошли; полный DSP oracle не повторялся.

```sh
PATH=/tmp/portaos-qemu/build:$PATH PYTHONNOUSERSITE=1 python3 tools/test_rx_dma.py
cmake --build build -j4
# Владелец под работающей HackRF USB firmware:
hackrf_spiflash -i -w build/portaos.bin
```

Обновить также оба `build/apps/{hello,dmr_voice}.app` на SD. Маршрут загрузки:
DFU → проверенная USB firmware → reset. Следующий шаг — повторить RX и проверить
IQ blocks/Lost либо получить конкретный код отказа. Агент носители не записывал.

| Артефакт | Размер, B |
|---|---:|
| portaos.bin | 138280 |
| firmware M0/M4 ELF | 200612 / 24840 |
| hello.app / dmr_voice.app | 1524 / 89796 |
| DMR M0/M4 ELF | 42292 / 110576 |

| Банк | Секции/резерв, B |
|---|---|
| Flash M0 | vectors 192, text 121568, build-id 36, exidx 8, init_array 4; LMA data 88 |
| Flash M4 | vectors 320, text 7960, build-id 36, exidx 8; LMA ramfunc 220 |
| AHB0 | data 88, bss 4144, heap 16384, MSP 8192; gap 3960 |
| AHB1 | DMR code 3444, data/bss 0; hello code/data/bss 1428/4/12 |
| ETB | app M0 PSP 8192, mailbox reserve 256, M4 bss 240, MSP 4096 |
| SRAM0 | DSP code 85720 / 98304 |
| SRAM1 | DSP data 520 + bss 30400 / 32768; свободно 1848; PSP 8192 от 0x10088000 |

Изменены `platform/lpc4320/sgpio_m4.cpp`, `tools/dmr_oracle/rx_dma.cpp`,
README/TODO/TODO_DMR/BRINGUP. Форматирование — semantic-c-cpp-spacing.
Lacon и Mayhem не менялись. Reference:
[SGPIO init/resources](../portapack-mayhem.strijar/firmware/common/baseband_sgpio.cpp),
[CCU addresses](../portapack-mayhem.strijar/hackrf/firmware/libopencm3/include/libopencm3/lpc43xx/ccu.h),
[CGU PERIPH](../portapack-mayhem.strijar/hackrf/firmware/libopencm3/include/libopencm3/lpc43xx/cgu.h).
Live IQ, временной запас и реальная DMR-речь остаются непроверенными.


## DMR fatal snapshot

Владелец: RX запускается, IQ blocks/Lost остаются 0, RX LED постоянно мигает;
при Stop GUI зависает, мигание продолжается. Код не мигает LED при обычном RX:
это fatal path. По нулевым счётчикам нельзя определить, отсутствует ли входной
IQ или M4 остановился до публикации результатов. Причина ещё не установлена.

Добавлена диагностика, **не исправление причины live RX**. Fault_Handler
сохраняет исходный frame pointer/EXC_RETURN/IPSR перед переключением на
аварийный стек в другом банке. C++ проверяет границы basic/extended FP frame,
не разыменовывает frame при stacking/unstacking/lazy-FP ошибке и не обращается
к mailbox раннего boot. При runtime exception в существующие audio[4]
публикуются CFSR/PC/LR/EXC, затем result=-1000. running остаётся 1:
неподтверждённая остановка DMA/IRQ не превращается в park.
Resident halt (включая e031) публикует status/DMA enabled/RX config/NVIC ISER0.

M0 читает snapshot после acquire barrier. При fatal приложение показывает
`M4 fatal: reset required` и четыре строки C/P/L/X; звук mute, память app
остаётся занятой, Stop/Exit больше не вызывают cooperative Stop уже погибшего M4.
Это не восстановление после ошибки: нужен аппаратный reset. Если M4 просто
завис без входа в fatal path, snapshot не появится; существующий timeout остаётся.

| Строка | Exception | Resident halt |
|---|---|---|
| C | CFSR | halt status, например 0000e031 |
| P | stacked PC | DMA enabled channels |
| L | stacked LR | RX DMA config |
| X | interrupted IPSR в старших 16 бит, handler IPSR в младших | NVIC ISER0 |

Целевой host GUI тест проверяет snapshot, mute и отсутствие вызова Stop/reload
после fatal, включая нажатия Stop/Exit. Временный QEMU harness
`/tmp/portaos-fault-check.{cpp,S,elf}` вызвал реальную функцию записи snapshot
с basic/extended frames, недостаточным остатком банка и ранним boot frame;
проверены поля и сохранение running. Это не воспроизведение аппаратного fault.
ASM вход проверен по дизассемблеру. Полный DSP oracle не повторялся.
Сборка, linker ASSERT, ISA/векторы/imports проходят.

```sh
cmake --build build -j4
cmake --build build/host --target test_dmr_gui -j4
ctest --test-dir build/host -R '^dmr_gui_start$' --output-on-failure
# Владелец под работающей HackRF USB firmware:
hackrf_spiflash -i -w build/portaos.bin
```

Обновить оба `build/apps/{hello,dmr_voice}.app` на SD, boot route прежний:
DFU → проверенная USB firmware → reset. Открыть DMR, нажать RX и передать
четыре строки C/P/L/X, если появился fatal экран. Не нужно повторно проверять
все приложения или пытаться выйти через Stop. Агент носители не записывал.
Следующий минимальный шаг — по snapshot найти конкретное место в ELF,
исправить причину и затем проверить IQ/Stop. Работоспособный live RX не заявляется.

| Артефакт | Размер, B |
|---|---:|
| portaos.bin | 138288 |
| firmware M0/M4 ELF | 200612 / 25028 |
| hello.app / dmr_voice.app | 1524 / 90060 |
| DMR M0/M4 ELF | 42556 / 110576 |

| Банк | Секции/резерв, B |
|---|---|
| Flash M0 | vectors 192, text 121572, build-id 36, exidx 8, init_array 4; LMA data 88 |
| Flash M4 | vectors 320, text 8248, build-id 36, exidx 8; LMA ramfunc 220 |
| AHB0 | data 88, bss 4144, heap 16384, MSP 8192; gap 3960 |
| AHB1 | DMR code 3708, data/bss 0; hello code/data/bss 1428/4/12 |
| ETB | app M0 PSP 8192, mailbox reserve 256, M4 bss 240, MSP 4096 |
| SRAM0 | DSP code 85720 / 98304 |
| SRAM1 | DSP data 520 + bss 30400 / 32768; свободно 1848; PSP 8192 от 0x10088000 |

Изменены `platform/lpc4320/{startup.S,boot_m4.cpp,platform_m0.cpp}`,
`system/dsp_abi.hpp`, `apps/dmr_voice/{main.cpp,CONTAINER.md}`,
`tools/test_dmr_gui.cpp`, README/TODO/TODO_DMR/BRINGUP.
C++ оформлен по semantic-c-cpp-spacing. Lacon/Mayhem не изменялись.
Reference: [локальный Cortex-M SCB](../portapack-mayhem.strijar/hackrf/firmware/libopencm3/include/libopencm3/cm3/scb.h),
[существующая fatal LED индикация](platform/lpc4320/boot_trace.cpp),
[карта MSP/boot stack](platform/lpc4320/m4.ld).


## DMR RX DMA abort

Владелец передал `C 0000e031 P 00000001 L 00061001 X 00000002`.
В формате предыдущей сборки это resident отказ park, DMA ch0 включена,
CONFIG содержит ENABLE/HALT/ACTIVE, IRQ2 уже отключён. CPU exception не было.
Нулевые IQ blocks ещё не доказывают отсутствие отдельных DMA transfers.

В RX Stop найден ранний возврат при timeout HALT, до очистки ENABLE. В отличие
от него audio stop уже переходил к disable даже после timeout; локальный
Mayhem Channel::disable также очищает ENABLE. Теперь RX сначала ограниченно
ждёт drain, затем всегда очищает ENABLE и отдельно ждёт ACTIVE/ENABLE/ENBLDCHNS=0.
На RX Stop остаток семплов отбрасывается намеренно. Descriptors/ring/IRQ ownership
освобождаются только после этой проверки; если active не снялся, остаются -5,
запрет park и fatal snapshot. Reset всего GPDMA и вмешательства в audio ch2 нет.

До abort сохраняются RX control/destination/LLI/config. При -42/-43/-44 GUI
показывает `RX stopped: N` в строке кодека и эти четыре слова как C/P/L/X.
Если вновь fatal e031, его формат теперь C=status, P=RX control,
L=RX config, X=RX destination. Exception snapshot не изменён.
По младшим 12 битам control и destination можно увидеть, дошла ли запись
до первого блока, даже если ни одного полного блока ещё не опубликовано.

Целевой QEMU RX тест прошёл: HALT timeout → ENABLE clear → ACTIVE clear даёт
успешный Stop; полностью stuck ACTIVE сохраняет владение и запрещает restart.
Прежние RX/SGPIO/PendSV проверки и изоляция ch2 проходят. Целевой GUI тест
проверяет показ RX DMA snapshot и прежний fatal экран. Сборка, linker ASSERT,
векторы/ISA/imports прошли; полный DSP oracle не повторялся.

```sh
PATH=/tmp/portaos-qemu/build:$PATH PYTHONNOUSERSITE=1 python3 tools/test_rx_dma.py
cmake --build build -j4
cmake --build build/host --target test_dmr_gui -j4
ctest --test-dir build/host -R '^dmr_gui_start$' --output-on-failure
# Владелец под работающей HackRF USB firmware:
hackrf_spiflash -i -w build/portaos.bin
```

Обновить также оба `build/apps/{hello,dmr_voice}.app` на SD. Boot route прежний:
DFU → проверенная USB firmware → reset. Следующий шаг — повторный RX:
сообщить строку RX stopped/fatal и C/P/L/X, если поток не появился.
Саму причину отсутствия IQ ещё не установили. Аппаратный результат исправления
Stop не подтверждён; агент Flash/SD/CPLD не записывал.

| Артефакт | Размер, B |
|---|---:|
| portaos.bin | 138288 |
| firmware M0/M4 ELF | 200612 / 25028 |
| hello.app / dmr_voice.app | 1524 / 90124 |
| DMR M0/M4 ELF | 42716 / 110576 |

| Банк | Секции/резерв, B |
|---|---|
| Flash M0 | vectors 192, text 121572, build-id 36, exidx 8, init_array 4; LMA data 88 |
| Flash M4 | vectors 320, text 8296, build-id 36, exidx 8; LMA ramfunc 220 |
| AHB0 | data 88, bss 4144, heap 16384, MSP 8192; gap 3960 |
| AHB1 | DMR code 3772, data/bss 0; hello code/data/bss 1428/4/12 |
| ETB | app M0 PSP 8192, mailbox reserve 256, M4 bss 240, MSP 4096 |
| SRAM0 | DSP code 85720 / 98304 |
| SRAM1 | DSP data 520 + bss 30400 / 32768; свободно 1848; PSP 8192 от 0x10088000 |


Изменены `platform/lpc4320/{rx_dma_m4.cpp,boot_m4.cpp}`, `system/dsp_abi.hpp`,
`apps/dmr_voice/{main.cpp,CONTAINER.md}`, `tools/{dmr_oracle/rx_dma.cpp,test_dmr_gui.cpp}`,
README/TODO/TODO_DMR/BRINGUP. Форматирование — semantic-c-cpp-spacing.
Lacon/Mayhem не изменялись. Reference:
[Mayhem DMA disable](../portapack-mayhem.strijar/firmware/common/gpdma.hpp),
[Mayhem RX DMA](../portapack-mayhem.strijar/firmware/baseband/baseband_dma.cpp),
[существующий audio stop](platform/lpc4320/audio_m4.cpp).


## DMR SGPIO DMA order

Владелец передал `C 0000e031 P 8a4803ff L 00061001 X 100826e4`.
В текущем формате P — RX control: transfersize=1023 вместо начальных 1024.
По dsp.map ring находится в 0x100826e0, поэтому destination=ring+4.
Это подтверждает продвижение DMA counters на одно слово, но не достоверность
записанного IQ. ENABLE/HALT/ACTIVE остались выставлены; прошлый abort не помог.

Сверены master selection и memory map: исходный SGPIO master 0 / memory master 1
совпадает с Mayhem. Буфер и bus master не менялись. В
[NXP UM10503](https://community.nxp.com/pwmxy87654/attachments/pwmxy87654/lpc/35170/1/UM10503.pdf),
§21.6.20 (Table 350), сброс ENABLE завершает текущую AHB-транзакцию прежде,
чем канал станет disabled. Поэтому он не гарантирует прекращение зависшего
bus access. Саму причину незавершения транзакции snapshot ещё не устанавливает.
Локальная копия руководства: `/tmp/portaos-um10503.pdf`.

Найдено расхождение с Mayhem BasebandThread: он сначала конфигурирует и
включает slices, затем вооружает DMA и разрешает поток; при выходе выключает
DMA перед streaming_disable. PortaOS вооружал DMA до slices, а при Stop
останавливал capture/slices до DMA. Приведено к reference:

1. Start: slices работают при HOST_DISABLE=1; DMA armed; HOST_DISABLE=0.
2. Stop: worker снят; DMA HALT/disable и подтверждение quiescence; только затем
   HOST_DISABLE=1 и slices off. При failed DMA Stop SGPIO ownership/capture
   сохраняются; ложный park и повторное использование RAM запрещены.

Это исправление порядка, а не доказанная первопричина аппаратного зависания.
Целевой QEMU-тест проверил последовательность, включая модель незавершённой
передачи, требующей работающего capture, и прежний полностью stuck ACTIVE.
Реальный LPC4320 bus bridge эта модель не воспроизводит. Сборка, linker ASSERT,
векторы/ISA/imports прошли; полный DSP oracle повторно не запускался.

```sh
PATH=/tmp/portaos-qemu/build:$PATH PYTHONNOUSERSITE=1 python3 tools/test_rx_dma.py
cmake --build build -j4
# Владелец под работающей HackRF USB firmware:
hackrf_spiflash -i -w build/portaos.bin
```

Обновить также оба `build/apps/{hello,dmr_voice}.app` на SD, несмотря на прежние
размеры: build-id изменился. Boot route DFU → проверенная USB firmware → reset.
Следующий шаг — повторный RX: IQ/Lost и Stop либо новая строка ошибки и C/P/L/X.
Агент носители не записывал. Live IQ/речь и аппаратный эффект этой правки пока
не подтверждены.

| Артефакт | Размер, B |
|---|---:|
| portaos.bin | 138288 |
| firmware M0/M4 ELF | 200612 / 25028 |
| hello.app / dmr_voice.app | 1524 / 90124 |
| DMR M0/M4 ELF | 42716 / 110576 |

| Банк | Секции/резерв, B |
|---|---|
| Flash M0 | vectors 192, text 121572, build-id 36, exidx 8, init_array 4; LMA data 88 |
| Flash M4 | vectors 320, text 8296, build-id 36, exidx 8; LMA ramfunc 220 |
| AHB0 | data 88, bss 4144, heap 16384, MSP 8192; gap 3960 |
| AHB1 | DMR code 3772, data/bss 0; hello code/data/bss 1428/4/12 |
| ETB | app M0 PSP 8192, mailbox reserve 256, M4 bss 240, MSP 4096 |
| SRAM0 | DSP code 85720 / 98304 |
| SRAM1 | DSP data 520 + bss 30400 / 32768; свободно 1848; PSP 8192 от 0x10088000 |



Изменены `platform/lpc4320/sgpio_m4.cpp`, `system/dsp_abi.hpp`,
`tools/dmr_oracle/rx_dma.cpp`, `apps/dmr_voice/CONTAINER.md`,
README/TODO/TODO_DMR/BRINGUP. Форматирование — semantic-c-cpp-spacing.
Lacon/Mayhem не изменялись. Локальные reference:
[порядок запуска/выхода](../portapack-mayhem.strijar/firmware/baseband/baseband_thread.cpp),
[streaming_disable](../portapack-mayhem.strijar/firmware/common/baseband_sgpio.hpp),
[master selection](../portapack-mayhem.strijar/firmware/baseband/baseband_dma.cpp).


## DMR HackRF SGPIO

Владелец повторил проверку предыдущей итерации и снова получил
`C 0000e031 P 8a4803ff L 00061001 X 100826e4`. Перестановка запуска/остановки
не устранила зависание после первого DMA-слова. По его указанию теперь
используется добавленный им подмодуль HackRF с вложенным libopencm3.

M4 компилирует неизменённые `hackrf/firmware/common/{sgpio.c,gpio_lpc.c}`.
Выбрана single-slice RX конфигурация. В отличие от прежней локальной реализации,
upstream выставляет OEN SGPIO14 для внутреннего DMA request и CTRL_ENABLE=0x89
(A/D/H; D оставлен как в upstream для SCT clockout). Это реальное отличие
настройки, но его связь с наблюдавшимся зависанием ещё не доказана.
Настройка slices, output mux и разрешение потока делегированы upstream.
В PortaOS остаются pinmux/clock/reset, ограниченные ожидания, DMA ring/worker,
проверки владения и запрет освобождения памяти при stuck ACTIVE.
Q_INVERT берётся из уже настроенного M0 GPIO и сохраняется драйвером.
`detected_platform()` — явный адаптер фиксированной платы pre-r6, не autodetect.
C API вызовы помечены nothrow после проверки их реализаций; параметры exceptions
и RTTI для C++/Lacon не менялись.

Подмодули не редактировались и не переключались: HackRF
`b80cddb56bbfd01c9a951dc5000826b53f463767`, libopencm3
`cfc2f3451486f6f05cc5e05ff6b5308269980fe3`. В индексе владельца gitlink HackRF
пока отличается от checkout (`git submodule status` показывает `+`);
сборка использует именно указанный checkout. Агент индекс не менял.
Происхождение и лицензии — [SOURCES.md](apps/dmr_voice/SOURCES.md#resident-sgpio-через-подмодуль-hackrf).

Проверено: полная сборка firmware/apps, linker ASSERT, M0/M4 ISA/векторы/imports,
инициализация новых .data/.bss штатным startup. Целевой QEMU RX тест теперь
компилирует настоящий `sgpio.c` как C, подменяя только MMIO и GPIO-доступы
моделью. Проверены Start/Stop/restart, порядок DMA, Q inversion, ошибки/таймауты,
изоляция audio channel 2 и запрет park при незавершённом DMA.
Это не эмуляция аппаратного LPC4320 SGPIO/AHB. DSP oracle и весь host suite
повторно не запускались: DSP/GUI в этой итерации не менялись.

```sh
cmake --build build -j4
PATH=/tmp/portaos-qemu/build:$PATH PYTHONNOUSERSITE=1 python3 tools/test_rx_dma.py
# Владелец под работающей проверенной HackRF USB firmware:
hackrf_spiflash -i -w build/portaos.bin
```

Также заменить оба `build/apps/hello.app` и `build/apps/dmr_voice.app` на SD:
новый firmware build-id требует согласованных apps. BIN — XIP, не ROM DFU RAM.
Следующий минимальный аппаратный шаг: RX → рост IQ blocks → Stop → повторный RX.
При ошибке сохранить C/P/L/X. Изменение существенно для RX, поэтому эта проверка
нужна; приём речи и cold boot пока не подтверждены. Агент носители не записывал.

| Артефакт | Размер, B |
|---|---:|
| portaos.bin | 138288 |
| firmware M0/M4 ELF | 200612 / 25792 |
| hello.app / dmr_voice.app | 1524 / 90124 |
| DMR M0/M4 ELF | 42716 / 110576 |

| Банк | Секции/резерв, B |
|---|---|
| Flash M0 | vectors 192, text 121572, build-id 36, exidx 8, init_array 4; LMA data 88 |
| Flash M4 | vectors 320, text 8604, build-id 36, exidx 8; LMA ramfunc 220, data 16; всего с padding 9208 / 16384 |
| AHB0 | data 88, bss 4144, heap 16384, MSP 8192; gap 3960 |
| AHB1 | DMR code 3772, data/bss 0; hello code/data/bss 1428/4/12 |
| ETB | app M0 PSP 8192, mailbox reserve 256, M4 data 16 + bss 248, MSP 4096; M4 gap 3576 |
| SRAM0 | DSP code 85720 / 98304; boot ramfunc 220 переиспользуется после старта |
| SRAM1 | DSP data 520 + bss 30400 / 32768; свободно 1848; PSP 8192 от 0x10088000 |

Изменены в этой итерации: `CMakeLists.txt`, `boards/h4m/hackrf_platform.cpp`,
`platform/lpc4320/sgpio_m4.cpp`, `tools/test_rx_dma.py`,
`tools/dmr_oracle/{rx_dma.cpp,hackrf_mmio.h}`, `README.md`, `TODO.md`,
`TODO_DMR.md`, `BRINGUP.md`, `apps/dmr_voice/SOURCES.md`.
Добавление `.gitmodules`/gitlink выполнено владельцем. Lacon/Mayhem не изменены.
Локальные reference:
[HackRF SGPIO](hackrf/firmware/common/sgpio.c),
[HackRF GPIO](hackrf/firmware/common/gpio_lpc.c),
[Mayhem SGPIO](../portapack-mayhem.strijar/firmware/common/baseband_sgpio.cpp),
[Mayhem pre-r6 board](../portapack-mayhem.strijar/firmware/chibios-portapack/boards/PORTAPACK_APPLICATION/board.cpp),
[PortaOS startup](platform/lpc4320/startup.S).


## DMR DMA source master 1

**Историческая гипотеза отклонена:** общее описание §21.3/21.4 недостаточно
для вывода о доступе master 1 к SGPIO. Figure 12 показывает отсутствие соединения;
аппаратный результат -42 и отмена изменения описаны ниже.

После подключения upstream SGPIO владелец снова получил
`C 0000e031 P 8a4803ff L 00061001 X 100826e4`. Замена SGPIO не решила
проблему. Снимок хранит состояние перед попыткой abort: он показывает уменьшение
счётчика на одно слово и destination=ring+4, но не определяет, какая именно
AHB-транзакция не завершилась и записан ли достоверный IQ.

Сверены адрес REG_SS0=0x40101100, DMAMUXPER0=2, word/single burst,
P2M DMA-controlled flow, source/destination increment и master selection.
Прежняя конфигурация совпадает с локальным Mayhem. UM10503 §21.3/21.4 разрешает
master 1 доступ к памяти и периферии; §21.6.19 описывает CONTROL.S (бит 24).
Для изоляции пути доступа изменён только CONTROL.S: SGPIO теперь читается через
master 1, запись SRAM1 тоже остаётся через master 1. LLI fetch остаётся master 0.
Начальный CONTROL=0x8b480400; при той же позиции остановки P станет 0x8b4803ff.
Это **диагностическая гипотеза**, не доказанная ошибка master 0 и не утверждение
о дефекте LPC4320. Потенциальное изменение пропускной способности общей шины
тоже требует проверки по IQ/Lost на устройстве.

Сборка, linker ASSERT и штатные проверки ISA/imports прошли. Целевой QEMU RX
прошёл с новым CONTROL и прежними сценариями ошибок/Stop/restart. Он проверяет
программную последовательность и lifetime, но не физический bus bridge.
Полные DSP/GUI тесты повторно не запускались. Submodules не изменялись.

```sh
cmake --build build -j4
PATH=/tmp/portaos-qemu/build:$PATH PYTHONNOUSERSITE=1 python3 tools/test_rx_dma.py
# Владелец под работающей проверенной HackRF USB firmware:
hackrf_spiflash -i -w build/portaos.bin
```

Заменить оба apps на SD: `build/apps/hello.app` и `build/apps/dmr_voice.app`.
Несмотря на прежние размеры, build-id новый. Следующий минимальный шаг — RX,
рост IQ blocks, Stop и повторный RX; при ошибке сообщить весь C/P/L/X.
Агент Flash/SD/CPLD не записывал. Live RX/речь по-прежнему не подтверждены.

Размеры: BIN 138288 B; firmware ELF M0/M4 200612/25792 B;
hello.app 1524 B, DMR app 90124 B; DMR M0/M4 ELF 42716/110576 B.

| Банк | Секции/резерв, B |
|---|---|
| Flash M0 | vectors 192, text 121572, build-id 36, exidx 8, init_array 4; LMA data 88 |
| Flash M4 | vectors 320, text 8604, build-id 36, exidx 8; LMA ramfunc 220, data 16; всего с padding 9208 / 16384 |
| AHB0 | data 88, bss 4144, heap 16384, MSP 8192; gap 3960 |
| AHB1 | DMR code 3772, data/bss 0; hello code/data/bss 1428/4/12 |
| ETB | app M0 PSP 8192, mailbox reserve 256, M4 data 16 + bss 248, MSP 4096; M4 gap 3576 |
| SRAM0 | DSP code 85720 / 98304; boot ramfunc 220 переиспользуется |
| SRAM1 | DSP data 520 + bss 30400 / 32768; свободно 1848; PSP 8192 от 0x10088000 |

Изменены `platform/lpc4320/rx_dma_m4.cpp`, `tools/dmr_oracle/rx_dma.cpp`,
`README.md`, `TODO.md`, `TODO_DMR.md`, `BRINGUP.md`.
Reference: [локальный Mayhem baseband DMA](../portapack-mayhem.strijar/firmware/baseband/baseband_dma.cpp),
[рабочий audio DMA](platform/lpc4320/audio_m4.cpp),
[HackRF SGPIO](hackrf/firmware/common/sgpio.c),
[UM10503](https://community.nxp.com/pwmxy87654/attachments/pwmxy87654/lpc/35170/1/UM10503.pdf)
(локально `/tmp/portaos-um10503.pdf`, §21.3, §21.4, §21.6.19).


## DMR DMA bus probes

Владелец сообщил `RX stopped -42, C 8b480400 P 100826e0 L 2000e158 X 00041000`.
В формате обычной RX-ошибки это control/destination/LLI/config. Счётчик остаётся
1024, destination на начале ring; status -42 соответствует DMA raw error (-2).
В сохранённом config HALT установлен, ENABLE/ACTIVE сняты. Это отличается от
прежнего fatal e031. Проверка варианта source master 1 закончилась неуспехом.

Повторно изучена **графическая** Figure 12 UM10503 (стр. 45): мост к SGPIO
подключён к DMA master 0, а не master 1. Истолкование общего текста §21.3/21.4
в прошлой итерации было ошибочным. Source возвращён на master 0.
Первоначальное предположение этой итерации о недоступности ETB для master 0
тоже отброшено после увеличения рисунка: к банкам памяти подключены оба master.
LLI fetch остаётся через master 0; менять его на основании этого предположения
не стали. Причина первоначального зависания после первого слова пока не доказана.

Вместо следующей перестановки параметров перед каждым RX выполняются две
короткие конечные DMA-пробы при HOST_DISABLE=1:

1. Четыре слова RAM→RAM внутри уже выделенного SRAM1 ring, source master 0,
   destination master 1. Назначение предварительно инвертируется относительно
   источника; после TC и подтверждения quiescence содержимое сравнивается.
2. Четыре чтения REG_SS0→RAM через те же masters, source increment off.
   Это проверяет завершение bus accesses, а не качество IQ.

Обе используют M2M flow (без SGPIO request), LLI=0, IRQ выключен и таймаут 1 ms
по TIMER0. После успеха четыре затронутых слова восстанавливаются; RX запускается
в прежнем P2M режиме только после обеих проб. Новых статических буферов нет:
временно используются четыре слова на стеке и начало существующего ring.
Ошибка RAM-пробы возвращает -11 (GUI -51), SGPIO-пробы -12 (GUI -52).
Любая ошибка оставляет владение DMA до штатного Stop. Если канал действительно
застрял, сохраняется fatal e031 и запрет park/reuse; SGPIO при failed Start
не останавливается поверх ещё занятого DMA.

При fatal снимок probe различим по P: RAM control начинается с 8e48, SGPIO —
8a48; начальный count=4 вместо 1024. При обычной остановке те же control биты
будут в C, L=0. Если пробы проходят и ошибка возникает лишь на живом потоке,
остаётся исследовать периферийные запросы, режим P2M и переходы LLI.

Сборка firmware/apps, linker ASSERT и штатные проверки ISA/imports прошли.
Целевой QEMU RX проверяет обе успешные пробы, ошибки каждой пробы, stuck ACTIVE,
сохранение ownership/SGPIO, Stop и restart, прежние IRQ/PendSV/ring сценарии.
Он моделирует MMIO и не доказывает аппаратную работоспособность. Полные DSP/GUI
тесты не повторялись. Форматирование — semantic-c-cpp-spacing.

```sh
cmake --build build -j4
PATH=/tmp/portaos-qemu/build:$PATH PYTHONNOUSERSITE=1 python3 tools/test_rx_dma.py
# Владелец под работающей проверенной HackRF USB firmware:
hackrf_spiflash -i -w build/portaos.bin
```

Также заменить оба `build/apps/hello.app` и `build/apps/dmr_voice.app` на SD;
build-id изменился. BIN — XIP, не DFU RAM. Следующий минимальный аппаратный шаг:
запустить RX и сообщить status + полный C/P/L/X либо рост IQ и результат Stop.
Это диагностическая сборка, исправление исходного зависания не заявляется.
Агент Flash/SD/CPLD не записывал. Live RX/речь ещё не подтверждены.

Размеры: BIN 138288 B; firmware ELF M0/M4 200612/25892 B;
hello.app 1524 B, DMR app 90124 B; DMR M0/M4 ELF 42716/110576 B.

| Банк | Секции/резерв, B |
|---|---|
| Flash M0 | vectors 192, text 121572, build-id 36, exidx 8, init_array 4; LMA data 88 |
| Flash M4 | vectors 320, text 8988, build-id 36, exidx 8; LMA ramfunc 220, data 16; всего с padding 9592 / 16384 |
| AHB0 | data 88, bss 4144, heap 16384, MSP 8192; gap 3960 |
| AHB1 | DMR code 3772, data/bss 0; hello code/data/bss 1428/4/12 |
| ETB | app M0 PSP 8192, mailbox reserve 256, M4 data 16 + bss 248, MSP 4096; M4 gap 3576 |
| SRAM0 | DSP code 85720 / 98304; boot ramfunc 220 переиспользуется |
| SRAM1 | DSP data 520 + bss 30400 / 32768; свободно 1848; PSP 8192 от 0x10088000 |

Изменены `platform/lpc4320/{rx_dma_m4.cpp,sgpio_m4.cpp}`,
`tools/dmr_oracle/rx_dma.cpp`, `README.md`, `TODO.md`, `TODO_DMR.md`, `BRINGUP.md`.
HackRF/libopencm3/Lacon/Mayhem не изменялись.
Reference: [Mayhem DMA](../portapack-mayhem.strijar/firmware/baseband/baseband_dma.cpp),
[HackRF SGPIO](hackrf/firmware/common/sgpio.c),
[UM10503 Figure 12 и §21.6.18–20](https://community.nxp.com/pwmxy87654/attachments/pwmxy87654/lpc/35170/1/UM10503.pdf)
(локально `/tmp/portaos-um10503.pdf`; проверена именно схема соединений).


## DMR SGPIO capture probe

Владелец повторил: `C 0000e031 P 8a4803ff L 00061001 X 100826e4`.
Если используется последняя сборка с bus probes, управление дошло до живого
P2M RX на 1024 слова, то есть конечные DMA RAM→RAM и SGPIO→RAM прошли.
Это подтверждает эти ограниченные bus accesses, но не реальный захват от CPLD:
обе прежние пробы выполнялись при HOST_DISABLE=1 и не нуждались во входных тактах.

Добавлена конечная проверка capture до вооружения DMA. После prepare разрешается
RX-поток; два раза очищаются shift/exchange flags A/H и ожидается STATUS_1 & 0x81
равное 0x81, каждый раз не более 1 ms. Два свежих события исключают успех только
по старым sticky flags. Если успешна, поток снова запрещается, upstream
`sgpio_configure(..., RX)` сбрасывает частично собранные слова и позиции;
далее обычные DMA bus probes и live RX. Пробные IQ отбрасываются.
Новых буферов нет; callback/DSP не получают данные проверки.

При таймауте поток запрещается, slices останавливаются, worker снимается.
DMA ещё не владеет памятью и не запускается. Возвращается -13 (GUI -53).
GUI показывает снимок **SGPIO**, а не обычные DMA-регистры:

| Поле при RX stopped -53 | Значение |
|---|---|
| C | SGPIO STATUS_0: shift events; A — bit 0, H — bit 7 |
| P | SGPIO STATUS_1: exchange events; A — bit 0, H — bit 7 |
| L | SGPIO GPIO_INREG: в частности, SGPIO8 clock, SGPIO9 qualifier, SGPIO14 request |
| X | текущий POS_A в bits 7:0 и POS_H в bits 15:8 |

Уровень отдельного пина — мгновенный отсчёт, не измерение частоты. Даже успешные
события A/H ещё не доказывают исправность всей генерации DMA request или IQ.
При повторном e031 после этой проверки далее исследовать DMA requests/P2M/LLI;
при -53 — CPLD/sample clock/capture qualifier. Корневая причина пока не установлена.

Проверено программно: сборка firmware/apps, linker ASSERT/ISA/imports;
целевой QEMU RX (нет событий, stale exchange flag, нет события H, успешный
restart и прежние bus-probe/IRQ/ownership сценарии); host dmr_gui_start
(добавлен -53/SGPIO snapshot/Exit). Физический SGPIO QEMU не эмулирует.
Полные DSP/host suites повторно не запускались. Submodules не менялись.

```sh
cmake --build build -j4
PATH=/tmp/portaos-qemu/build:$PATH PYTHONNOUSERSITE=1 python3 tools/test_rx_dma.py
cmake --build build/host --target test_dmr_gui -j4
ctest --test-dir build/host -R '^dmr_gui_start$' --output-on-failure
# Владелец под работающей проверенной HackRF USB firmware:
hackrf_spiflash -i -w build/portaos.bin
```

Заменить оба apps на SD: `build/apps/hello.app` и `build/apps/dmr_voice.app`.
Следующий минимальный аппаратный шаг — RX, результат и полный C/P/L/X.
При успешном приёме — IQ/Lost и Stop. Агент носители не записывал.
Новая диагностика на устройстве ещё не проверена; live IQ/речь не подтверждены.

Размеры: BIN 138288 B; firmware ELF M0/M4 200612/25924 B;
hello.app 1524 B, DMR app 90132 B; DMR M0/M4 ELF 42724/110576 B.

| Банк | Секции/резерв, B |
|---|---|
| Flash M0 | vectors 192, text 121572, build-id 36, exidx 8, init_array 4; LMA data 88 |
| Flash M4 | vectors 320, text 9260, build-id 36, exidx 8; LMA ramfunc 220, data 16; всего с padding 9864 / 16384 |
| AHB0 | data 88, bss 4144, heap 16384, MSP 8192; gap 3960 |
| AHB1 | DMR code 3780, data/bss 0; hello code/data/bss 1428/4/12 |
| ETB | app M0 PSP 8192, mailbox reserve 256, M4 data 16 + bss 248, MSP 4096; M4 gap 3576 |
| SRAM0 | DSP code 85720 / 98304; boot ramfunc 220 переиспользуется |
| SRAM1 | DSP data 520 + bss 30400 / 32768; свободно 1848; PSP 8192 от 0x10088000 |

Изменены `platform/lpc4320/sgpio_m4.cpp`, `apps/dmr_voice/main.cpp`,
`tools/dmr_oracle/rx_dma.cpp`, `tools/test_dmr_gui.cpp`,
`README.md`, `TODO.md`, `TODO_DMR.md`, `BRINGUP.md`.
Форматирование C++ — semantic-c-cpp-spacing.
Reference: [HackRF SGPIO](hackrf/firmware/common/sgpio.c),
[SGPIO регистры](hackrf/firmware/libopencm3/include/libopencm3/lpc43xx/sgpio.h),
[Mayhem SGPIO](../portapack-mayhem.strijar/firmware/common/baseband_sgpio.cpp),
[UM10503 §20.6.27–28](https://community.nxp.com/pwmxy87654/attachments/pwmxy87654/lpc/35170/1/UM10503.pdf)
(локально `/tmp/portaos-um10503.pdf`, STATUS_1/CLR_STATUS_1).


## DMR Si5351 MS fanout

Владелец сообщил `RX stopped -53 C 00000008 P 00000008 L 0000007f X 00001f03`.
В формате capture probe C/P — shift/exchange events. Установлен только bit3
(срез D, включаемый upstream драйвером); срезы A/H не сдвинулись:
POS_A=3, POS_H=31. SGPIO8/9 в момент чтения низкие. Это не измерение частоты,
но capture отсутствует, и проверка завершилась до запуска DMA.

В sample clock найден конкретный пропуск относительно HackRF и Mayhem:
boot явно записывает Si5351 reg187=0, отключая fanout. CLK1/CLK2 выбраны от
группового MS0: первый тактирует CPLD, второй SGPIO. Для этого маршрута нужно
отдельно включить MS_FANOUT_EN (reg187 bit4), как делают оба reference.
Прежняя реализация включала питание выходов и снимала mask reg3, но не включала
этот маршрут. CLK0 и CLK7 используют собственные MultiSynth, поэтому работа
MCU и настройка прочих RF компонентов не обнаруживали данный пропуск.

Исправлено только `sample_clock::prepare`: пока RF clocks замаскированы,
read-modify-write reg187 | 0x10 с проверкой readback. XO/CLKIN fanout и прочие
биты сохраняются. PLL/CLK7 не перенастраиваются. Stop маскирует/обесточивает
RF outputs как прежде; MS fanout остаётся включённым как конфигурация маршрута.
Диагностика capture и bus probes сохранена. Это исправление выявленного
пропуска, но работоспособность RX на устройстве пока не подтверждена.

Целевой host sample_clock тест воспроизвёл прежнюю ошибку при включении CLK1/2
без MS fanout. После правки прошёл, включая boot reg187=0, сохранение XO/CLKIN
битов, точную частоту/делители, ошибки каждого шага I²C и Stop/повторный prepare.
Полная сборка firmware/apps и штатные linker ASSERT/ISA/import проверки прошли.
QEMU/DSP/GUI suites повторно не запускались: эти компоненты не менялись.
Форматирование — semantic-c-cpp-spacing.

```sh
cmake --build build -j4
cmake --build build/host --target test_sample_clock -j4
ctest --test-dir build/host -R '^sample_clock$' --output-on-failure
# Владелец под работающей проверенной HackRF USB firmware:
hackrf_spiflash -i -w build/portaos.bin
```

Заменить оба apps на SD: `build/apps/hello.app` и `build/apps/dmr_voice.app`.
Следующий минимальный аппаратный шаг — RX: проверить IQ blocks/Lost, Stop и
повторный RX. При ошибке сообщить status и весь C/P/L/X. Агент носители не писал.
Подтверждения live IQ/речи ещё нет; CPLD/Flash автоматически не программировались.

Размеры: BIN 138320 B (+32); firmware ELF M0/M4 200612/25924 B;
hello.app 1524 B, DMR app 90132 B; DMR M0/M4 ELF 42724/110576 B.
Размеры ELF остались прежними из-за выравнивания секций; build-id новый.

| Банк | Секции/резерв, B |
|---|---|
| Flash M0 | vectors 192, text 121608, build-id 36, exidx 8, init_array 4; LMA data 88; IMAGE 121936 |
| Flash M4 | vectors 320, text 9260, build-id 36, exidx 8; LMA ramfunc 220, data 16; всего с padding 9864 / 16384 |
| AHB0 | data 88, bss 4144, heap 16384, MSP 8192; gap 3960 |
| AHB1 | DMR code 3780, data/bss 0; hello code/data/bss 1428/4/12 |
| ETB | app M0 PSP 8192, mailbox reserve 256, M4 data 16 + bss 248, MSP 4096; M4 gap 3576 |
| SRAM0 | DSP code 85720 / 98304; boot ramfunc 220 переиспользуется |
| SRAM1 | DSP data 520 + bss 30400 / 32768; свободно 1848; PSP 8192 от 0x10088000 |

Изменены `boards/h4m/sample_clock.cpp`, `tools/test_sample_clock.cpp`,
`README.md`, `TODO.md`, `TODO_DMR.md`, `BRINGUP.md`.
HackRF/libopencm3/Lacon/Mayhem не изменялись.
Локальные reference:
[бит MS_FANOUT_EN](hackrf/firmware/common/si5351c_regs.def),
[HackRF enable_xo_and_ms_fanout и CLK1/2 routing](hackrf/firmware/common/si5351c.c),
[Mayhem enable_fanout](../portapack-mayhem.strijar/firmware/application/hw/si5351.hpp),
[его вызов при инициализации](../portapack-mayhem.strijar/firmware/application/clock_manager.cpp),
[boot reg187=0](platform/lpc4320/boot_m4.cpp).


## DMR RX counter publication

Владелец после MS fanout сообщил: зависания нет, экран RX Hz, IQ/Lost по нулям.
Отдельно подтвердил, что Stop останавливает приём и Exit затем работает.
Наличие живых IQ этим ещё не подтверждено; повторный RX/звук отдельно не заявлены.

В приложении обнаружены две зависимости показаний: публикация шла только из
foreground audio service, а GUI обновлял строку после очередных 120 блоков.
Теперь RX producer сам публикует counts после обработки каждого принятого блока
и при ошибке/отбрасывании snapshot, чтобы Lost обновлялся и без новых блоков.
Foreground service только проверяет ошибку/generation для audio flush.
GUI показывает первый блок и любое изменение Lost; последующие изменения IQ
по-прежнему группируются по 120. Нулевые/неизменившиеся значения не перерисовываются.
Это устранение зависимости отображения от audio service, а не утверждение о
найденной причине нулей или доказательство наличия IQ на устройстве.

Изменён только DMR app и тесты/документация. Resident M0/M4, DMA, SGPIO и clock
настройки не менялись. Перепрошивка SPI Flash и замена hello.app не нужны, если
уже установлена предыдущая сборка с MS fanout. Обновить **только**
`build/apps/dmr_voice.app` на SD, затем открыть DMR → RX и сообщить IQ blocks/Lost.
Агент SD/Flash/CPLD не записывал.

```sh
cmake --build build -j4
# Владелец копирует build/apps/dmr_voice.app на SD взамен прежнего DMR app.
```

Проверено: полная сборка контейнера с same-build imports и ограничениями банков;
host dmr_gui_start с первым блоком и Lost>0 при IQ=0; QEMU live RX oracle
проверяет публикацию до первого вызова foreground service, в том числе discarded
snapshot. Существующий tools/test_dmr_decoder.py также выполнил вложенные
RX/PHY/frontend/decoder/audio проверки; recorded IQ → PCM остался c6ccc60d,
речевой образец — 808b18a7. Временную нагрузку реального M4 эти проверки не измеряют.

```sh
cmake --build build/host --target test_dmr_gui -j4
ctest --test-dir build/host -R '^dmr_gui_start$' --output-on-failure
PATH=/tmp/portaos-qemu/build:$PATH PYTHONNOUSERSITE=1 python3 tools/test_dmr_decoder.py
```

Размеры: неизменённый BIN 138320 B; firmware ELF M0/M4 200612/25924 B;
hello.app 1524 B, DMR app 90172 B (+40); DMR M0/M4 ELF 42756/110576 B.

| Банк | Секции/резерв, B |
|---|---|
| Flash M0 | vectors 192, text 121608, build-id 36, exidx 8, init_array 4; LMA data 88; IMAGE 121936 |
| Flash M4 | vectors 320, text 9260, build-id 36, exidx 8; LMA ramfunc 220, data 16; всего с padding 9864 / 16384 |
| AHB0 | data 88, bss 4144, heap 16384, MSP 8192; gap 3960 |
| AHB1 | DMR code 3812, data/bss 0; hello code/data/bss 1428/4/12 |
| ETB | app M0 PSP 8192, mailbox reserve 256, M4 data 16 + bss 248, MSP 4096; M4 gap 3576 |
| SRAM0 | DSP code 85728 / 98304; boot ramfunc 220 переиспользуется |
| SRAM1 | DSP data 520 + bss 30400 / 32768; свободно 1848; PSP 8192 от 0x10088000 |

Изменены `apps/dmr_voice/{live_rx.cpp,main.cpp}`, `tools/dmr_oracle/live_rx.cpp`,
`tools/test_dmr_gui.cpp`, `README.md`, `TODO.md`, `TODO_DMR.md`, `BRINGUP.md`.
Submodules не менялись. C++ отформатирован semantic-c-cpp-spacing.
Аппаратных решений в этой итерации нет; локальный контракт публикации:
[payload_publish](platform/lpc4320/boot_m4.cpp),
[RX worker](platform/lpc4320/rx_worker_m4.cpp),
[исходный поток Mayhem](../portapack-mayhem.strijar/firmware/baseband/dmr/rx_thread.cpp).


## DMR frontend speed build

Владелец подтвердил рост IQ blocks и Lost примерно один к одному. Это означает
рост числа обработанных snapshot и счётчика потерь, но не непрерывный поток и
не подтверждение DMR sync/речи. В алгоритме учёта ring/backlog явной ошибки при
просмотре не найдено; нехватка времени обработки остаётся гипотезой.

Входной frontend получает 2.4576 MS/s, выполняет Fs/4 translation и фильтры
/8, /8, /2. Он был собран с -Os; дизассемблирование/символы показывали отдельную
общую filter<32> с переменными shift/round и короткие циклы. Mayhem использует
сильнее специализированные SIMD kernels. Как минимальный кандидат для повышения
скорости выбран -O3 только для frontend.cpp, остальные единицы остаются -Os.
Алгоритм, coefficients, ASM SIMD операции, sample rate, размеры ring и учёт
потерь не менялись. В новой сборке filter встроен в Frontend::process.
Это не измерение ускорения и не доказательство причины потерь.

Программно проверено: scalar host == Cortex-M4 SIMD == исходный Mayhem на
zero/random/rails/Fs4/impulse/restart и записанном IQ. Скрипты frontend/decoder
oracle используют для PortaOS frontend тот же -O3, что production app.
Полный существующий decoder oracle прошёл: recorded IQ→PCM c6ccc60d,
speech PCM 808b18a7, lifecycle/flush/error/cancel и вложенные RX/PHY проверки.
Сборка и linker ASSERT/imports прошли. QEMU не моделирует реальную скорость
памяти/шин LPC4320; аппаратный эффект ещё не проверен.

Отдельный compiler stack-usage report для frontend: при -Os process=64 B плюс
вызываемый filter<32>=40 B; при -O3 process=208 B с inline фильтром. Это размер
кадра функции, не watermark всего стека. Resident M4 MSP остаётся 4096 B;
постоянная RAM приложения не выросла.

```sh
cmake --build build -j4
PATH=/tmp/portaos-qemu/build:$PATH PYTHONNOUSERSITE=1 python3 tools/test_dmr_decoder.py
# Владелец заменяет build/apps/dmr_voice.app на SD.
```

Ядро/build-id не менялись: перепрошивка SPI Flash и замена hello.app не нужны
при установленной версии с MS fanout. Следующий шаг — сравнить прирост IQ/Lost
после обновления DMR app. Если отставание сохраняется, измерить время обработки
RX на устройстве перед дальнейшими изменениями. Агент носители не записывал.

Размеры: неизменённый BIN 138320 B; firmware ELF M0/M4 200612/25924 B;
hello.app 1524 B, DMR app 92092 B (+1920); DMR M0/M4 ELF 42756/114432 B.

| Банк | Секции/резерв, B |
|---|---|
| Flash M0 | vectors 192, text 121608, build-id 36, exidx 8, init_array 4; LMA data 88; IMAGE 121936 |
| Flash M4 | vectors 320, text 9260, build-id 36, exidx 8; LMA ramfunc 220, data 16; всего с padding 9864 / 16384 |
| AHB0 | data 88, bss 4144, heap 16384, MSP 8192; gap 3960 |
| AHB1 | DMR code 3812, data/bss 0; hello code/data/bss 1428/4/12 |
| ETB | app M0 PSP 8192, mailbox reserve 256, M4 data 16 + bss 248, MSP 4096; M4 gap 3576 |
| SRAM0 | DSP code 87648 / 98304; свободно 10656; boot ramfunc 220 переиспользуется |
| SRAM1 | DSP data 520 + bss 30400 / 32768; свободно 1848; PSP 8192 от 0x10088000 |

Изменены `apps/dmr_voice/build.py`, `tools/test_dmr_frontend.py`,
`tools/test_dmr_decoder.py`, `README.md`, `TODO.md`, `TODO_DMR.md`, `BRINGUP.md`.
C++ исходники и submodules не менялись. Аппаратные регистры не менялись.
Локальные reference: [PortaOS frontend](apps/dmr_voice/frontend.cpp),
[Mayhem SIMD decimators](../portapack-mayhem.strijar/firmware/baseband/dsp_decimate.cpp),
[учёт RX backlog](platform/lpc4320/rx_dma_m4.cpp).


## DMR RX timing metrics

После frontend -O3 владелец сообщил: Lost отстаёт от IQ blocks, но потерь
по-прежнему много. Аппаратный выигрыш замечен в этом объёме; устойчивый приём
и DMR-речь не подтверждены. Следующая итерация добавляет измерения вместо
дальнейшей оптимизации без профиля нагрузки.

В существующем CoreLink добавлены четыре слова в пределах резерва 256 B;
DspStatus передаёт их M0. ABI остаётся 2, same-build проверка требует новых apps.
При Start значения очищаются. RX worker измеряет TIMER0 до/после callback и
делит длительность на прирост опубликованных обработанных блоков (1–3).
Показывается максимум такого среднего за запуск. Измерение включает copying,
frontend/PHY, сбросы при gap и вытесняющие IRQ; оно не является чистым временем FIR
и не отражает максимум отдельного блока внутри callback из нескольких блоков.
Callback без завершённых блоков не обновляет эту метрику.

В rx_dma_copy отдельно измеряется максимальный интервал от выбора snapshot до
проверки после копирования, включая связанный учёт/IRQ. Потери разделены в тех
же ветвях, где уже увеличивался missed: backlog overflow и небезопасный snapshot
(до/после копирования). Логика выдачи/браковки данных и размеры буферов не менялись.
Сумма этих категорий соответствует Lost; чтение метрик между ядрами не является
атомарным снимком всей группы, поэтому во время обновления возможна временная
разница. IRQ priority, RF clocks и алгоритмы DSP не менялись.

GUI показывает четыре строки в прежнем поле 224×68:

```text
RX Hz: 433500000
IQ: 1234 Lost: 100
B/C: 99/1
us RX/Copy: 900/12
```

Это пример формата, не аппаратный замер. B — отброшенные из-за backlog блоки,
C — unsafe copies. RX/Copy — описанные выше максимумы в микросекундах.
При Fs=2457600 и 2048 IQ/block новый блок приходит примерно каждые 833 us.
Если средний RX callback на блок превышает этот интервал, непрерывно обслуживать
поток с такой нагрузкой нельзя; меньший максимум сам по себе ещё не доказывает
достаточный запас для аудио/вокодера и остальных прерываний.

Проверено: полная сборка firmware/apps, linker ASSERT/ISA/imports;
QEMU RX — разделение backlog/unsafe, таймерные значения на модели, очистка при
restart, прежние Stop/ownership/IRQ сценарии; host GUI — содержимое и высота
четырёх строк. DSP/PCM oracle повторно не запускался: DSP не менялся.
Реальный профиль времени появится только после загрузки на устройство.

```sh
cmake --build build -j4
PATH=/tmp/portaos-qemu/build:$PATH PYTHONNOUSERSITE=1 python3 tools/test_rx_dma.py
cmake --build build/host --target test_dmr_gui -j4
ctest --test-dir build/host -R '^dmr_gui_start$' --output-on-failure
# Владелец под работающей проверенной HackRF USB firmware:
hackrf_spiflash -i -w build/portaos.bin
```

Обновить оба `build/apps/hello.app` и `build/apps/dmr_voice.app` на SD.
Следующий минимальный аппаратный шаг: 5–10 секунд RX, сообщить четыре строки
счётчиков; затем Stop. Агент носители не записывал.

Размеры: BIN 138352 B; firmware ELF M0/M4 200612/25924 B;
hello.app 1524 B, DMR app 92180 B; DMR M0/M4 ELF 42960/114432 B.

| Банк | Секции/резерв, B |
|---|---|
| Flash M0 | vectors 192, text 121640, build-id 36, exidx 8, init_array 4; LMA data 88; IMAGE 121968 |
| Flash M4 | vectors 320, text 9364, build-id 36, exidx 8; LMA ramfunc 220, data 16; всего с padding 9968 / 16384 |
| AHB0 | data 88, bss 4144, heap 16384, MSP 8192; gap 3960 |
| AHB1 | DMR code 3900, data/bss 0; hello code/data/bss 1428/4/12 |
| ETB | app M0 PSP 8192, mailbox reserve 256 (метрики внутри), M4 data 16 + bss 248, MSP 4096; M4 gap 3576 |
| SRAM0 | DSP code 87648 / 98304; свободно 10656; boot ramfunc 220 переиспользуется |
| SRAM1 | DSP data 520 + bss 30400 / 32768; свободно 1848; PSP 8192 от 0x10088000 |

Изменены `platform/lpc4320/{core_link.hpp,platform_m0.cpp,boot_m4.cpp,rx_dma_m4.cpp,rx_worker_m4.cpp}`,
`system/dsp_abi.hpp`, `apps/dmr_voice/main.cpp`, `tools/dmr_oracle/rx_dma.cpp`,
`tools/test_dmr_gui.cpp`, `README.md`, `TODO.md`, `TODO_DMR.md`, `BRINGUP.md`.
Submodules не менялись. C++ форматирован semantic-c-cpp-spacing.
Локальные reference: [TIMER0 200 MHz setup](platform/lpc4320/boot_m4.cpp),
[RX worker](platform/lpc4320/rx_worker_m4.cpp),
[RX accounting](platform/lpc4320/rx_dma_m4.cpp),
[Mayhem RX buffers](../portapack-mayhem.strijar/firmware/baseband/baseband_dma.cpp).

## DMR RX resident copy

Владелец сообщил B примерно вдвое больше C и RX/Copy 2103/585 us.
Интервал блока 2048 IQ при 2457600 samples/s — около 833 us. RX уже включает
copy и IRQ; это максимум среднего времени на блок за callback (1–3 блока),
а не максимум отдельного блока. RX и Copy максимизируются независимо:
вычитать 585 из 2103 как точное время DSP нельзя.

В rx_dma_copy пословный volatile цикл из SPI Flash заменён фиксированным
4096-byte LDM/STM циклом: четыре слова за итерацию, 256 итераций. Это новый
16-байтный ASM leaf с сохранением r4–r6/LR и 16-байтным stack frame.
IRQ остаются разрешены; выбор snapshot, DMB, повторная проверка позиции DMA,
учёт B/C и Stop/ownership не менялись. C++ static_assert связывает ASM с
RxDmaBlockWords==1024. Алгоритмы DSP и размеры буферов не менялись.

Секция .rx_copy находится в ETB 0x2000e110–0x2000e120 между .data и .bss;
Flash LMA включён в __image_end. Startup копирует её после .data, выполняет
DSB/ISB до использования. Временная .ramfunc в SRAM0 остаётся только для
clock transition: приложение её перезаписывает, поэтому RX туда не помещён.
Linker ASSERT контролируют границы/выравнивание; ELF audit проверяет ETB,
LMA в M4 Flash и отсутствие вызовов/ссылок на Flash внутри рабочего цикла.
Linker сообщает RWX LOAD segment: ETB теперь содержит и исполняемый цикл,
и изменяемые данные; секция .rx_copy имеет AX, .data/.bss — WA. Это ожидаемое
описание общего RAM-сегмента, MPU-разделение здесь не добавлялось.

Проверено: полная сборка firmware/apps, ELF ISA/границы/imports; QEMU RX
исполняет тот же ASM после переноса ROM→RAM и проверяет содержимое snapshot,
backlog/torn-copy, IRQ, Stop/restart, ownership и изоляцию audio DMA channel 2.
QEMU не измеряет скорость LPC4320. Нового аппаратного подтверждения нет.
Следующий минимальный шаг: сравнить B/C и RX/Copy за 5–10 s RX, затем Stop.
После устранения copy bottleneck может потребоваться оптимизация DSP/PHY.

```sh
cmake --build build -j4
PATH=/tmp/portaos-qemu/build:$PATH PYTHONNOUSERSITE=1 python3 tools/test_rx_dma.py
# Владелец под работающей проверенной HackRF USB firmware:
hackrf_spiflash -i -w build/portaos.bin
```

Обновить build/apps/hello.app и build/apps/dmr_voice.app на SD: изменился
M4 build-id. BIN — XIP Flash image, не ROM DFU RAM image. Агент носители не писал.

Размеры: BIN 138352 B; firmware ELF M0/M4 200612/26252 B;
hello.app 1524 B, DMR app 92180 B; DMR M0/M4 ELF 42960/114432 B.

| Банк | Секции/резерв, B |
|---|---|
| Flash M0 | vectors 192, text 121640, build-id 36, exidx 8, init_array 4; LMA data 88; IMAGE 121968 |
| Flash M4 | vectors 320, text 9412, build-id 36, exidx 8; LMA ramfunc 220, data 16, rx_copy 16; IMAGE 10032 / 16384 |
| AHB0 | data 88, bss 4144, heap 16384, MSP 8192; gap 3960 |
| AHB1 | DMR code 3900, data/bss 0; hello code/data/bss 1428/4/12 |
| ETB | app M0 PSP 8192, mailbox reserve 256; M4 data 16, rx_copy 16, bss 248, MSP 4096; M4 gap 3560 |
| SRAM0 | DSP code 87648 / 98304; свободно 10656; boot ramfunc 220 переиспользуется |
| SRAM1 | DSP data 520 + bss 30400 / 32768; свободно 1848; PSP 8192 от 0x10088000 |

Изменены CMakeLists.txt, platform/lpc4320/{rx_copy_m4.S,rx_dma_m4.cpp,m4.ld,startup.S},
tools/{check_dual_core.py,test_rx_dma.py,dmr_oracle/oracle.ld,dmr_oracle/startup.S},
README.md, TODO.md, TODO_DMR.md, BRINGUP.md. Submodules не менялись.
C++ форматирован semantic-c-cpp-spacing.

Локальные reference: [Mayhem RX buffers](../portapack-mayhem.strijar/firmware/baseband/baseband_dma.cpp),
[Mayhem RX thread](../portapack-mayhem.strijar/firmware/baseband/dmr/rx_thread.cpp),
[PortaOS M4 memory map](platform/lpc4320/m4.ld),
[startup / AHB probe](platform/lpc4320/startup.S),
[Lacon event source, изучен без изменений](lacon/src/core/event.cpp).

## DMR Mayhem RX audit

Итерация только анализа и документации, без изменения прошивки/приложений.
Новые сборки и аппаратные проверки не запрашивались. Владелец сообщил после
resident copy: B/C примерно поровну, RX/Copy 1193/89 us против 2103/585 ранее.
Это аппаратное подтверждение снижения показанных максимумов, не доказательство
непрерывного RX, точной доли DSP или результата Stop. Измерения относятся к разным
запускам; RX включает copy/IRQ и является максимумом среднего за callback.

Сверен локальный Mayhem portapack-mayhem.strijar: рабочий proc_dmr_voice,
RX thread/backlog/DMA, все три FIR ступени, PHY, voice output, CMake и linker.
Изучен также дизассемблер уже собранного PortaOS frontend.cpp.o и DSP map.

| Участок | Mayhem | PortaOS / вывод |
|---|---|---|
| Вход | 2457600 IQ8/s, 2048 IQ на блок | Совпадает; период около 833 us |
| DMA | 4 блока, 16 KiB, word transfers, burst 1; источник SGPIO master 0, память master 1 | Та же базовая схема; увеличение ring не устраняет превышение бюджета |
| Snapshot | 4 KiB, memcpy, проверка active до/после и sequence readable | Та же защита; новый RAM ASM ускорил copy. C включает отказ ДО копирования, поэтому C не означает только медленный memcpy |
| Планирование | RX thread NORMALPRIO+20, IRQ сигналит semaphore; codec в event loop | RX в PendSV 0x80, DMA IRQ 0x40; codec в Thread. Приоритет producer над codec сохранён, но Flash resident и обработчик исключения отличаются от RAM/RTOS пути |
| FIR /8 + /8 | FIRC8xR16x24FS4Decim8 и FIRC16xR16x32Decim8: packed history, SMLAD/SMLSD, сдвиг и MAC совмещены, SMMULR/SSAT | Наш общий filter использует 64-bit SMLALD и отдельные сдвиги массивов; равенство результата не доказывает равной скорости |
| FIR /2 | FIRAndDecimateComplex: зеркальное кольцо, packed IQ, развёрнутые MAC | Наш channel_ сдвигает 31 IQ16 два раза на выход; математически тот же FIR, другой горячий цикл |
| PHY | DMR файлы -O2; общие decimators -O3; общий -fno-math-errno | У нас -Os кроме frontend -O3. Алгоритмы PHY совпадают; менять алгоритм демодуляции на этом основании не нужно |
| Потеря IQ | Сброс PHY/audio, без reset decimators; settling минимум Fs/500 после потери, Fs/50 после configure | Мы сбрасываем ещё frontend и сразу подаём результат в PHY; нужен отдельный осознанный выбор поведения после разрыва |
| Audio | 2×32 stereo words, обслуживание в DMA ISR; epoch/очередь, codec отдельно | 3×240 words, foreground fill/stream, SysTick; иной размер/обслуживание, не доказанная причина текущего превышения RX бюджета |

Точный источник лишнего движения памяти: Frontend::process(128 IQ) делает
16 memmove по 64 B первой ступени, 2 по 96 B второй и 2 по 124 B channel.
На DMA block это 320 вызовов и 23424 B полезного объёма сдвигов (не полный
трафик чтений+записей). Все три call site memmove присутствуют в текущем
-O3 object; map размещает memmove в SRAM0 по 0x10012388, поэтому это НЕ
ещё один случай исполнения самого memcpy/memmove из SPI Flash.
В Mayhem первые ступени тоже перемещают историю, но внутри MAC прохода;
нельзя считать все 23424 B чистой экономией будущего переноса.

Сравнение всех девяти C-файлов PHY/FEC framing: burst/data/embedded/voice,
discriminator/matched_filter/sync/sync_detector побитно совпадают. rx.c
отличается только allocation/init/destroy seam: память предоставляет PortaOS.
Обработка samples/reset/поиск burst в этом файле сохранены.
Проверка результата scalar/M4/Mayhem, существовавшая ранее, подтверждала
арифметику frontend; она не проверяла его вычислительную стоимость. Ошибка
предыдущего подхода — считать упрощённый frontend достаточным переносом
рабочего Cortex-M4 пути и устранять отдельные задержки до полной сверки.

Дополнительный overhead в PortaOS: 16 stop_requested() из app в Flash на
каждый полный DMA block, публикация после каждого блока; rx_copy/service и
обвязка IRQ/PendSV остаются в Flash. Mayhem исполняет RX/DSP образ из RAM.
Общее время этих отличий пока не измерено; 1193−89 не является точным временем
frontend (максимумы независимы). B≈C также не локализует bottleneck.

Следующий минимальный перенос: взять только три используемых FIR kernel из
Mayhem с их packed state, объединёнными shift/MAC и mirrored channel ring,
без общего DSP framework/heap/RTOS. Сохранить фиксированный API 128 IQ→1 IQ16
либо обосновать block API отдельно; не увеличивать DMA ring. Сохранить GPL и
copyright/source attribution. После переноса проверить существующим bit-exact
oracle против исходного Mayhem (random/rails/impulse/Fs4/reset) и recorded IQ→PCM,
linker RAM/Flash и стек. Затем одна аппаратная проверка RX/Copy, B/C, Stop.
Флаги PHY и settling не менять в той же итерации: это отдельные подтверждённые
расхождения, которые следует оценить после переноса FIR.

Локальные исходники:
- [Mayhem DMR chain/reset/settling](../portapack-mayhem.strijar/firmware/baseband/proc_dmr_voice.cpp)
- [Mayhem kernels](../portapack-mayhem.strijar/firmware/baseband/dsp_decimate.cpp)
- [Mayhem RX lifecycle](../portapack-mayhem.strijar/firmware/baseband/dmr/rx_thread.cpp)
- [Mayhem backlog](../portapack-mayhem.strijar/firmware/baseband/rx_dma_backlog.hpp)
- [Mayhem DMA](../portapack-mayhem.strijar/firmware/baseband/baseband_dma.cpp)
- [Mayhem build flags](../portapack-mayhem.strijar/firmware/baseband/CMakeLists.txt)
- [Mayhem audio](../portapack-mayhem.strijar/firmware/baseband/dmr/voice_output.cpp)
- [PortaOS frontend](apps/dmr_voice/frontend.cpp)
- [PortaOS pipeline](apps/dmr_voice/pipeline.cpp)
- [PortaOS producer](apps/dmr_voice/live_rx.cpp)
- [PortaOS frontend oracle](tools/test_dmr_frontend.py)

Изменены только TODO.md, TODO_DMR.md, BRINGUP.md. Submodules не менялись.
Размеры и команды предыдущей firmware-итерации остаются действительными;
нового BIN для загрузки в этой итерации нет.

## DMR Mayhem FIR port

По результатам сверки перенесены именно рабочие ядра FIRC8xR16x24FS4Decim8,
FIRC16xR16x32Decim8 и FIRAndDecimateComplex из локального Mayhem
fd78b3b159f108d866931038dfdb2c6832ea447f. Copyright/GPL notices сохранены,
адаптация описана в apps/dmr_voice/SOURCES.md. Это изменение DSP app, не ядра.

Первые две ступени используют исходные packed delay lines, совмещённые
shift/store/MAC и развёрнутые вызовы mac_*; SMLAD/SMLSD, SMMULR, SSAT,
PKHBT/PKHTB, SXTB16 и REV16 исполняются на M4. В channel — зеркальное кольцо
из 64 packed IQ, исходный проход по восемь SMLSLD/SMLALDX и нормализация >>16.
Фиксированные taps заранее упакованы constexpr; allocation/configuration
framework и ChibiOS не переносились. Local scalar wrappers предназначены
для host-проверки тех же инструкций.

API 128 IQ8→1 IQ16, taps, Fs/4 direction, reset и флаги frontend -O3 сохранены.
Промежуточный буфер — восемь uint32_t на стеке, не полный DMA block.
Состояние Frontend выросло 352→420 B, общий BSS 30400→30464 B благодаря
выравниванию Pipeline. Кольцо DMA 16 KiB и snapshot 4 KiB не менялись;
их адреса остались 0x100826e0 и 0x100816e0. PHY flags/reset/settling, audio,
учёт B/C, Stop и RX-службы в этой итерации не менялись.

Проверено:
- Полная сборка firmware/apps, linker ASSERT, отдельные ISA/ABI и app imports.
- Существующий host/M4 oracle против исходного внешнего dsp_decimate.cpp Mayhem:
  zero/random/rails/Fs4/impulse/reset побитно совпадают, обе записи IQ дают
  прежние 132 dibits и позиции; fixture IQ16 неизменён.
- Recorded IQ→stereo PCM c6ccc60d, gap/flush/error/cancel/stop на модели проходят;
  decoder PCM совпадает с эталоном. Использован существующий test_dmr_decoder.py
  с его RX/frontend/PHY/call зависимостями, новые тестовые подсистемы не добавлялись.
- Дизассемблер финального frontend.cpp.o: в process нет внешних вызовов
  memmove/memcpy (16-byte memcpy входа встроен компилятором), SIMD инструкции
  присутствуют; reset вызывает memset. Compiler -fstack-usage: process 224 B
  (прежде 208 B), reset 8 B. Это статические frames, не полный MSP watermark
  с вложенными IRQ/FPU и callers.

После первой успешной проверки была уточнена упаковка PKHBT/PKHTB до прямых
инструкций Mayhem вместо C shifts/masks; итоговый вариант заново прошёл oracle.
Реальный выигрыш на LPC4320 не измерен. Последний аппаратный baseline:
RX/Copy 1193/89 us, B/C примерно поровну. Следующий шаг — 5–10 s RX с новым
app, сообщить B/C и RX/Copy, проверить Stop. Если времени всё ещё недостаточно,
следующим отдельным кандидатом остаются PHY flags -O2 как в Mayhem и профиль
Flash resident; вывод об их фактической доле пока не сделан.

```sh
cmake --build build -j4
PATH=/tmp/portaos-qemu/build:$PATH PYTHONNOUSERSITE=1 python3 tools/test_dmr_decoder.py
```

Загрузка этой итерации: владелец заменяет только build/apps/dmr_voice.app на SD.
Текущий resident-copy firmware уже установлен по сообщённым замерам; ядро и
hello не менялись, повторная запись SPI Flash не требуется. Если понадобится
восстановить согласованный образ, под работающей проверенной HackRF USB firmware:

```sh
hackrf_spiflash -i -w build/portaos.bin
```

BIN остаётся XIP Flash image, не ROM DFU RAM image. Агент носители не записывал.

Размеры: BIN 138352 B; firmware ELF M0/M4 200612/26252 B;
hello.app 1524 B, DMR app 91140 B; DMR M0/M4 ELF 42960/114328 B.

| Банк | Секции/резерв, B |
|---|---|
| Flash M0 | vectors 192, text 121640, build-id 36, exidx 8, init_array 4; LMA data 88; IMAGE 121968 |
| Flash M4 | vectors 320, text 9412, build-id 36, exidx 8; LMA ramfunc 220, data 16, rx_copy 16; IMAGE 10032 / 16384 |
| AHB0 | data 88, bss 4144, heap 16384, MSP 8192; gap 3960 |
| AHB1 | DMR code 3900, data/bss 0; hello code/data/bss 1428/4/12 |
| ETB | app M0 PSP 8192, mailbox reserve 256; M4 data 16, rx_copy 16, bss 248, MSP 4096; M4 gap 3560 |
| SRAM0 | DSP code 86608 / 98304; свободно 11696; boot ramfunc 220 переиспользуется |
| SRAM1 | DSP data 520 + bss 30464 / 32768; свободно 1784; PSP 8192 от 0x10088000 |

Изменены apps/dmr_voice/frontend.cpp, frontend.hpp, SOURCES.md,
README.md, TODO.md, TODO_DMR.md и BRINGUP.md. C++ форматирован
semantic-c-cpp-spacing. Submodules не менялись.

Reference: [Mayhem FIR kernels](../portapack-mayhem.strijar/firmware/baseband/dsp_decimate.cpp),
[SIMD wrappers](../portapack-mayhem.strijar/firmware/common/simd.hpp),
[DMR chain](../portapack-mayhem.strijar/firmware/baseband/proc_dmr_voice.cpp),
[fixed port](apps/dmr_voice/frontend.cpp), [DSP linker](apps/dmr_voice/dsp.ld),
[reference oracle](tools/dmr_frontend/check.cpp).

## DMR audio underrun status

Владелец после FIR port сообщил RX stopped -55, затем уточнил: сразу,
счётчики по нулям. В live_rx -55 = -50 + audio_stream(-5). rx_start не имеет
кода -15; ошибка этого номера приходит именно из аудиопути. Audio -5 означает
выход DMA в guard silence/неожиданный slot, пропуск slot во время fill либо
неожиданное окончание цепочки. Какую ветвь вызвало устройство, пока неизвестно.
Это не подтверждение порчи FIR или нехватки RAM и не доказательство отсутствия IQ.

Найден пробел диагностики: если M4 завершился до первого running status,
GUI показывал RX stopped без финальных метрик. live_rx перед возвратом уже
публикует итоговые blocks/missed; timing сохраняется в mailbox. Поэтому для
-55 codec_label теперь показывает Audio underrun: -55, а основное поле —
финальные IQ/Lost, B/C и RX/Copy. Читается snapshot, полученный ДО dsp_stop.
Текст RX Hz обозначает настроенную частоту; Audio underrun явно сообщает
остановку. Автоматический retry, подавление -5 и изменение DSP/audio не добавлены.
Причина underrun остаётся открытой; нулевые значения на прежнем экране её
не локализуют. Сравнение с Mayhem: тот обслуживает короткий audio buffer из
DMA ISR, PortaOS пополняет конечную очередь в Thread; starvation возможен,
но текущими аппаратными данными ещё не доказан.

Проверено: полная сборка/imports; host dmr_gui_start с новой регрессией
-55 до первого running RX status, ненулевыми финальными метриками и Exit.
DSP oracle повторно не запускался: изменён только M0 GUI. C++ обработан
semantic-c-cpp-spacing. Изменены apps/dmr_voice/main.cpp, tools/test_dmr_gui.cpp,
README.md, TODO.md, TODO_DMR.md, BRINGUP.md. Submodules не менялись.

```sh
cmake --build build -j4
cmake --build build/host --target test_dmr_gui -j4
ctest --test-dir build/host -R '^dmr_gui_start$' --output-on-failure
```

Загрузка: заменить только build/apps/dmr_voice.app на SD. SPI Flash/ядро не
менялись; перепрошивка не требуется. Агент носители не писал. Следующий шаг:
сообщить финальные IQ/Lost, B/C, RX/Copy после -55 — это необходимое уточнение
для выбора исправления аудиоочереди, не подтверждение исправленного RX.

Размеры: BIN 138352 B; firmware ELF M0/M4 200612/26252 B;
hello.app 1524 B; DMR app 91196 B; DMR M0/M4 ELF 43032/114328 B.

| Банк | Секции/резерв, B |
|---|---|
| Flash M0 | vectors 192, text 121640, build-id 36, exidx 8, init_array 4, LMA data 88; IMAGE 121968 |
| Flash M4 | vectors 320, text 9412, build-id 36, exidx 8; LMA ramfunc 220, data 16, rx_copy 16; IMAGE 10032 |
| AHB0 | data 88, bss 4144, heap 16384, MSP 8192; gap 3960 |
| AHB1 | DMR code 3956 (+56), data/bss 0; hello code/data/bss 1428/4/12 |
| ETB | app M0 PSP 8192, mailbox reserve 256; M4 data 16, rx_copy 16, bss 248, MSP 4096; gap 3560 |
| SRAM0 | DSP code 86608 / 98304; free 11696; transient boot ramfunc 220 |
| SRAM1 | DSP data 520 + bss 30464 / 32768; free 1784; PSP 8192 |

Reference: [audio error branches](platform/lpc4320/audio_m4.cpp),
[error mapping/final publication](apps/dmr_voice/live_rx.cpp),
[Mayhem audio ISR](../portapack-mayhem.strijar/firmware/baseband/dmr/voice_output.cpp),
[Lacon Label](lacon/src/widgets/label.cpp).

## DMR Stop at block boundaries

Владелец сообщил после диагностической сборки: «irq 178, lost 0, b/c 0/0,
rx/copy 875/77». В GUI поле называется IQ: трактуем 178 как число обработанных
IQ-блоков, не количество IRQ. До остановки -55 RX не зарегистрировал потерь.
Это опровергает интерпретацию прежних экранных нулей как отсутствия IQ.
RX/Copy — максимумы, RX максимум среднего за callback, включает copy и IRQ;
875 us против периода 833 us не доказывает постоянной перегрузки. Причина
конкретной ветви audio -5 всё ещё не локализована.

Сверка с Mayhem выявила конкретные лишние Flash calls в app:
receive проверял stop_requested внутри цикла 16 FIR outputs каждого 2048-IQ
DMA block; fill — на каждом из 80 PCM samples одного 10-ms audio buffer.
Callback resident payload_stop_requested расположен в Flash, в отличие от
app DSP в SRAM0. Mayhem DmrRxThread проверяет termination на границе блока,
а audio_interrupt/interpolation не делает подобных обращений к resident.

Изменён только live_rx.cpp: RX Stop проверяется в начале каждой итерации
до rx_copy. После Stop, пришедшего во время copy/DSP, текущий IQ block может
быть обработан и опубликован целиком, следующий не запускается. Audio fill
проверяет Stop на входе и перед следующим codec frame, если он начинается
внутри буфера. В типичном вызове это один callback вместо 80. Интенсивный
цикл интерполяции содержит только работу с SRAM. Resident Queue проверяет
Stop перед fill и после него, до публикации descriptor; незавершённый или
отменённый буфер не ставится в DMA. IRQ маски, audio queue, DMA/Stop quiesce,
PHY/FIR и кодеки не менялись. Это уменьшение overhead, а не доказанный fix -55.

Проверено: полная сборка/imports/linker; существующий test_dmr_decoder.py
(IQ→PCM c6ccc60d и прежние frontend/PHY/call/RX/audio/decoder проверки).
В live_rx oracle добавлены сценарии Stop во время rx_copy (публикуется один
целый блок, нет второго copy) и отмена до audio fill (output не изменяется).
Полная аппаратная задержка Stop не измерена: логическая граница — один IQ
block либо один audio fill/codec frame плюс IRQ и quiesce, не жёсткая оценка
в микросекундах. Реальный эффект на underrun требует замера владельца.

```sh
cmake --build build -j4
PATH=/tmp/portaos-qemu/build:$PATH PYTHONNOUSERSITE=1 python3 tools/test_dmr_decoder.py
```

Загрузка: заменить только build/apps/dmr_voice.app на SD. Firmware/hello
не менялись, SPI Flash переписывать не нужно. Если требуется восстановить
согласованный XIP образ под работающей проверенной HackRF USB firmware:

```sh
hackrf_spiflash -i -w build/portaos.bin
```

Агент носители не записывал. Следующий аппаратный шаг: RX 5–10 s, сравнить
IQ/Lost/B/C и RX/Copy, проверить Stop. При повторном -55 сравнить финальные
значения; IRQ-подача PCM по Mayhem остаётся отдельной возможной работой,
её нельзя считать выполненной или гарантированным исправлением этой итерации.

Размеры: BIN 138352 B; firmware ELF M0/M4 200612/26252 B;
hello.app 1524 B; DMR app 91220 B; DMR M0/M4 ELF 43032/114328 B.

| Банк | Секции/резерв, B |
|---|---|
| Flash M0 | vectors 192, text 121640, build-id 36, exidx 8, init_array 4, LMA data 88; IMAGE 121968 |
| Flash M4 | vectors 320, text 9412, build-id 36, exidx 8; LMA ramfunc 220, data 16, rx_copy 16; IMAGE 10032 |
| AHB0 | data 88, bss 4144, heap 16384, MSP 8192; gap 3960 |
| AHB1 | DMR code 3956, data/bss 0; hello code/data/bss 1428/4/12 |
| ETB | app M0 PSP 8192, mailbox reserve 256; M4 data 16, rx_copy 16, bss 248, MSP 4096; gap 3560 |
| SRAM0 | DSP code 86632 / 98304 (+24); free 11672; transient boot ramfunc 220 |
| SRAM1 | DSP data 520 + bss 30464 / 32768; free 1784; PSP 8192 |

Изменены apps/dmr_voice/live_rx.cpp, tools/dmr_oracle/live_rx.cpp,
README.md, TODO.md, TODO_DMR.md, BRINGUP.md. Применён semantic-c-cpp-spacing
с ручной проверкой смысловых отступов после clang-format. Submodules не менялись.

Reference: [Mayhem RX termination](../portapack-mayhem.strijar/firmware/baseband/dmr/rx_thread.cpp),
[Mayhem audio](../portapack-mayhem.strijar/firmware/baseband/dmr/voice_output.cpp),
[Flash Stop callback](platform/lpc4320/boot_m4.cpp),
[app loops](apps/dmr_voice/live_rx.cpp), [audio publication](platform/lpc4320/audio_m4.cpp).

## DMR audio failure reason

Владелец сообщил IQ 29, RX/Copy 812/77 и уточнил B/C 0/0, ошибка -55.
Перенос Stop checks уменьшил показанный максимум RX, но audio failure остаётся.
Выбирать новое исправление по одному суммарному -5 недостаточно: Queue::poll
и play объединяли разные отказы. Сам механизм очереди пока не изменён.

В момент возврата -5 Queue::underrun записывает в существующий link.audio:
[0] SRCADDR, [1] LLI, [2] CONTROL, [3] 0xa5000000 | reason<<16 | active<<8 | tail.
Причины: 1 — source вне PCM slots (включая guard silence); 2 — poll увидел
не следующий slot; 3 — slot сменился во время fill/service; 4 — DMA завершилась
без ожидаемого конца потока. Это снимок последовательных MMIO reads, не атомарная
фиксация DMA. Он достаточен для точной программной ветви, но не исключает
движения DMA между чтениями. Другие ошибки сохраняют прежний формат снимка.

Исправлена потеря диагностики: rx_dma_stop раньше всегда переписывал link.audio.
Теперь он снимает собственную позицию в локальные 16 B и публикует только при
RX fault или невозможности остановить RX DMA. Успешная остановка без RX fault
сохраняет исходный audio snapshot. При настоящем RX fault его диагностика
по-прежнему имеет приоритет; quiesce/ownership/IRQ алгоритмы не менялись.

GUI по метке показывает Audio guard / Audio poll late / Audio fill late /
Audio chain end: -55. Финальные IQ/Lost/B/C/RX/Copy остаются в основном поле.
Без подходящей метки используется прежнее Audio underrun: -55. ABI/размер
mailbox не менялись, но resident M4 build-id изменился.

Проверено: полная сборка/imports/linker; QEMU audio oracle проверяет все четыре
reason (guard, skipped poll, fill advance, unexpected end), RX oracle —
сохранение предыдущего audio snapshot после нормального Stop. GUI regression
проверяет отображение fill late вместе с финальными counters. Существующий
IQ→PCM/decoder suite также прошёл. Аппаратная причина ещё не получена.

```sh
cmake --build build -j4
PATH=/tmp/portaos-qemu/build:$PATH PYTHONNOUSERSITE=1 python3 tools/test_dmr_decoder.py
cmake --build build/host --target test_dmr_gui -j4
ctest --test-dir build/host -R '^dmr_gui_start$' --output-on-failure
# Владелец под работающей проверенной HackRF USB firmware:
hackrf_spiflash -i -w build/portaos.bin
```

Обновить build/apps/hello.app и build/apps/dmr_voice.app на SD из этой сборки.
BIN — XIP Flash image, не ROM DFU RAM image. Агент носители не записывал.
Следующий минимальный аппаратный шаг: повторить RX, сообщить точную строку
Audio ... при -55. Она определит, какой участок очереди исправлять;
пропускать underrun или автоматически перезапускать DMA эта сборка не пытается.

Размеры: BIN 138352 B; firmware ELF M0/M4 200612/26368 B;
hello.app 1524 B; DMR app 91348 B; DMR M0/M4 ELF 43204/114328 B.

| Банк | Секции/резерв, B |
|---|---|
| Flash M0 | vectors 192, text 121640, build-id 36, exidx 8, init_array 4, LMA data 88; IMAGE 121968 |
| Flash M4 | vectors 320, text 9548, build-id 36, exidx 8; LMA ramfunc 220, data 16, rx_copy 16; IMAGE 10168 |
| AHB0 | data 88, bss 4144, heap 16384, MSP 8192; gap 3960 |
| AHB1 | DMR code 4084, data/bss 0; hello code/data/bss 1428/4/12 |
| ETB | app M0 PSP 8192, mailbox reserve 256; M4 data 16, rx_copy 16, bss 248, MSP 4096; gap 3560 |
| SRAM0 | DSP code 86632 / 98304; free 11672; transient boot ramfunc 220 |
| SRAM1 | DSP data 520 + bss 30464 / 32768; free 1784; PSP 8192 |

Изменены platform/lpc4320/{audio_m4.cpp,rx_dma_m4.cpp}, apps/dmr_voice/main.cpp,
tools/dmr_oracle/{audio_hw.cpp,rx_dma.cpp}, tools/test_dmr_gui.cpp,
README.md, TODO.md, TODO_DMR.md, BRINGUP.md. Применён semantic-c-cpp-spacing.
Submodules не менялись.

Reference: [Mayhem DMA LLI](../portapack-mayhem.strijar/firmware/common/gpdma.hpp),
[Mayhem audio ISR](../portapack-mayhem.strijar/firmware/baseband/dmr/voice_output.cpp),
[PortaOS queue](platform/lpc4320/audio_m4.cpp),
[RX shutdown](platform/lpc4320/rx_dma_m4.cpp).

## DMR open without self-test

Владелец уточнил предыдущий audio failure: Audio fill late, IQ 83, B/C 0/0,
RX/Copy 809/74. Это ветвь изменения DMA slot во время fill/service; ещё не
доказательство опустошения всей очереди. Исправление live audio запланировано
по IRQ-схеме Mayhem; до новой просьбы владельца изменения в неё не внесены.

По просьбе убрать ожидание self-test начальное действие GUI изменено с Test
на None, начальный статус — Ready: press RX. При открытии не запускаются
DSP, RF, IQ self-test или речевой образец. Codec setup сохраняется; кнопки
частоты/RX/Stop/Exit доступны сразу после него. Кнопка Test оставлена для
явного ручного запуска, сам DSP self-test/fixtures не удалены из payload.
Это точечное удаление автоматического запуска, не исправление audio fill late.

Сборка/imports и host dmr_gui_start проходят. Новая проверка держит GUI
открытым несколько refresh без DSP Start/RF prepare, затем выходит. Прежние
GUI сценарии теперь явно нажимают Test. DSP/аппаратные тесты не повторялись:
изменён только GUI. C++ форматирован semantic-c-cpp-spacing.

```sh
cmake --build build -j4
cmake --build build/host --target test_dmr_gui -j4
ctest --test-dir build/host -R '^dmr_gui_start$' --output-on-failure
```

Загрузка: заменить только build/apps/dmr_voice.app на SD. Resident firmware
из предыдущей диагностической итерации подходит; SPI Flash/hello не менялись.
Агент носители не записывал. Следующая работа — IRQ-подача PCM по Mayhem и
проверка её lifecycle; дополнительная проверка self-test на устройстве не нужна.

Размеры: BIN 138352 B; firmware ELF M0/M4 200612/26368 B;
hello.app 1524 B; DMR app 91328 B; DMR M0/M4 ELF 43184/114328 B.

| Банк | Секции/резерв, B |
|---|---|
| Flash M0 | vectors 192, text 121640, build-id 36, exidx 8, init_array 4, LMA data 88; IMAGE 121968 |
| Flash M4 | vectors 320, text 9548, build-id 36, exidx 8; LMA ramfunc 220, data 16, rx_copy 16; IMAGE 10168 |
| AHB0 | data 88, bss 4144, heap 16384, MSP 8192; gap 3960 |
| AHB1 | DMR code 4064 (−20), data/bss 0; hello code/data/bss 1428/4/12 |
| ETB | app M0 PSP 8192, mailbox reserve 256; M4 data 16, rx_copy 16, bss 248, MSP 4096; gap 3560 |
| SRAM0 | DSP code 86632 / 98304; free 11672; transient boot ramfunc 220 |
| SRAM1 | DSP data 520 + bss 30464 / 32768; free 1784; PSP 8192 |

Изменены apps/dmr_voice/main.cpp, tools/test_dmr_gui.cpp,
README.md, TODO.md, TODO_DMR.md, BRINGUP.md. Submodules не менялись.
Аппаратные регистры/решения этой правкой не затрагиваются.
Reference: [GUI action lifecycle](apps/dmr_voice/main.cpp),
[Lacon event handling](lacon/src/core/event.cpp),
[Mayhem audio для следующего шага](../portapack-mayhem.strijar/firmware/baseband/dmr/voice_output.cpp).
