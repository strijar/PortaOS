# PortaOS

**Small core. Endless applications.**

Минимальная C++ платформа для HackRF One + PortaPack H4M. Сейчас реализован
bare-metal запуск M4 из SRAM через ROM DFU, LCD RGB565, GUI Lacon и управление
пятью кнопками и энкодером. Владелец подтвердил изображение обоих статичных
тестов, корректную реакцию входов и улучшение скорости перерисовки.

Текущий этап — M2: управление и проверка производительности. M0/M1 выполнены.
XIP, загрузчик приложений с SD, SDK/ABI, DSP и IPC пока не реализованы.
M0 core удерживается в reset, RF TX выключен; SPI Flash и CPLD не программируются.

## Быстрый запуск

Нужны CMake >=3.18, GNU Arm Embedded в PATH, Python 3 и dfu-util.
Проверенная ARM toolchain — GCC 13.2.1, стандарт C++17.

```sh
git submodule update --init --recursive
cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=cmake/arm-none-eabi.cmake -DPORTAOS_INPUT_MHZ=96 -DPORTAOS_FAST_RENDER=ON
cmake --build build -j4
```

Войти штатной кнопкой DFU и reset в ROM DFU, проверить `dfu-util -l`.
Владелец загружает выбранный образ вручную:

```sh
dfu-util --device 1fc9:000c --alt 0 --download build/portaos_input_test.dfu
```

| Target | Назначение | Частота M4 |
|---|---|---:|
| portaos_lcd_test | Цветовые полосы без GUI | 12 MHz |
| portaos_ram | Lacon: PortaOS / System started | 12 MHz |
| portaos_input_test | Кнопки, энкодер, диагностика перерисовки | 96 MHz |

По умолчанию используются TN-параметры Mayhem; `PORTAOS_LCD_IPS=ON` выбирает
IPS-параметры. Тип панели автоматически не определяется. Подробные команды,
карта памяти, аппаратные reference и ограничения — в [BRINGUP.md](BRINGUP.md).

## Текущее состояние

Lacon закреплён как submodule на `2aea2b8`. Все проверенные оптимизации заливок,
шрифтов, нулевой рамки и отключённых полос прокрутки закоммичены в Lacon.
Аппаратные адаптеры находятся в PortaOS. Render buffer — 3840 байт (240×8 RGB565);
полного framebuffer на устройстве нет. Для четырёх измеренных горячих исходников
Lacon включён -O2 через CMake PortaOS, остальное собирается с -Os.

Input ELF/BIN/DFU: **107064 / 67392 / 67616 байт**. Данные, bss и резервы
heap/stack занимают 28712 байт SRAM1; реальные пики heap/stack ещё не измерены.
Целевая аппаратура — H4M и ранний HackRF One pre-r6, LPC4320; не r9/PRALINE.

На экране S/O/F и D/L — миллисекунды, P — **микросекунды**:
S — software rendering, O — остальная часть refresh, F — LCD flush;
D — декодирование букв внутри S, L — layout внутри O, P — остаток O после layout.

Последняя сообщённая полная тройка S/O/F: 11/10/10 ms после оптимизации шрифтов,
против исходных R49/F10 (~59 ms). Последующие отдельные замеры: O9, D7/L2/P6 ms.
Точный A/B для полос прокрутки: P6829–6835 us с правкой и P6954–6960 us без неё,
около 125 us выигрыша (1,8% P). Новая полная тройка S/O/F не сообщена;
не складываем результаты разных сборок в оценку текущего времени кадра.

## Программные проверки

```sh
cmake -S tools/host-tests -B build-host-controls -DCMAKE_BUILD_TYPE=Debug
cmake --build build-host-controls -j4
ctest --test-dir build-host-controls --output-on-failure
python3 tools/test_dfu.py
```

Семь host-тестов проверяют входы, partial/full отрисовку, заливку, alpha шрифта,
отсечение букв, рамки и полосы прокрутки. DFU-тесты проверяют упаковку и границы.
Это программные проверки; аппаратные результаты фиксируются отдельно.

## Исходники и дальнейшее направление

- `platform/lpc4320/` — startup, linker, clock, runtime, IRQ guard.
- `boards/h4m/` — LCD, общая шина, кнопки и энкодер.
- `system/` — DisplayOutput, тестовый экран, адаптер входов, измерения.
- `cmake/` — toolchain и настройки сборки/профиля.
- `tools/` — DFU packer, host-тесты и профиль Select.
- `lacon/` — самостоятельная GUI-библиотека; `licenses/` — notices заимствований.

План — в [TODO.md](TODO.md). Следующая минимальная проверка текущего этапа:
пики heap/stack и соответствие физических щелчков энкодера событиям при быстрой
работе. Переход к XIP требует отдельного согласования.

Долгосрочная цель — общая платформа из SPI Flash и независимые приложения с SD.
Модель SDK/ABI, RTOS, разделение M4/M0 и изоляция ещё не утверждены.
Общая лицензия нового проекта не выбрана; происхождение заимствований и их
лицензии перечислены в [BRINGUP.md](BRINGUP.md#происхождение-и-reference).
