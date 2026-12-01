# PortaOS — сборка и проверка H4M

Актуально на 1 декабря 2026. Lacon закреплён gitlink на **2aea2b8**;
незакоммиченных изменений библиотеки нет. M0/M1 завершены, текущий этап — M2.
Владелец подтвердил изображение двух статичных тестов M1, работу входов и
аппаратные результаты оптимизаций ниже. Последующие пересборки статичных
образов проверены программно; отдельного нового аппаратного прогона для них нет.

Цель: H4M на раннем HackRF One pre-r6 (PCB 13 February 2014), LPC4320.
Существующая исправная конфигурация CPLD — предусловие. M0 core не запускается,
RF TX не включается, VAA выключено. SPI Flash/CPLD не программируются.
Образы не предназначены для HackRF r9 или PRALINE. Тип TN/IPS и точная ревизия
панели/CPLD отдельно не подтверждены.

## Сборка и проверки

GNU Arm Embedded должен быть в PATH. Текущая toolchain — xPack GCC 15.2.1; ранее проверены GCC 9.3.1/13.2.1, CMake 3.28,
Python 3.11 (DFU packer также проверен с Python 3.6), C++17.

```sh
git submodule update --init --recursive
cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=cmake/arm-none-eabi.cmake -DPORTAOS_INPUT_MHZ=96 -DPORTAOS_FAST_RENDER=ON
cmake --build build -j4
python3 tools/test_dfu.py
dfu-suffix --check build/portaos_lcd_test.dfu
dfu-suffix --check build/portaos_ram.dfu
dfu-suffix --check build/portaos_input_test.dfu
arm-none-eabi-size -A build/portaos_input_test.elf

cmake -S tools/host-tests -B build-host-controls -DCMAKE_BUILD_TYPE=Debug
cmake --build build-host-controls -j4
ctest --test-dir build-host-controls --output-on-failure
```

CMake создаёт ELF/BIN/MAP/DFU для portaos_lcd_test, portaos_ram и
portaos_input_test. Первые два работают на IRC 12 MHz; input по умолчанию 96 MHz.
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

```sh
cmake -S tools/host-tests -B build-bench-fast -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_FLAGS_RELEASE=-Os -DPORTAOS_FAST_RENDER=ON
cmake --build build-bench-fast --target profile_refresh -j4
build-bench-fast/profile_refresh 2000
```

## Аппаратная загрузка

Владелец входит штатной кнопкой DFU и reset в ROM DFU; `dfu-util -l` должен
показать 1fc9:000c, alt 0. Выбрать один образ:

```sh
dfu-util --device 1fc9:000c --alt 0 --download build/portaos_lcd_test.dfu
dfu-util --device 1fc9:000c --alt 0 --download build/portaos_ram.dfu
dfu-util --device 1fc9:000c --alt 0 --download build/portaos_input_test.dfu
```

Между загрузками заново войти в ROM DFU. LCD test показывает красную, зелёную,
синюю и белую полосы; GUI — PortaOS / System started. Input — Key, Turn,
Down/Up/Click и кнопку Select. Проверить направления, нажатие/отпускание Select,
медленное/быстрое вращение и вращение при удержании Select. Обычный reset без
DFU возвращает загрузку SPI Flash. Эти команды не записывают Flash.

## Диагностика времени

Верхняя строка **S/O/F**, нижняя **D/L/P**. S/O/F и D/L — целые ms,
**P — целые us**. Начальная подпись D/L ms P us.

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
Новые каталоги исключают использование закэшированного GCC 9.3.1:

```sh
export PATH=$HOME/toolchain/xpack-arm-none-eabi-gcc-15.2.1-1.1/bin:$PATH
cmake -S . -B build-gcc15-on -DCMAKE_TOOLCHAIN_FILE=cmake/arm-none-eabi.cmake -DPORTAOS_INPUT_MHZ=96 -DPORTAOS_FAST_RENDER=ON -DPORTAOS_MEMORY_DIAGNOSTICS=ON
cmake --build build-gcc15-on -j4
dfu-suffix --check build-gcc15-on/portaos_input_test.dfu
arm-none-eabi-size -A build-gcc15-on/portaos_input_test.elf
# Владелец вручную, после входа в ROM DFU:
dfu-util --device 1fc9:000c --alt 0 --download build-gcc15-on/portaos_input_test.dfu
```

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

```sh
cmake -S . -B build-gcc15-off -DCMAKE_TOOLCHAIN_FILE=cmake/arm-none-eabi.cmake -DPORTAOS_INPUT_MHZ=96 -DPORTAOS_FAST_RENDER=ON -DPORTAOS_MEMORY_DIAGNOSTICS=OFF
cmake --build build-gcc15-off -j4
```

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
[SysTick](../hackrf/firmware/libopencm3/include/libopencm3/cm3/systick.h).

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
| `0xe001` | M0APP неожиданно не в reset |
| `0xe002` | Нулевой/полностью единичный LCD status |
| `0xe003` | PLL1 не захватил частоту за ограниченное число попыток |
| `0xe004` | Отказ создания GUI/font/buffer |
| `0xe005` | Отказ Display refresh |
| `0xe006` | Переполнение очереди входов; тест остановлен |
| `0xe007` | Отказ передачи события в Lacon |
| `0xe008` | Счётчик циклов DWT не запустился |
| `0xf0000000 OR IPSR` | Fault/неожиданное исключение |

UART/USB console не реализована. Ошибки libc I/O возвращают отказ, а не фиктивный
успех. Ошибки заканчиваются остановкой; повторить тест можно через reset.

## Происхождение и reference

Mayhem reference: `../portapack-mayhem.strijar`, commit `fd78b3b159f108d866931038dfdb2c6832ea447f`.
HackRF reference: `../hackrf`, commit `13dacd81e6c97f5b07928ed4362846c40d6a4f7f`.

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
- [HackRF memory map](../hackrf/firmware/common/LPC4320_M4_memory.ld),
  [DFU build](../hackrf/firmware/hackrf-common.cmake),
  [DFU header](../hackrf/firmware/dfu.py),
  [linker с data LMA](../hackrf/firmware/libopencm3/lib/lpc43xx/m4/libopencm3_lpc43xx.ld):
  банки и упаковка; соседний `ram_only.ld` для загрузки ELF не использован.
- [libopencm3 LPC43xx register headers](../hackrf/firmware/libopencm3/include/libopencm3/lpc43xx/memorymap.h)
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

```sh
cmake --build build-scrollbar-baseline --target portaos_input_test -j4
dfu-util --device 1fc9:000c --alt 0 --download build-scrollbar-baseline/portaos_input_test.dfu
```

Эти файлы не входят в checkout. Для повторного создания контрольной сборки нужны
этот исходник из dbb54c8 и отдельный CMake override только для него; обычный
checkout всегда собирает текущую закреплённую ревизию Lacon.

## Следующий минимальный шаг

Текущая проверка M2 завершена. Один Next/Previous на щелчок с новым порогом,
удержание Select и быстрые вращения подтверждены владельцем. Следующий шаг —
согласовать дальнейший этап. При дальнейшей оптимизации сравнивать одинаковые
press/release и новую полную S/O/F на одной сборке. XIP, SD loader, SDK/ABI,
DSP/IPC и запуск M0 core не начинать без отдельного согласования.
