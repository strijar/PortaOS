# PortaOS

**Small core. Endless applications.**

Минимальная C++ платформа для HackRF One pre-r6 + PortaPack H4M, LPC4320.
M0 — GUI/Lacon, SD/FAT и launcher; M4 — RX/DSP/вокодер. Оба ядра — 200 MHz.

**Текущий шаг DMR (2026-12-02):** перенос поведения Mayhem: один RX owner в
PendSV, FEC/вокодер в foreground, mono PCM 640 samples / 8 кГц, gain ×4 и
интерполяция ×3 в audio DMA IRQ. Сброс PCM больше не перезапускает DMA;
очередь, CallInfo, timeout и settling приведены к Mayhem. Встроенный Test удалён.
Владелец подтвердил звук и связь обрывов с обновлением GUI-счётчиков.
Счётчики удалены с экрана; CC/ID перерисовываются только при изменении
отображаемых значений. Volume — статическая подпись слайдера без числа. Временный slow-status
вариант убран. Новое приложение собрано, GUI-проверка отсутствия лишних flush
пройдена. Владелец подтвердил на устройстве: после удаления обновляемых
счётчиков прерывания звука устранены. Это текущий рабочий вариант.
Поле частоты использует блочный курсор Lacon: светлый выбранный разряд с тёмной цифрой.
RX теперь запускается при входе; частота применяется из Spinbox без Stop/Start DMA.
Автозапуск/live retune проверены программно, проверка на устройстве ещё предстоит.
Размеры, изменения и команды — в конце [TODO_DMR.md](TODO_DMR.md).

RF TX не включается. SPI Flash, CPLD и SD автоматически не записываются.

**Проверено владельцем:** изображение, кнопки/энкодер, hello с `M4 link OK`,
код выхода 42 и повторный запуск. I2C START и RITIMER input исправлены.
[История исправлений](BRINGUP.md#изображение-работает-исправление-ввода-m0-через-ritimer).

## Сборка и проверка DMR

Для ядра и DMR нужен только подмодуль `lacon`. Минимальный набор SGPIO/GPIO из HackRF и
четыре заголовка libopencm3 находятся в [third_party/hackrf_rx](third_party/hackrf_rx/README.md).
Внешние подмодули HackRF/libopencm3 для ядра и DMR не нужны. Исходники перенесены без
изменений; образ прошивки побайтно совпадает с рабочим вариантом до переноса.

```sh
export PATH=$HOME/toolchain/xpack-arm-none-eabi-gcc-15.2.1-1.1/bin:$PATH
cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=cmake/arm-none-eabi.cmake \
  -DCMAKE_C_FLAGS= -DCMAKE_CXX_FLAGS= -DCMAKE_ASM_FLAGS=
cmake --build build -j4
```

Пустые общие flags удаляют прежние M4 hard-float настройки из CMake cache;
ISA теперь задаётся отдельно каждому target. Собираются согласованные файлы:

- `build/portaos.bin` — **139928 B**, единый образ для SPI Flash.
- `build/apps/hello.app` — **1524 B**, скопировать на SD взамен старого hello.
- `build/portaos.elf` — M0, **205280 B**; `build/portaos_m4.elf` — M4, **28516 B**.
- `build/apps/dmr_voice.app` — **82436 B**, скопировать на SD.
- `*.raw.bin` — внутренние части, отдельно на устройство не загружать.

При работающей проверенной HackRF USB firmware в RAM владелец выполняет:

```sh
hackrf_spiflash -i -w build/portaos.bin
```

Порядок входа через ROM DFU и восстановления — [BRINGUP.md](BRINGUP.md#проверка-m0--200-mhz).
XIP BIN не является DFU RAM-образом.

Ожидается заголовок `SD M0 @200 MHz`. При открытии `dmr_voice.app` RX
запускается автоматически. Частота меняется на лету; сверху — `RX MHz:` и поле
высотой в строку шрифта. Под ней Volume и слайдер той же ширины, с дорожкой вдвое тоньше,
выровненный по полю частоты; ниже история пяти вызовов `CC:0 12345 -> 323244`.
Текущий вызов заполняет только первую строку, история сдвигается после окончания;
последовательные повторы одинаковых CC/ID не добавляются. Кнопки RX/Stop и подписи кодека
убраны; Exit останавливает приём через launcher. При коде выхода 0 браузер
автоматически пересканирует SD; ненулевой код показывается на экране. После предыдущего расширения
resident API нужны согласованные firmware и оба .app. Сборка приложений:
`python3.11 apps/dmr_voice/build.py` и `python3.11 apps/hello/build.py`.

## HackRF USB

Добавлено приложение [apps/hackrf](apps/hackrf/README.md): оригинальный HackRF One
RAM image из подключённого владельцем submodule. Оно забирает оба ядра и USB;
возврат в PortaOS — кнопкой Reset. Ядро/ABI не менялись.

```sh
git -C apps/hackrf/hackrf submodule update --init firmware/libopencm3
python3.11 apps/hackrf/build.py
```

Скопировать `build/apps/hackrf.app` (56288 B) на SD. Перепрошивка PortaOS не нужна,
если приложение собрано против установленного ядра. Сборка и программные
проверки прошли; владелец подтвердил работу приложения на устройстве.
Команды аппаратной проверки и особенности штатного CPLD startup — в
[README приложения](apps/hackrf/README.md).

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
(86632 B); SRAM1 — data 520 B и BSS 30464 B (Pipeline, decoder, audio), PSP 8192 B.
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

21 host-тест проходит. `python3 tools/test_dmr_decoder.py` проверяет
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

`python3 tools/test_dmr_phy.py` проверяет перенос PHY на двух реальных
IQ-фрагментах: сравнение bursts с Mayhem, reset/разрывы/тишина на host,
повторная обработка под Cortex-M4 QEMU. Нужны соседние Mayhem и
`../DMR/libdmr-wip` с fixtures, host C compiler, liquid-dsp и ARM toolchain.
Входной frontend 2 MHz используется только для подготовки IQ 19,2 kHz.
`python3 tools/test_dmr_frontend.py` дополнительно проверяет три ступени
2,4576 MHz → 19,2 kHz против исходного Mayhem под M4 QEMU и сохраняет оба
bursts на пересчитанных реальных IQ. Для подготовки IQ нужны NumPy/SciPy.
`python3 tools/test_dmr_call.py` проверяет Full/embedded LC и состояние
вызова на host/M4: CC/ID, slot, ошибки, reset/таймаут и EMB privacy.
Компоненты теперь включены в `.app`: перед непрерывной речью проверяются
frontend и короткий IQ16 → PCM. Полные IQ8-записи проходят тот же Pipeline
под QEMU (`python3 tools/test_dmr_decoder.py`, включая PHY/frontend/LC тесты).
При переходе на resident audio service требовалось обновить **firmware и оба
приложения** (`hello.app`, `dmr_voice.app`). Размер BIN прежний, содержимое новое.
После тона — IQ-проверка и тихий DMA/flush self-test, затем прежняя речь и
`IQ + speech PCM OK`. Ошибка flush показывается как `Audio flush test failed`.
Короткий IQ PCM проверяется по checksum и не воспроизводится. Новая
resident/flush сборка подтверждена владельцем: «работает без изменений». RF RX ещё нет. Детали — [BRINGUP.md](BRINGUP.md#dmr-phy-на-реальных-iq-фрагментах).

Подтверждённая сборка отделяет общий GPDMA clock/reset от аудиоканала 2, чтобы
Start/Flush/Stop звука не останавливали будущий RX на канале 0. Park проверяет
все DMA-каналы. Владелец подтвердил текущую сборку с компактным аудио:
«Проверил — работает». Firmware и оба apps обновляются вместе. Размер BIN прежний, содержимое новое.
Аудиобуферы уменьшены с 17328 до 2928 B; тон генерируется потоково, кадр
вокодера сохраняется между заполнениями 10 ms блоков. Опрос DMA — 1 ms.
Reference RX ring 16384 B и snapshot 4096 B теперь помещаются в SRAM1 с
остатком 2208 B, без уменьшения PSP; SRAM0 имеет ещё 13276 B свободного места.
Это расчёт места для RX, сами IQ-буферы/захват ещё не подключены.
Теперь RX складывает девять сжатых AMBE frames в очередь; FEC и вокодер
выполняются отдельно в foreground. Pipeline уменьшен на 856 B. Сброс поколения
отбрасывает устаревший PCM при privacy, разрыве и переполнении. Проверены
программно, включая PendSV с PSP; владелец подтвердил версию очереди:
«Работает, продолжай».
Новая итерация разрешает IRQ на время DSP: resident IRQ1 обслуживает TXEV,
SysTick — audio wake; перед park IRQ снова запрещаются. Владелец подтвердил эту IRQ-сборку:
«Работает, продолжай». Обновить **firmware и оба приложения**
вместе: build-id изменился, размеры BIN/apps прежние.
Следующий шаг — SGPIO RX и доставка IQ в Pipeline; при публикации PCM связать
поколение с audio flush. [Отчёт IRQ](BRINGUP.md#dmr-разрешённые-irq-в-dsp).
[Отчёт итерации](BRINGUP.md#dmr-очередь-ambe-и-разделение-контекстов).
Сверка буферов и банков — [BRINGUP.md](BRINGUP.md#dmr-компактное-аудио-и-сверка-памяти-с-mayhem).


Добавлен resident RX DMA channel 0: четыре блока IQ, IRQ2, snapshot с проверкой
перезаписи и остановка с удержанием памяти при stuck ACTIVE. QEMU прошёл;
владелец подтвердил сборку: «Работает, продолжай» (без запуска RX). Текущий DMR self-test DMA RX не запускает:
следующий шаг — SGPIO/pre-r6 prerequisites и приоритетная передача IQ в Pipeline.
DspContext расширен до 40 B при ABI 2; обновить firmware и оба apps вместе.
Размеры и проверки — [отчёт RX DMA](BRINGUP.md#dmr-rx-dma-channel-0).


SGPIO pre-r6 теперь связан с RX DMA: настраиваются clocks/reset, pinmux и
срезы A/H; поток разрешается после DMA, отключается до его остановки.
QEMU и прежние тесты проходят; владелец подтвердил SGPIO-сборку без включения RX.
Self-test RX пока не запускает: нужны RF/sample clock, CPLD prerequisite и
приоритетный IQ producer. Обновлять firmware и оба apps вместе.
[Отчёт SGPIO](BRINGUP.md#dmr-sgpio-pre-r6).


Добавлена M0 RX-служба pre-r6: VAA soft-start, sample/IF clocks, MAX2837 и
RFFC5072 с readback. `rf_prepare(frequency, lna, vga)` настраивает 100–1000 MHz:
центр RF−Fs/4, оба LO, RX low-pass routing и Q_INVERT. RF amp/TX/ANT_BIAS off.
rf_prepare оставляет MAX2837 standby и ADC shutdown; кнопка RX включает их
перед запуском M4. Self-test RF не включает. CPLD prerequisite установлен
для маршрута владельца: reset после DFU + проверенной HackRF firmware c95f6035.
Cold boot отдельно не подтверждён.
[Отчёт, ограничения и размеры](BRINGUP.md#dmr-rffc5072-и-rx-tuning).

Аудит CPLD: HOST_SYNC_EN теперь явно отключён через pre-r6 input/pull-down,
чтобы не наследовать ожидание внешнего sync. Целевая SGPIO/DMA проверка прошла.
[Результат и план аппаратной проверки](BRINGUP.md#dmr-cpld-sync-аудит).

Добавлен RX consumer через PendSV: он может прервать вокодер, а DMA IRQ — его.
Stop удаляет callback и pending PendSV до park. Consumer подключён к live mode приложения;
firmware/apps требуют совместного обновления. [Отчёт](BRINGUP.md#dmr-приоритетный-rx-consumer).

Связка live IQ → Pipeline → PCM на M4 реализована и проверена на записи IQ:
эталонный stereo PCM, reset при потерях и flush/stop. Ring/snapshot уже выделены,
в SRAM1 остаётся 1848 B. DspContext — 48 B с mode 0/1, Context M0 — 52 B.
GUI запускает self-test при открытии; кнопка RX применяет частоту и запускает
live IQ/audio. Энкодер выбирает поле/кнопку, Left/Right выбирают разряд частоты,
Up/Down меняют его. Поле в MHz, диапазон 100–1000 MHz; изменение применяется
только кнопкой RX. LNA/VGA пока 24/32 dB; RF amp/TX/bias выключены.
IQ blocks — число обработанных блоков по 2048 IQ samples, Lost — пропуски.
Stop останавливает M4 и выключает RF; Test возвращает речевой self-test.
Новая связка ещё не проверена на устройстве: следующий шаг — IQ/Stop/restart,
затем известный открытый DMR-сигнал. [Отчёт](BRINGUP.md#dmr-live-rx-из-gui).

Первый аппаратный RX остановился на `RF prepare: -1`. Исправлено требование
выключенных SSP1/MCPWM clocks; SSP1 сбрасывается до VAA. Повторный RX пока
не проверен. [Исправление и коды ошибок](BRINGUP.md#dmr-rf-prepare--1).

После clocks-исправления получен `RF prepare: -6` (MAX2837 init). Readback
регистра 1 исключён по локальному HackRF reference; ошибки MAX теперь содержат
этап и номер регистра. [Текущий отчёт](BRINGUP.md#dmr-max2837-readback).

Следующий аппаратный результат — `RX stopped: -46`: RF prepare прошёл,
отказал SGPIO Start. Исправлен переход с унаследованного источника PERIPH;
clock/reset/start ошибки разделены. [Отчёт](BRINGUP.md#dmr-sgpio-start).

RX стартует, но владелец сообщил нулевые IQ/Lost, мигающий RX LED и зависание Stop.
Это не подтверждает поток IQ. Текущая диагностическая сборка выводит
`M4 fatal: reset required` и C/P/L/X при fatal M4; эти строки нужны для
локализации сбоя. [Отчёт](BRINGUP.md#dmr-fatal-snapshot).

Получен fatal e031: RX DMA осталась ENABLE/HALT/ACTIVE. Исправлен ранний выход
Stop до сброса ENABLE; окончательная проверка quiescence сохранена. При RX DMA
ошибке экран теперь сохраняет позицию DMA до очистки. Причина отсутствия IQ
ещё не установлена. [Текущий отчёт](BRINGUP.md#dmr-rx-dma-abort).

Новый snapshot e031/8a4803ff/61001/100826e4 показывает остановку counters
после первого слова. Изменение порядка Start/Stop не помогло по повторной
проверке владельца. Тогда SGPIO был подключён через драйвер HackRF
(теперь это локальный набор third_party/hackrf_rx);
владелец подтвердил то же зависание. Source master 1 дал DMA error -42;
этот путь отменён по схеме шин LPC4320. После DMA bus probes владелец снова
получил прежний e031. Теперь до DMA проверяется реальный capture SGPIO:
при отсутствии свежих событий A/H — -53 и снимок SGPIO, DMA не запускается.
Владелец получил -53 с неподвижными A/H. Исправлен пропущенный Si5351
MS_FANOUT_EN для CLK1/2 от MS0. После правки владелец подтвердил отсутствие
зависания и рабочие Stop/Exit, но счётчики оставались нулевыми.
В обновлённом DMR app RX producer публикует счётчики независимо от аудиосервиса;
первый блок и изменение Lost показываются сразу. Владелец подтвердил рост
обоих счётчиков примерно один к одному. Для уменьшения отставания frontend.cpp
теперь собирается с -O3; владелец сообщил уменьшение относительных потерь,
но их всё ещё много. Добавлены измерения времени RX/copy и разделение потерь B/C.
Для этой сборки обновить firmware и оба apps. [Отчёт](BRINGUP.md#dmr-rx-timing-metrics).

Владелец измерил B≈2C, RX/Copy 2103/585 us при интервале блока ≈833 us.
Копирование snapshot теперь выполняется 16-байтным LDM/STM циклом из ETB RAM;
буферы и защита от перезаписи DMA сохранены. Сборка и QEMU RX проходят,
аппаратный выигрыш ещё не измерен. Обновить firmware и оба apps.
[Секции, проверки и загрузка](BRINGUP.md#dmr-rx-resident-copy).

После сверки перенесены быстрые FIR kernels Mayhem: объединённые SIMD shift/MAC
и зеркальное кольцо channel. В process больше нет memmove; bit-exact с исходным
Mayhem и IQ→PCM проходят. Аппаратное ускорение ещё не проверено. Для этой
итерации обновить только `build/apps/dmr_voice.app` на SD, ядро не менялось.
[Отчёт и размеры банков](BRINGUP.md#dmr-mayhem-fir-port).

После переноса FIR владелец получил немедленный `RX stopped -55`: это отказ
аудиоочереди по underrun. GUI теперь сохраняет при нём финальные IQ/Lost/B/C/
RX/Copy для диагностики; причина ещё не установлена. Обновляется только app.
[Отчёт](BRINGUP.md#dmr-audio-underrun-status).

Финальный аппаратный status перед -55: IQ 178, Lost 0, B/C 0/0, RX/Copy 875/77 us.
Убраны повторные Flash Stop calls из FIR/PCM inner loops, проверки сохранены
на границах блоков/codec frames и в resident audio service. Программные проверки
проходят, аппаратное устранение underrun ещё не подтверждено. Обновляется
только app. [Отчёт](BRINGUP.md#dmr-stop-at-block-boundaries).

Повторный -55 при IQ 29, B/C 0/0, RX/Copy 812/77: оптимизация Stop calls
не устранила отказ. Резидент сохраняет причину audio underrun, успешный RX Stop
сохраняет этот снимок. GUI выводит Audio guard/poll late/fill late/chain end.
Для этой диагностической сборки обновить firmware и оба apps.
[Отчёт](BRINGUP.md#dmr-audio-failure-reason).

DMR теперь открывается с `Ready: press RX`, без автоматического IQ/speech
self-test. DSP/RF запускаются по RX; Test доступен вручную. Для этой правки
достаточно заменить dmr_voice.app на SD. Audio fill late остаётся в работе.
[Отчёт](BRINGUP.md#dmr-open-without-self-test).
