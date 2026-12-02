# DMR Voice для PortaOS

## Цель и границы

Сделать `apps/dmr_voice/dmr_voice.app`: приём открытой DMR-речи с RF-входа
HackRF One pre-r6, вывод звука на PortaPack H4M, настройка частоты/усиления/
громкости, отображение CC, SRC, DST и типа вызова. Приложение загружается с SD,
выходит в браузер и допускает повторный запуск без reset.

Это план и текущий статус поэтапного переноса. Основание — локальный Mayhem
`../portapack-mayhem.strijar`, commit `fd78b3b159f108d866931038dfdb2c6832ea447f`
(рабочее дерево чистое), и текущий PortaOS с Lacon `2aea2b8`.
В каталоге build Mayhem готовых DMR ELF/MAP не найдено: ниже отделены
константы/лимиты исходников от размеров реальной сборки.

Владелец уточнил обязательную архитектуру: **M0 — весь GUI и launcher,
M4 — DSP/вокодер, рабочий профиль обоих ядер — 200 MHz**. Совмещать GUI и DSP
на M4 не планируем. M0/IPC и fast clocks теперь являются первым этапом,
а не запасным вариантом после неудачи. Это новое указание владельца заменяет
прежнее ограничение не запускать M0/не разрабатывать IPC для этого этапа.
Текущая сборка переносит GUI на M0 и задаёт 200 MHz; владелец подтвердил
ввод, hello, M4 link OK, Exit 42 и повторный запуск. M4 теперь загружает реальный AMBE payload; проверка новой сборки на устройстве ещё не выполнена.

Без RTOS и RF TX. Не переносить PRALINE/r9, весь Mayhem HAL, систему приложений
или его GUI. Использовать Lacon на M0. Существующий прямой C++ API сохраняется
между M0 GUI-приложением и M0 библиотеками; межъядерная связь — отдельный
минимальный протокол. Первый decoder/FEC импортирован, происхождение — [SOURCES.md](apps/dmr_voice/SOURCES.md).

DMR Voice хорошо проверит память и непрерывную обработку, но его успех не
доказывает автоматически пригодность платформы для всех будущих приложений.
Основной риск здесь — задержки обслуживания IQ, а не только общий объём RAM.

## Что действительно используется в Mayhem

Поток данных:

```text
RF RX / MAX2837 / MAX5864 / HackRF CPLD
  → SGPIO → GPDMA → 4 блока IQ8 по 2048 комплексных отсчётов
  → snapshot 2048 IQ8
  → FIR24 + Fs/4, /8: 2457600 → 307200 Гц
  → FIR32, /8: 307200 → 38400 Гц
  → channel FIR32, /2: 38400 → 19200 Гц
  → FM discriminator → RRC → sync/timing → DMR bursts / timeslot
  → voice extraction → 3 × 72 бита → AMBE FEC → 3 × 49 бит
  → ARM вокодер → PCM16 8 кГц, 160 отсчётов на 20 мс
  → gain ×4 с насыщением → PCM ring → интерполяция ×3
  → GPDMA → I2S0 stereo 24 кГц → аудиокодек / наушники / динамик
```

| Компонент | Назначение и зависимости | Решение для PortaOS |
|---|---|---|
| `ui_dmr_voice.*`, `main.cpp` | Mayhem widgets, NavigationView, ReceiverModel, SettingsManager, MessageHandlerRegistration, extended app header | Переписать экран на M0: настоящие объекты Lacon, общие стили и GuiScope. `.ppma`/header v4 не поддерживать |
| `proc_dmr_voice.cpp` | Соединяет decimators, PHY, voice output; retune, settling, сброс при потерях IQ, статус | Перенести поведение в M4-часть приложения; заменить BasebandProcessor/EventDispatcher и общий Mayhem shared_memory |
| `dmr/rx_thread.*` | ChibiOS RX thread NORMALPRIO+20, semaphore, SGPIO/GPDMA, snapshot, учёт DMA backlog | Новый аппаратный адаптер PortaOS; сохранить контроль поколения/перезаписи блоков |
| `dsp_decimate.*`, `dsp_fir_taps.*`, `simd.hpp` | Три конкретных фильтра, Cortex-M4 SIMD, std::array и динамическое хранилище последнего FIR; hal.h | Выделить только используемые классы/таблицы и зависимости SIMD. Не импортировать весь DSP каталог |
| `dmr/src/phy/*` | Float discriminator (`cargf`/libm), RRC, кольцо истории, поиск sync, timing/drift, отслеживание слотов | Сохранить алгоритмы; заменить только allocation seam и обвязку |
| `receiver.*`, `burst.c`, `voice.c`, `data.c`, `embedded.c` | Сборка bursts, CC, voice bits, full/embedded link control | Перенести нужные функции и headers, без самостоятельного стека всех служб DMR |
| `call_info.*` | SRC/DST, group/private, full LC и embedded LC, terminator | Сохранить проверки валидности и очистку устаревших ID |
| `ambe_fec.c` | Deinterleave, Golay, descrambling, 72 → 49 бит, отказ при неисправимых ошибках | Перенести на M4 с тестовыми векторами |
| `vocoder/decoder.cpp`, `vocoder_rx.S`, `vocoder_common.S`, `portable_decoder_state.inc` | ARM Thumb decoder, state 2048 B, два вызова по 80 PCM samples на кадр | Использовать на M4. Не подменять mbelib или внешним чипом; проверить линковку, ABI и сброс state |
| `voice_output.*`, `voice_pcm.hpp`, `voice_gain.hpp` | Очередь 9 AMBE frames, epoch, PCM 640 samples, audio DMA, mutex через chSysLock | Сохранить правила очередей/сброса, отделить от ChibiOS и фиксированного shared_memory |
| `radio.cpp`, `receiver_model.cpp`, `tuning.cpp`, `rf_path.cpp` | Настройка частоты, диапазона, инверсии IQ, усилений, LPF и направления | Минимальная RX-служба PortaOS для pre-r6; никаких TX методов в первом API |
| `clock_manager.cpp`, `hw/si5351.*` | Частоты ADC/RF/audio, отдельная от M4 тактовая схема | Bootstrap устанавливает 200 MHz; далее M0 управляет RF/audio clocks по согласованному протоколу |
| `audio.cpp`, `wm8731.*` / `ak4951.*`, `i2s.hpp`, `gpdma.*` | Codec detection/control, 24 kHz I2S, mute/volume, DMA | Проверить фактический кодек H4M по reference/detection; минимальный output-only адаптер |
| `baseband_api.cpp`, `event_m4.cpp`, `message*`, `portapack_shared_memory.*` | Межъядерный запуск/остановка, события и статусы | Минимальный M0↔M4 IPC: start/stop/retune, ACK/error и status snapshot; Mayhem message framework не переносить |

Уточнения поведения исходного приложения:

- UI и управление радио/кодеком — на M0; DSP, RX thread, вокодер и audio ISR —
  на M4. Вокодер выполняется в event loop и может быть вытеснен RX thread.
- Вход 2457600 IQ samples/s, аналоговая полоса задаётся 1750000 Hz.
  Это не ширина DMR-канала после цифровой фильтрации.
- Fs/4 преобразование связано со смещением LO в ReceiverModel; для обычного
  положительного диапазона RX offset равен −614400 Hz. Нельзя перенести
  фильтр отдельно и настроить LO прямо на показанную частоту. Сверить также
  IQ sign/order и mixer inversion, особенно при переходе RF-диапазона.
- Последний FIR: passband до 5800 Hz, stopband от 9600 Hz; PHY работает
  при 19200 Hz, то есть 4 samples/symbol для 4800 symbols/s.
- Отслеживаются слоты, но воспроизводится один выбранный поток. Полноценного
  одновременного декодирования двух голосовых каналов/ручного выбора TS в UI нет.
- Embedded privacy приводит к reset/mute; декодирование защищённой речи не
  является задачей. Не добавлять trunking, сканер, запись, базу ID или waterfall.
- Статусы формируются примерно раз в 0,5 s либо при смене audio_active;
  recent/voice timeout также 0,5 s. После retune settling 20 ms, после потерь
  IQ — не менее 2 ms. Сохранять mute/reset и generation при смене канала.
- Очередь PCM начинает играть после заполнения 640 samples (80 ms при 8 kHz).
  Не выдавать это за полную end-to-end задержку.
- В reference PHY allocation фактически живёт до перезагрузки M4 RAM.
  В PortaOS нужен явный destroy: ядро после выхода продолжает работать.

## Память: исходные ограничения и доступный бюджет

Mayhem использует extended v4: до 88 KiB кода M4 в SRAM0, 32 KiB data/
BSS/stacks/heap в SRAM1; верхние 8 KiB SRAM1 поделены между M0 UI (до 4 KiB)
и snapshot (4 KiB по 0x10089000). Это лимиты linker, не фактический размер
DMR-кода. Стек main 4096 B, interrupt stack 1024 B; RX working area запрошена
на 2048 B плюс служебные расходы ChibiOS.

`dmr_voice.ld` требует остаток heap не меньше 21120 + 512 B. Его комментарий
перечисляет processor, PHY, FIR и IQ DMA; это не весь RAM footprint.
В `proc_dmr_voice.cpp` размер processor ограничен 704 B, а комментарий linker
говорит о 712 B: для окончательных чисел брать sizeof/map, не складывать
устаревшие комментарии. RSSI thread намеренно отсутствует из-за памяти.

| Существенный потребитель reference | Размер / характер |
|---|---:|
| RX DMA: 8192 IQ8 × 2 B | 16384 B, без allocator metadata |
| Snapshot: 2048 IQ8 × 2 B | 4096 B |
| Scratch после первого decimator: 256 IQ16 | 1024 B |
| PCM ring: 640 × int16 | 1280 B |
| Audio DMA: 2 × 32 stereo words | 256 B + 2 LLI |
| AMBE queue | 81 B payload + индексы/epoch |
| Decoder state | 2048 B mutable + отдельная initial-state таблица |
| PHY | 3616 B по комментарию linker; включает float history ring 2560 B |
| Channel FIR | около 400 B по бюджету linker, не сверх уже учтённого heap |
| Временный PCM frame | 320 B на стеке service, плюс стек самого decoder |

Эти строки не следует складывать с heap целиком: часть уже входит в него.
Объём ASM-файлов на диске не равен размеру слинкованного кода/таблиц.

До переноса GUI текущий PortaOS: `__ramfunc_end = 0x100024c8`, резерв AHB0 целиком за ядром.
Разрешённые области `.app` согласно validator и текущему ELF:

| Банк | Полуинтервал адресов | Доступно приложению |
|---|---|---:|
| SRAM0 | 0x100024c8..0x10018000 | 88888 B |
| SRAM1 | 0x10080000..0x1008a000 | 40960 B |
| AHB1 | 0x20008000..0x2000c000 | 16384 B |
| ETB в SRAM mode | 0x2000c000..0x20010000 | 16384 B |
| Всего | код, данные, PSP и буферы вместе | **162616 B** |

Старое число 163624 B относится к прежнему hot_end, не к текущему ABI-3 ELF.
Непрерывное окно SRAM0 на 1224 B меньше лимита Mayhem 88 KiB. Это ещё не
доказательство нехватки: реальный linked DMR может быть меньше, а часть кода/
таблиц можно разместить отдельным сегментом. Но бинарник Mayhem по адресу 0
нельзя просто загрузить как наше приложение: нужны пересборка и новая карта.

Эта таблица описывает **только старый M4-only ABI 3**. После переноса GUI
на M0 адрес 0x100024c8 и число 162616 B перестают быть контрактом нового app.
Нельзя оставить старый validator, который разрешает приложению затереть
память работающего M0. Сначала общая карта, затем новые linker/packer/loader.

Кандидат новой раскладки, без обещания размеров до линковки M0:

| Область | Предлагаемый владелец |
|---|---|
| SPI Flash | M4 bootstrap/resident control и M0 ядро/Lacon/fonts; один итоговый BIN |
| SRAM0 96 KiB | Преимущественно M4 DSP code/rodata; прежние GUI hot sections отсюда убрать |
| SRAM1 40 KiB | M4 data/BSS, DSP buffers, DMA, PSP; считать всё вместе |
| AHB0 32 KiB | M0 GUI data/BSS/heap/stack, включая render buffer |
| AHB1 16 KiB | Кандидат под M0 hot code и GUI-сегменты загружаемого приложения |
| ETB SRAM 16 KiB | Явно разделённые IPC и resident M4 state/stack; остаток распределить по реальной линковке |

Это не закреплённые поддиапазоны. Если M0 hot code/UI не помещаются в AHB1,
перераспределить остатки AHB/ETB по map, не вводить второй «large app» режим.
В частности, 16 KiB IQ DMA больше не резервируются в AHB1 одновременно с M0.
CPU-тест банка не доказывает доступность выбранному GPDMA master: сверить
bus matrix и реальные DMA addresses. Векторы, boot stacks, resident M4 loop,
IPC, GUI app, DSP app и их стеки должны иметь непересекающиеся интервалы,
зафиксированные linker ASSERT и проверкой общего manifest.

Heap/new/delete — отдельные для каждого ядра; M0 не освобождает M4 pointers
и наоборот. Большие DSP/DMA buffers принадлежат M4-части приложения, включая
внутреннее хранилище FIR и PHY allocation seam. В постоянный M0 heap они не идут.

## Выполнение и граница ядра

### Владельцы ресурсов

| M0 | M4 |
|---|---|
| Lacon, fonts/styles, LCD/control latch, input, браузер, SD/FAT и launcher | RX SGPIO/GPDMA, decimation, PHY, FEC, AMBE decoder |
| GUI-код приложения и его обычные callbacks | DSP-код приложения, IQ/PCM buffers и audio DMA IRQ |
| I2C/SSP control: RF tuning/gain, Si5351, codec volume/mute | Обслуживание real-time потока и подтверждение остановки/перенастройки |
| Передача настроек и отображение согласованного status snapshot | Публикация CC/SRC/DST/состояния и ошибок |

GPDMA controller/его IRQ и активные DMA channels принадлежат M4. M0 не
перенастраивает их параллельно. I2S/codec stop/rate changes согласуются с M4;
RF clock/tune changes выполняются только после quiesce ACK. Общие CGU/CCU/RGU
не являются двумя независимыми наборами регистров. Bootstrap временно владеет
инициализацией часов/I2C, затем передаёт управление M0 и не трогает эти драйверы.

### Boot и 200 MHz — обязательный первый этап

1. ROM загружает M4 bootstrap из общего XIP-образа. M0 пока удерживается
   в reset. Bootstrap использует собственные проверенные stack/data и
   настраивает AHB/ETB до доступа второго ядра.
2. Подготовить минимальные питание/reference-clock/I2C0/Si5351 для pre-r6.
   Reference `set_cpu_clock_speed()` использует GP_CLKIN 40 MHz, N=2, M=10,
   затем промежуточные 100 MHz, выдержку >50 us и DIRECT → 200 MHz.
   Ветки r9 с 10 MHz и PRALINE не использовать.
3. До перенастройки PLL перевести зависимые clocks в безопасное состояние.
   Код перехода и literal pools — SRAM; M0 ещё не выполняет XIP. Проверить
   lock с таймаутом и явным отказом, а не бесконечным ожиданием.
   Финальный reference профиль: cores 200 MHz, IDIVC /1, SPIFI через
   IDIVB /2 = 100 MHz. Проверить flash timing/readback и отсутствие XIP fetch
   из кода/IRQ во время перехода; не оставить SPIFI /3 от старого PLL 288 MHz.
4. Опубликовать готовую карту/boot state, включить M0APP clock, назначить
   `M0APPMEMMAP` на векторы M0 и отпустить только нужный reset. У M0 отдельный
   startup/vector layout; не выполнять M4 FPU/VTOR initialization на M0.
5. M0 запускает constructors, LCD/input/Lacon/SD. M4 переходит в постоянный
   idle/dispatcher до запуска DSP. Общая частота 200 MHz сохраняется после
   выхода из приложения; не переключать PLL при каждом запуске DMR.
6. Пересчитать SysTick каждого ядра, delays, I2C/SSP и производные периферийные
   clocks. Удалить из M0 пути обязательное обращение к M4 DWT/CYCCNT:
   используемые сейчас `cycle_counter_start`, render profiling и wrappers
   требуют разделения по ядрам. Для необходимых таймаутов — подходящий timer.

Mayhem показывает рабочую последовательность запуска M0 из SPIFI через
`CLK_M4_M0APP_CFG` и `M0APPMEMMAP`; не копировать его массовый peripheral reset
или ChibiOS startup. Новая сборка обязана проверять обе архитектуры отдельно:
M0 — Cortex-M0/Thumb/soft-float без M4 DSP/FPU инструкций; M4 — Cortex-M4/
hard-float. Нельзя линковать M0 с сегодняшним `liblacon.a`, собранным для M4.
Нужны отдельные target compile flags, runtime/libgcc и таблицы экспортов.

### Прямой C++ GUI API и один `.app`

Старый ABI 3 связывает M4 application callbacks с M4 Lacon symbols. После
переноса GUI это бинарно несовместимо. Не пытаться вызывать M4 callbacks на M0,
передавать vtables/Object/Group/Style через IPC или исполнять hard-float код на M0.

- GUI-часть приложения собирается для M0 и прямо использует M0 Lacon,
  new/delete, именованные общие стили и обычные callbacks. API не превращается
  в удалённые handles/factory. `GuiScope` и дерево виджетов живут на M0.
- DSP-часть собирается для M4; использует локальные DSP-классы/экспорты M4.
  Вызовы объектов остаются обычными C++ только внутри своего ядра.
- Сохранить один файл `.app`, расширив версию контейнера/ABI: CPU-владелец
  сегмента, M0 GUI entry/stack, необязательный M4 DSP entry/stack, совместимость
  обеих сборок ядра и IPC. Конкретный header зафиксировать перед реализацией.
  Для GUI-only hello M4 payload отсутствует. Это один формат с optional DSP,
  а не отдельные standard/extended форматы Mayhem.
- Packer объединяет две архитектурные сборки; loader проверяет весь manifest,
  CRC, оба entry/stack и отсутствие пересечений **до запуска любого payload**.
  Старые ABI-3 apps отклоняются до mapping; hello пересобирается для M0.
- Разрешить загрузку только когда M4 подтверждённо parked вне app RAM и
  не держит DMA/IRQ/callbacks. После загрузки/барьеров — start с generation,
  bounded ready ACK, затем нормальная работа GUI. При ошибке второго запуска
  убрать уже созданные ресурсы; не показывать success по факту копирования.

### Минимальный IPC и жизненный цикл

Достаточно фиксированных команд Start/Stop/Configure, ACK/error и status.
Один владелец каждого producer/consumer индекса, выровненные 32-bit поля,
явный порядок публикации (барьеры), sequence/generation; никаких STL объектов
или сырых GUI pointers. `volatile` само по себе не даёт корректного протокола,
а PRIMASK блокирует IRQ только текущего ядра и не является межъядерным lock.
На M0 проверить, что выбранные атомарные операции не требуют скрытых locks
или недоступных инструкций. IRQ/event через CREG TXEVENT/SEV — уведомление,
не замена хранению команды и проверке условия после пробуждения.

При retune: M0 запросил quiesce → M4 остановил RX/сбросил очередь и подтвердил
→ M0 изменил RF → M4 применил новую generation, settling и возобновил RX.
При Exit: mute → Stop → ACK/parked после остановки DMA/IRQ → уничтожение M0
GUI и выгрузка обоих payload. При таймауте не переиспользовать app RAM;
показать ошибку и выполнить заранее определённый безопасный stop/recovery.
Нельзя считать M4 остановленным по одному выставленному M0 флагу.

### Обработка RX и вокодера на M4

2048 samples при 2457600 Hz — один DMA block каждые **0,833 ms**.
Четыре блока — 3,333 ms, безопасный backlog — максимум три готовых блока
(~2,5 ms). AMBE frame даёт 160 samples за 20 ms; audio DMA требует 32 stereo
samples каждые 1,333 ms. Перенос GUI устраняет его конкуренцию за CPU M4,
но не делает длинный вызов вокодера автоматически безопасным для RX.

Сохранить вытеснение RX относительно decoder как свойство исходного Mayhem,
заменив ChibiOS минимальным bounded приоритетным обслуживанием M4. IRQ/DMA
ack короткие; обработка RX/decimation с приоритетом над foreground codec,
без Lacon/SD/malloc/printf внутри ISR. PHY распределить по контекстам исходя
из реальных границ обработки, проверить MSP/FPU context. Переполнение IQ/PCM
даёт явный reset/mute, не порванный звук. GUI и DSP не разделяют heap или
исполнение callbacks, хотя RAM/bus/SPIFI остаются общими аппаратными ресурсами.

## Аппаратные зависимости, которых пока нет в PortaOS

- I2C0/SSP1 и конкретные pin mux/dividers для pre-r6; Si5351, MAX2837,
  RFFC507x, MAX5864, RF path GPIO/power. Использовать локальные board/gpio/
  драйверы Mayhem как reference, не брать ветки MAX2839/PRALINE.
- SGPIO capture, GPDMA controller, DMAMUX, descriptors и IRQ. Reference использует
  SGPIO channel 0, I2S TX channel 2; это выбор Mayhem, проверить отсутствие
  конфликтов у PortaOS. Обрабатывать DMA overrun/error, не только успех.
- Важное предусловие: Mayhem вызывает `hackrf::cpld::load_sram()` для HackRF
  CPLD. Рабочий LCD не подтверждает подходящую gateware RF-тракта. Уточнить,
  что находится в CPLD после cold boot/ROM DFU; при необходимости отдельно
  обеспечить загрузку нужной volatile SRAM-конфигурации. Это не EEPROM update.
  Не импортировать автоматически `check_portapack_cpld()` с прошивкой CPLD
  дисплейной платы, и не выполнять запись CPLD/Flash в рамках этого плана.
- Аудиокодек определяется reference через WM8731/AK4951; нельзя объявить H4M
  одним из них только по названию платы. Добавить проверку наличия кодека,
  output-only I2S 24 kHz, volume/mute и control latch, не затирая LCD/power bits.
- При Exit: M0 mute/Stop → M4 stop RX/audio/DMA, снять pending IRQ/callbacks,
  освободить DSP state и ACK/park → M0 закрыть GUI и вернуть браузер. Ни один descriptor, ISR или
  callback не должен ссылаться на выгружаемую app RAM. Такой же cleanup нужен
  при частичном отказе запуска. Полного fault recovery текущий ABI не даёт.

## План реализации

Перенос платформы и hello подтверждён владельцем на устройстве. Затем
DMR в одном `apps/dmr_voice/`. Без отдельных постоянных тестовых приложений
и заглушек.
Не превращать каждый пункт в серию замеров: проверка должна отвечать на
конкретный вопрос — речь декодируется, поток не теряется, выход освобождает ресурсы.

### 0. M0 GUI + M4 DSP infrastructure, 200 MHz

- [x] Разделены M0/M4 flags, startup/runtime, linker и exports;
  ASSERT и проверка двух ELF контролируют карты и независимые стеки.
- [x] Подготовить bootstrap и профиль 200 MHz для pre-r6, безопасный переход
  PLL/SPIFI, запуск M0 из SPIFI. M4 в idle, DSP пока не запускается.
- [x] Перенести Lacon, LCD/input, тему/fonts, SD/FAT и браузер на M0.
  Убрать M4-only profiling/FPU assumptions из M0 пути. RF TX выключен.
- [x] Реализован boot ready/ping с sequence, CPUID и таймаутом для hello.
- [x] IPC start/stop/park с generation для реального M4 payload; таймаут фатален.
  Владение и текущий запрет DSP IRQ/DMA описаны в [контракте](apps/dmr_voice/CONTAINER.md).
  Владение GPDMA/I2S будет реализовано на этапе звука.
- [x] ABI оставлен **2** по указанию владельца, hello и C++ exports перенесены
  на M0; старая карта и build-id отклоняются до mapping.
- [x] Единый `.app` v2: M0 GUI и optional M4 payload, при этом ABI остаётся 2.
  Build-id M0 транзитивно привязывает приложение к resident M4.
- [x] Проверены ISA/ABI ELF, векторы/entry, границы банков, PSP bridge,
  импорты и отказ при неверной карте/build-id.
- [x] QEMU: реальный payload/PSP bridge, Stop, отмена и повторный вход;
  resident очищает app entry/stack перед park. Аппаратный mailbox/Exit ещё не проверен.
- [x] Владелец подтвердил M0 GUI/ввод, hello с M4 link OK, Exit 42 и
  повторный запуск. Hello проверяет CPUID и реальный ответ M4. Отдельный
  Rescan в новой сборке не подтверждён; дополнительных замеров не требуется.

Результат: целевая двухъядерная платформа. Только затем переносить DMR.

### 1. Вокодер и память реального приложения

- [x] Создать M0 GUI-часть DMR app с Lacon-экраном и Exit, а в M4-часть включить
  decoder wrapper, две ASM единицы, initial state и AMBE FEC с notices. Подключить к общей сборке.
- [x] Подать фиксированные channel frames из локальных записей; проверить
  PCM против reference на той же последовательности reset/decode. FEC проверить
  отдельно на корректных/повреждённых frames. Все 960 PCM samples совпали с
  исходным Mayhem, включая повторный reset. Независимая проверка речи/privacy
  для этих fixtures отсутствует; успешный RF/звук этим не доказан.
- [x] Проверить фактический linked footprint, undefined symbols, relocations,
  `.data/.bss` и PSP. Векторы/стартуп Mayhem не включать. Не менять алгоритм
  decoder одновременно с первым переносом.
- [x] Убедиться, что повторный вход сбрасывает decoder state, а Exit возвращает
  браузер. На этом шаге допустим результат PCM/checksum без аудиодрайвера.

Результат: тяжёлая ARM-зависимость реально работает внутри `.app`, а не только
компилируется. Следующий шаг — услышать её выход.

### 2. Звук: AMBE → PCM → H4M

Тон и короткий PCM аппаратно подтверждены владельцем после исправлений
DMA burst и SCU pinmux. Текущая сборка переходит к непрерывному образцу
178 кадров / 3,56 s из локального `mbelib-testing/sample.amb`. Его PCM
побитно совпадает с исходным Mayhem; WAV для сравнения создан в build/dmr_oracle.
На M4 работает очередь из трёх PCM-блоков по 60 ms. Конечная ссылка DMA ведёт
на нулевой блок: при опоздании producer звучит тишина, возврат содержит underrun.
Это первый конечный поток без RF, не полная RX-очередь будущего радиотракта.

- [x] M0 codec control и M4 I2S/GPDMA output services, probe/volume/mute.
- [x] M4 streaming PCM/gain/interpolation → I2S stereo 24 kHz; программные
  проверки окончания, underrun/timeout/error/cancel и повторного запуска.
- [x] Владелец подтвердил звук без прерываний, правильный темп, повторный
  запуск и Exit во время речи без зависания.
- [x] Исправлен возврат `-5` при обычном Exit до окончания речи: теперь `42`.
  Ошибки кодека/PCM/DSP сохраняются; сборка и 20 host-тестов проходят.
- [x] Владелец подтвердил исправленный Exit `42` на устройстве.
- [ ] Mute, Replay и hello после потокового DMR отдельно не подтверждены.
  Сравнение разборчивости с WAV не заявлено.

Результат: слышимая речь из DMR app без RF. Уже проверены вокодер, память,
аудиотракт и жизненный цикл приложения.

### 3. PHY и DMR-протокол без аппаратной неопределённости

Первый участок реализован отдельно от рабочего audio app:

- [x] PHY на 19,2 kHz: discriminator, matched filter, sync/timing и burst.
  Только нужные C-модули Mayhem, без RTOS/heap: `dmr_phy_rx_init` принимает
  выровненное caller-owned storage (3608 B на M4, 3640 B на host).
- [x] Два реальных HackRF fixture: bursts побитно совпадают с исходным Mayhem
  и JSON, извлечённые channel frames — с существующим FEC/PCM oracle.
- [x] Host: блоки 1/129/257 samples, reset/reacquisition, NaN/Inf разрыв,
  тишина, недостаточный/невыровненный storage. M4 QEMU: оба fixture,
  reset/restart, сброс незавершённого burst.

`python3.11 tools/test_dmr_phy.py` использует локальный libdmr frontend только
на host: исходные записи имеют Fs 2 MHz и offset +18,75 kHz. Это **не**
проверка трёх Mayhem decimator-ов с входом 2,4576 MHz (для них теперь есть
отдельный `tools/test_dmr_frontend.py`). CF32 19,2 kHz создаётся
в build, не включается в firmware. Полный этап ниже ещё не завершён.

- [x] Три decimator-а: фиксированный `Frontend`, 128 IQ8 при 2,4576 MHz →
  один IQ16 при 19,2 kHz. Fs/4 down, прежние taps/округление/насыщение,
  state 352 B без heap. M4 SMLALD и host scalar совпадают с исходным Mayhem.
- [x] `tools/test_dmr_frontend.py`: нули, PRNG, rails, Fs/4, impulse, повторный
  reset того же объекта; две реальные записи пересчитаны на входную частоту
  frontend, выход совпал с Mayhem на M4, оба PHY bursts побитно сохранены.
- [x] Full LC/embedded LC из Mayhem и CallInfo с caller-owned state 176 B:
  CC/SRC/DST, group/private, phase selection, EMB privacy, timeout 0,5 s.
  Старые ID очищаются при ошибках, смене CC, пропуске burst и reset.
- [x] `tools/test_dmr_call.py`: host + исходные Mayhem C decoders + M4 QEMU;
  header/terminator, embedded/коррекция, чужой slot, таймаут/переполнение
  elapsed, reset/повтор, пропуск/дубликат, небольшой timing drift, CRC/QR
  ошибки, неподдержанный LC и EMB privacy. Тестовые LC сгенерированы локальным
  libdmr; дополнительно проверены известные center words из test_embedded.c.
- [x] Компоненты объединены в M4 app: code 84520 B из 96 KiB,
  data+bss 25336 B из 32 KiB, PSP 8192 B отдельно. Constructor/heap не нужны:
  Pipeline создаётся placement-new в BSS; PHY получает его storage.
- [x] На устройстве app проверяет PRNG frontend и заранее включённые 1536 IQ16
  samples → один burst/3 AMBE/480 PCM. Затем идёт прежняя речь 3,56 s.
  IQ PCM проверяется checksum, не выводится в динамик.
- [x] M4 QEMU читает два полных производных IQ8-потока через semihosting:
  frontend → PHY → CallInfo → FEC → vocoder совпадает с прямыми channel frames.
  Проверены pending PCM reset/privacy/FEC/gap/timeout/overflow, чужой slot,
  LC/terminator; отмена в IQ self-test, повтор и 8 KiB PSP с guard.
- [x] Владелец подтвердил работу обновлённого app на устройстве.
- [ ] Непрерывная обработка RF/IQ одновременно с DMA, flush уже опубликованных
  DMA блоков при retune/privacy и корректная остановка RX — этап интеграции RX.

Ограничения LC-переноса: Full LC BPTC извлекает биты без исправления ошибок,
затем проверяется RS; privacy пока распознаётся по EMB-флагу. PI header/service
options и применение privacy к реальной PCM-очереди ещё не реализованы.
- [ ] На host прогнать известную IQ-запись через те же алгоритмы, сверить bursts,
  CC/SRC/DST и PCM с reference. На M4 использовать ограниченный заранее
  загруженный фрагмент для проверки float/SIMD и объединённого RAM layout.
- [ ] Проверить потерю IQ, retune/reset, плохой FEC, privacy и отсутствие сигнала:
  не оставлять старые ID, чужой slot или PCM предыдущего канала.

Не делать непрерывное IQ-чтение с SD условием этого этапа: текущая SD работает
в 1-bit/400 kHz, теоретический потолок только 50 kB/s до накладных расходов.
Сырой вход IQ8 требует 4,9152 MB/s, даже IQ16 19,2 kHz — 76,8 kB/s.
Последовательное чтение низкоскоростных AMBE frames возможно, но не заменяет RF RX.

### 4. Реальный RX и обслуживание потока

Подготовлен resident-механизм обслуживания/flush, RF пока не включён:

- [x] AudioService вызывается между DMA polls и до/после fill. При нём SysTick
  будит WFI через 1 ms; это кооперативный сервис, не гарантия RX deadline.
- [x] AudioFlush=2 возвращается после mute/halt/quiesce и очистки всех PCM
  буферов; при stuck DMA сохраняется ownership и запрещён park/reuse.
  Callback не имеет права менять опубликованные DMA buffers.
- [x] QEMU: flush до prefill, после первого fill, во время вывода и после
  refill; restart, callback failure/invalid action, Stop priority, slow-service
  underrun. DMR содержит тихий hardware self-test до обычной речи.
- [x] Владелец подтвердил новую сборку: «работает без изменений». Сам сервис
  пока обслуживает только self-test; RX producer и связь с privacy/retune впереди.
- [x] Устранён конфликт общего GPDMA: resident инициализирует контроллер один
  раз до M0, audio управляет только каналом 2 и своим полем DMAMUX. Park
  проверяет ENABLE/ACTIVE всех восьми каналов. Контроллер остаётся включённым.
- [x] ARM-сборка, 20 host-тестов и QEMU 6.2 Cortex-M4 прошли. В oracle все
  18 stream-сценариев и one-shot выполняются с моделируемым активным каналом 0;
  его регистры/TC/error/mux сохраняются. Проверены reset timeout, занятой
  канал 2 и запрет park для enabled/active каналов. Это не live RX тест.
- [x] Владелец подтвердил текущую сборку GPDMA/10 ms audio: «Проверил — работает».
  Отдельные DMR/Replay/Exit/hello и fault-сценарии не перечислены.
  Программные результаты и размеры — [BRINGUP.md](BRINGUP.md#dmr-общий-gpdma-перед-rx).
- [x] Сверены размеры и банки Mayhem: PCM 1280 B + IQ scratch 1024 B размещены
  в shared SRAM0, DMA audio — 256 B; RX ring/snapshot — 16384/4096 B.
  Прежняя нехватка относилась к SRAM1 с нашими 17328 B stereo buffers.
- [x] В текущем кооперативном audio три блока по 10 ms занимают 2928 B.
  Stream poll 1 ms, тон потоковый, speech сохраняет кадр 160 PCM на PSP.
  Data+BSS 10080 B; будущие RX ring/snapshot исходных размеров помещаются
  в SRAM1 с остатком 2208 B. SRAM0 имеет ещё 13276 B; стеки не уменьшены.
  Сборка/QEMU прошли; общий аппаратный результат подтверждён владельцем выше.
- [x] Разделены producer и consumer Pipeline: RX публикует только девять
  AMBE channel frames; FEC/reset/decode выполняются в foreground по одному
  кадру. Короткие PRIMASK-секции защищают очередь. Generation инвалидирует
  PCM при privacy/reset/gap/timeout/overflow; ошибка старого FEC не стирает
  новый вызов. Pipeline 4272 B, на 856 B меньше прежнего.
- [x] QEMU: оба полных IQ fixtures дают прежний PCM; queue wrap/overflow,
  invalid FEC, смена поколения до/после decode, PRIMASK 0/1 и 12 настоящих
  PendSV с app PSP проходят. Это детерминированные границы вызова декодера,
  не замер задержек. Владелец подтвердил версию очереди: «Работает, продолжай»;
  отдельные аппаратные сценарии не перечислены.
- [x] Снят глобальный PRIMASK на время DSP/PSP: resident IRQ1 очищает TXEV,
  SysTick обслуживает пробуждения. Перед park IRQ снова masked. QEMU проверяет
  реальные IRQ и Stop во время audio; владелец подтвердил: «Работает, продолжай».
- [x] RX DMA channel 0 и IRQ2: resident LLI, borrowed ring 16384 B, snapshot
  4096 B, очередь максимум трёх завершённых блоков, missed, ошибка неоднозначного
  service gap >= ~2,5 ms. Stop сохраняет память до quiescence. QEMU IRQ2,
  copy-race, backlog/error/timeout/restart и изоляция channel 2 проходят.
  DMA сервис пока не вызывается self-test; SGPIO/RF не настроены, физический RX
  и приоритетная доставка IQ в Pipeline ещё не реализованы.
- [x] Владелец подтвердил сборку RX DMA: «Работает, продолжай». RX физически
  self-test не запускал; подтверждён только прежний пользовательский сценарий.
- [x] SGPIO pre-r6 связан с DMA Start/Stop: IDIVC/CCU/reset, pinmux 0..11,
  slices A/H и RX-only direction; остановка requests до DMA halt. QEMU
  проверяет failures, ordering, stuck ownership/restart. Self-test новый путь
  не вызывает. Владелец подтвердил SGPIO-сборку без физического RX.
- [x] M0 sample-clock service для pre-r6: MS0 4,9152 MHz, CLK0 /2, CLK1
  inverted/CLK2 normal от группы MS0. PLLA/CLK7 проверяются без записи;
  readback/ошибки/cleanup после park, 21 host-тест и QEMU проходят.
  API уже доступен, но self-test clocks не включает.
- [x] Уточнён текущий boot route: reset после DFU + HackRF firmware.
  В локальном HackRF USB startup есть SRAM load+verify CPLD. Конкретный образ
  владельца/содержимое CPLD пока не проверены; авто-JTAG-записи PortaOS нет.
- [x] Владелец подтвердил предыдущую clock-сборку: «Работает, продолжай».
  Self-test clocks/RX не включает; физические частоты этим не подтверждены.
- [x] Добавлена M0 RF-инфраструктура pre-r6: мягкое включение VAA через MCPWM,
  IF clocks CLK4/5 40 MHz, SSP1 для MAX2837/MAX5864, RX-only команда ADC,
  отключение усилителей/TX и cleanup после park. Context 48 B: `rf_bus_prepare`.
  Пока не вызывается DMR self-test; настройки RF частоты/усиления ещё нет.
- [x] Сборка и точечный host test sample_clock прошли. Полный QEMU/host набор
  повторно не запускался. По указанию владельца аппаратные проверки — только
  для существенных изменений; отдельная загрузка этой промежуточной службы не нужна.
- [x] MAX2837: init с readback стабильных регистров, standby/shutdown,
  расчёт LO 2,3–2,7 GHz, LNA 0–40 dB / шаг 8, VGA 0–62 dB / шаг 2,
  LPF RX 1,75 MHz. Ошибка обмена снимает готовность и выключает MAX2837.
  Init подключён к rf_bus_prepare; configure — внутренняя функция для будущей
  полной RF-службы, пока без вызывающего кода и удаляется linker GC.
- [x] ARM-сборка и один целевой host test MAX2837 прошли: PLL, границы,
  усиления, порядок commit, отказ каждого I/O и несовпадение readback.
  Полный QEMU/host набор не повторяли; аппаратной проверки MAX2837 ещё нет.
- [x] RFFC5072: three-wire GPIO, reset, defaults/readback, PLL bank 2,
  disable→tune→enable, GPO1 в обоих банках задаёт ANT_BIAS off.
  Ошибка I/O/readback удерживает reset. Stop удерживает reset до отключения VAA.
- [x] Связана RX-настройка 100–1000 MHz: аналоговый центр RF−614400 Hz,
  low-band LO1/LO2 по Mayhem, MAX2837 gain/LPF, RX routing и Q_INVERT=1.
  Context 48 B теперь содержит rf_prepare(frequency, lna, vga), ABI 2 прежний.
  MAX2837 configure теперь вызывается и присутствует в firmware.
- [x] Сборка и один целевой host test RFFC5072 прошли: диапазоны/делители/PLL,
  порядок enable, GPO1, readback mismatch и отказ каждого обмена.
  Это модель регистров, не проверка электрического GPIO/SPI или PLL lock.
- [x] Аудит CPLD выявил пропущенный HOST_SYNC_EN: M4 теперь переводит
  P4_8/GPIO5[12] в input/pull-down по pre-r6 board.cpp до запуска capture.
  Иначе унаследованный высокий уровень мог оставить CPLD в ожидании sync.
- [x] Целевая SGPIO/DMA QEMU-проверка дополнена inherited GPIO состоянием,
  сохранностью соседних DIR и Q_INVERT; проходит вместе со сборкой.
  Это программная модель, физический capture по-прежнему не подтверждён.
- [x] Локальные Mayhem и обычный HackRF USB используют sgpio_if/default.xsvf;
  версия/файл фактической DFU firmware владельца ещё уточняются.
- [x] Получен hackrf_info перед PortaOS: HackRF One, Board ID 2,
  firmware c95f6035, API 1.13, Part ID 0xa000cb3c 0x006a476b.
  Локальный HackRF submodule b80cddb56bbfd01c9a951dc5000826b53f463767;
  c95f6035 в его доступной истории не найден. Вывод идентифицирует USB firmware,
  но не подтверждает hardware revision pre-r6 или содержимое CPLD SRAM.
- [x] Владелец уточнил источник DFU: соседний portapack-mayhem.strijar/hackrf.
  В build и build-gcc921 найдены одинаковые hackrf_usb.dfu со строкой c95f6035.
  Generated CPLD data побайтно совпадает с текущим sgpio_if/default.xsvf;
  в ELF подтверждены SRAM load+verify и halt при ошибке. Неопределённость
  происхождения firmware снята для этого boot route; live IQ ещё не проверен.
- [x] Добавлен RX-only PendSV consumer: DMA IRQ учитывает блоки/ошибки и
  будит PendSV; обработчик может прервать foreground-вокодер, DMA — обработчик.
  DspContext 40→44 B, новый rx_set_worker; M0 Context 48 B / ABI 2 прежние.
- [x] Stop снимает callback/cookie и pending PendSV до DMA halt; неудачный halt
  сохраняет ring ownership. Park проверяет отсутствие worker/pending exception.
  Регистрация и RX Start/Stop из ISR запрещены; callback не вызывает вокодер/GUI.
- [x] Целевая RX QEMU-проверка: настоящий PendSV/IRQ2, запрет reentry,
  nested DMA, сохранение s0, отмена pending callback, failed Start и stuck Stop.
  ARM-сборка/vector/import проверки прошли; полный oracle/host набор не повторяли.
- [x] Добавлена M4 live_rx связка: PendSV берёт до трёх IQ snapshot за проход,
  подаёт их в общий Pipeline; foreground декодирует AMBE и выдаёт 24 kHz stereo.
  IQ gap сбрасывает frontend/PHY/epoch, смена epoch требует audio flush/restart.
  Stop снимает worker и останавливает RX до сброса Pipeline; stuck stop — ошибка.
- [x] Выделены ring 16384 B + snapshot 4096 B, без второго Pipeline. DSP BSS
  30400 B, data 520 B; остаётся 1848 B SRAM1. DSP code 85720 B.
- [x] M4 oracle прошёл: записанный IQ через новую связку даёт эталонный stereo
  PCM hash c6ccc60d; gap/flush, RX error, failed Start, Stop/cancel/stuck Stop,
  прежний speech/self-test и IRQ проверки проходят. Физический RX не проверен.
- [x] Подключены M0 GUI частоты/Test/RX/Stop и mode=1 через IPC; launcher
  включает MAX2837 RX и MAX5864 ADC после rf_prepare, до Start M4.
  Переключение режима: mute → Stop/park → RF off → подготовка нового режима.
  Exit сохраняет обязательный Stop/park до освобождения памяти приложения.
  Context M0 52 B, DspContext M4 48 B, ABI 2/container v2; обновлять firmware/apps вместе.
- [x] Host GUI: первый flush, Test→RX→Stop→RX→Test, выбранная частота,
  ошибка RF/readback, отказ Start, ошибка DSP и отсутствие кодека.
  Полный DSP oracle проходит, включая live IQ→PCM c6ccc60d и flush/stop.
- [x] Владелец сообщил `RF prepare: -1` при первом live RX. Этот код объединял
  owned/DMA/GPIO и включённые SSP1 clocks; успешного RX это не подтверждает.
  Убрано ошибочное требование выключенных SSP1/MCPWM clocks: SSP1 reset и
  отключение engine/IRQ/DMA теперь предшествуют VAA; MCPWM reset остаётся
  до pinmux PWM. RUN clocks не считаются признаком владения периферией.
  Ошибки разделены: -1 owned, -10 RX/audio DMA active, -11 VAA GPIO direction.
  Сборка/векторы/imports проходят; повторный RX на железе ещё не проверен.
- [x] После исправления clocks владелец получил `RF prepare: -6`: отказ
  теперь на MAX2837 initialize. В локальном HackRF регистр 1 исключён из
  readback self-test; в PortaOS он ошибочно сравнивался при init и LNA tuning.
  Убрано только это сравнение, остальные проверки сохранены. Init возвращает
  -(100+reg) для write, -(200+reg) для read, -(300+reg) для mismatch, -400 mode.
  Сборка и целевой MAX2837 host-тест проходят; причина конкретного прежнего
  -6 без номера регистра неизвестна. Повторный аппаратный RX ещё предстоит.
- [x] Владелец получил `RX stopped: -46`: RF prepare прошёл, отказ в SGPIO
  Start (-6). Старый общий код не различал source/clock/reset/readback.
  Убрано ошибочное отклонение включённого BASE_PERIPH с другим источником;
  переход на IDIVC выполняется только после проверки idle capture/DMA.
  Source/clock ACK/reset/start readback разделены на RX stopped -47/-48/-49/-50.
  Целевой QEMU RX-тест с inherited PLL1 base и сборка проходят; физический IQ
  пока не подтверждён, следующий шаг — повторный RX на устройстве.
- [x] Владелец: RX стартовал, IQ blocks/Lost остаются 0; RX LED мигает,
  Stop зависает. В текущем коде мигание RX — fatal-индикация, не RX activity.
  Живой IQ не подтверждён; причину остановки M4 ещё не установили.
- [x] Добавлен M4 fatal snapshot в существующий mailbox/status: CFSR/PC/LR/EXC
  при exception либо resident halt/DMA/IRQ state при отказе park. GUI показывает
  `M4 fatal: reset required` и C/P/L/X, сохраняет app RAM и не запускает Stop/Exit
  при уже опубликованном fatal. Это диагностика, не исправление live RX.
  Сборка, целевой GUI-тест и QEMU проверки сохранения frame прошли.
- [ ] Получить C/P/L/X с устройства, найти причину по ELF и исправить её.
- [x] Получен snapshot владельца: C=e031, P=1, L=61001, X=2 (формат
  предыдущей сборки). M4 отказал park: RX DMA ch0 ENABLE/HALT/ACTIVE остались
  выставлены, IRQ2 уже отключён. Это resident halt, не CPU exception.
  Найдена ошибка RX Stop: timeout HALT возвращал -5 до очистки ENABLE.
- [x] После ограниченного drain Stop теперь очищает ENABLE даже при timeout,
  затем отдельно ждёт ACTIVE/ENABLE/ENBLDCHNS=0; память освобождается только
  после подтверждённой остановки. Полностью stuck DMA по-прежнему запрещает park.
  QEMU проверяет оба случая, GUI — показ сохранённых RX DMA регистров.
- [ ] Повторить RX: получить результат остановки и DMA control/destination/LLI/config.
  Причина отсутствия IQ пока не определена; успех исправления на железе не подтверждён.
- [x] Следующий snapshot: C=e031, P=8a4803ff, L=61001, X=100826e4.
  Осталось 1023 из 1024 слов, destination=ring+4; это движение DMA counters,
  но не подтверждение валидных IQ. Abort ENABLE не устранил stuck ACTIVE.
- [x] Start/Stop согласованы с Mayhem BasebandThread: slices включаются при
  HOST_DISABLE до arming DMA; при Stop сначала DMA quiesce, затем SGPIO pause.
  При неуспешном DMA Stop capture/clocks остаются доступны, ownership сохраняется.
  Целевой QEMU порядок/timeout/restart тест и сборка проходят. Аппаратная причина
  зависания после первого слова ещё не доказана; результат повторения ниже.
- [x] После перестановки Start/Stop владелец снова получил тот же snapshot
  e031/8a4803ff/61001/100826e4: аппаратное зависание осталось.
- [x] По указанию владельца подключён его submodule HackRF b80cddb5 с
  libopencm3 cfc2f345. M4 теперь компилирует неизменённые sgpio.c/gpio_lpc.c:
  single-slice RX, внутренний SGPIO14 DMA request, stream enable/disable.
  Pinmux/clock/reset, DMA ring и lifetime остаются PortaOS; Q_INVERT от M0 сохраняется.
  Профиль платы фиксирован pre-r6, это не автоматическое обнаружение модели.
  Сборка и целевой QEMU Start/Stop/ошибки проходят с настоящим upstream sgpio.c
  и моделью MMIO/GPIO. Результат аппаратной проверки приведён ниже.
- [x] Владелец проверил upstream SGPIO: прежний e031/8a4803ff/61001/100826e4
  повторился. Замена SGPIO сама по себе зависание не устранила.
- [x] Подготовлена диагностическая сборка: источник RX DMA переведён с AHB
  master 0 на периферийный master 1 (CONTROL.S=1); остальные параметры прежние.
  Это проверка альтернативного пути доступа по UM10503, не установленная причина.
  Сборка и целевой QEMU RX проходят; модель не воспроизводит физическую AHB-шину.
- [x] Source master 1 дал RX stopped -42: C=8b480400, P=100826e0,
  L=2000e158, X=41000. Это DMA error без продвижения счётчика; ACTIVE/E сняты.
  По Figure 12 UM10503 master 1 не подключён к мосту SGPIO. Прежняя трактовка
  общего описания master 1 была неверной; source возвращён на master 0.
- [x] Добавлена временная диагностика перед RX: конечные RAM→RAM и SGPIO→RAM
  DMA-передачи по четыре слова без внешних запросов и LLI, таймаут по 1 ms.
  Ошибки этапов: -51/-52 в GUI. Проверка RAM включает сравнение данных;
  успешные пробы восстанавливают затронутые слова. При сбое ownership сохраняется
  до успешного Stop; SGPIO не выключается поверх зависшей транзакции.
  Сборка и целевой QEMU с отказами обеих проб/stuck/restart прошли.
- [x] После DMA bus probes владелец снова сообщил fatal
  e031/8a4803ff/61001/100826e4. Для последней сборки это означает, что обе M2M
  пробы прошли и отказ возник уже на живом P2M RX. Это не подтверждает наличие
  тактов/захвата от CPLD: пробы читали регистры при отключённом потоке.
- [x] Перед DMA добавлена конечная проверка SGPIO capture: при разрешённом
  RX-потоке дважды ожидаются свежие exchange events срезов A/H, до 1 ms за проход.
  Данные отбрасываются, затем counters/data сбрасываются штатным HackRF configure.
  При отсутствии событий DMA не запускается: -53 в GUI и SGPIO snapshot C/P/L/X.
  QEMU проверяет stale status, отсутствие тактов/событий H, восстановление;
  host GUI — показ -53/снимка и Exit. Сборка прошла; аппаратный результат ожидается.
- [x] Capture probe на устройстве дал RX stopped -53:
  C=8, P=8, L=7f, X=1f03. События только у среза D, A/H не сдвинулись;
  DMA не запускался. Низкий уровень SGPIO8/9 — мгновенный отсчёт, не частотомер.
- [x] Найден пропуск MS_FANOUT_EN: boot записывает Si5351 reg187=0,
  а RF CLK1/2 используют MS0 group. HackRF/Mayhem отдельно включают fanout.
  sample_clock::prepare теперь включает reg187 bit4 с readback до разрешения
  выходов, сохраняя остальные биты. PLL/CLK7 и DMA не менялись.
  Целевой sample_clock тест падал до правки и проходит после неё; сборка прошла.
- [x] После MS fanout владелец подтвердил: зависания нет, экран остаётся
  RX Hz, оба счётчика равны нулю; Stop останавливает RX, затем Exit работает.
  Это подтверждение управляемой остановки, не наличия IQ/DMR-речи.
- [x] Убрана зависимость публикации RX counters от foreground audio service:
  receive публикует обработанные блоки и потери сам, включая отброшенный snapshot.
  GUI показывает первый блок и изменение Lost без порога 120 блоков;
  следующие IQ обновления остаются с порогом 120. Причина нулей на железе
  пока не установлена: эта правка делает работу producer видимой независимо от audio.
  QEMU live RX/recorded IQ и host GUI (первый блок, только потери) проходят.
- [x] Владелец подтвердил: IQ blocks и Lost растут примерно одинаково.
  Producer получает/обрабатывает блоки, но непрерывности IQ нет; DMR-речь не подтверждена.
- [x] Кандидат на уменьшение отставания: только frontend.cpp собирается с -O3
  вместо -Os. Алгоритм/коэффициенты/частота/буферы/учёт потерь не менялись.
  Oracle собирает этот файл с тем же флагом; scalar/M4/Mayhem bit-exact и
  recorded IQ→PCM c6ccc60d проходят. DSP code 87648 B (+1920), data/BSS прежние.
  Причина потерь и аппаратный выигрыш пока не доказаны; QEMU не измеряет LPC4320.
- [x] После -O3 владелец сообщил: Lost растёт медленнее IQ blocks,
  но потери всё ещё велики. Выигрыш замечен на устройстве; устойчивый RX не достигнут.
- [x] Добавлены RX metrics в существующий mailbox/status: максимум времени
  worker на обработанный блок, максимум копирования, backlog drops и unsafe copies.
  GUI показывает B/C и us RX/Copy. TIMER0 — 200 MHz; новый блок каждые ~833 us.
  Worker metric — максимум средних за callback (1–3 блока), включая IRQ/copy;
  это не изолированное время FIR. Метрики очищаются при Start, память ring прежняя.
  QEMU проверяет разделение потерь/время/reset; host GUI — четыре строки в 68 px.
- [x] Владелец измерил B примерно вдвое больше C, RX/Copy 2103/585 us.
  RX — максимум среднего на блок за callback, включает copy и IRQ; максимумы
  RX и Copy не обязательно относятся к одному callback. Поток ещё теряет IQ.
- [x] Snapshot 4096 B копируется 16-байтным LDM/STM циклом из резидентной ETB RAM
  вместо пословного цикла из Flash. Startup переносит отдельную .rx_copy;
  код не пересекается с DSP payload/временной .ramfunc. IRQ и проверки целостности
  сохранены, размеры буферов прежние. Сборка/ELF audit и QEMU RX проходят.
- [x] После resident copy владелец сообщил B/C примерно поровну, RX/Copy
  1193/89 us (ранее 2103/585). Времена уменьшились, потери остаются;
  отдельного результата Stop в этом сообщении нет.
- [x] По запросу владельца выполнена сверка полного рабочего пути с Mayhem:
  DMA ring/snapshot соответствуют его схеме; frontend только численно совпадает,
  но не переносит быстрые SIMD-циклы. В проверенном до переноса бинарнике оставались 320 memmove
  на 2048 IQ (23424 B сдвигов истории). PHY алгоритмы те же, сборка -Os вместо
  Mayhem -O2; различаются settling/reset и служебный путь из Flash.
  Подробности и границы доказанного — BRINGUP.md#dmr-mayhem-rx-audit.
- [x] Перенесены три используемых FIR kernel Mayhem: packed SIMD shift+MAC
  первых /8 ступеней и mirrored ring /2 channel. API 128→1 и reset сохранены;
  в скомпилированном process нет вызовов memmove/memcpy. Frontend 420 B (+68),
  общий BSS 30464 B (+64 с выравниванием), DSP code 86608 B (−1040).
  Сборка/linker/imports, host/M4/исходный Mayhem bit-exact и IQ→PCM c6ccc60d
  проходят. Статический stack frame process 224 B; полный MSP watermark не измерен.
  PHY flags, settling и планировщик не менялись.
- [x] После FIR переноса владелец получил сразу RX stopped -55, счётчики
  на экране нулевые. Код означает audio_stream -5 (underrun/пропуск DMA slot),
  не ошибку запуска RX/FIR. Причина underrun пока не установлена.
- [x] GUI при -55 теперь показывает Audio underrun и финальные IQ/Lost/B/C/
  RX/Copy из завершённого DSP status. Раньше первый завершённый snapshot
  заменял статус ошибкой без отображения итоговых метрик. Host regression
  проверяет ошибку до первого running RX status; сборка/imports проходят.
- [x] Владелец сообщил финальные IQ 178 (написано «irq»), Lost 0, B/C 0/0,
  RX/Copy 875/77 us при -55. До аудиоошибки обработаны IQ без учтённых потерь;
  непрерывная работа и DMR-речь не подтверждены. Причина -55 ещё не доказана.
- [x] Проверки Stop перенесены из внутреннего FIR/PCM цикла на границы блоков:
  один resident call на RX block вместо проверки каждого из 16 FIR outputs;
  один на вход audio fill вместо 80, дополнительный перед новым codec frame.
  Как в Mayhem RX loop, Stop может завершить текущий IQ block, но не следующий.
  IRQ остаются разрешены; audio service проверяет Stop до публикации буфера.
  Сборка и IQ→PCM oracle проходят; добавлены проверки Stop во время copy
  и отмены audio fill без записи. DSP code 86632 B, data/BSS прежние.
- [x] После переноса Stop checks владелец получил IQ 29, RX/Copy 812/77,
  B/C 0/0 и снова -55. Уменьшение времени RX не устранило audio failure.
- [x] Audio -5 теперь сохраняет конкретную ветвь отказа и позицию DMA до cleanup;
  успешный RX Stop больше не затирает этот снимок. GUI различает Audio guard,
  poll late, fill late и chain end, сохраняя финальные счётчики. Модель проверяет
  все четыре причины, сохранение snapshot при RX Stop; host GUI проходит.
- [x] Владелец получил Audio fill late, IQ 83, B/C 0/0, RX/Copy 809/74.
  Локализовано: DMA меняет slot во время foreground fill/service. Точная
  длительность fill не измерена; снятие проверки без исправления LLI небезопасно.
- [x] По просьбе владельца убран автоматический self-test при открытии DMR.
  Начальное действие None, экран Ready: press RX; DSP/RF не запускаются до
  кнопки. Test остаётся только ручным. Host GUI проверяет idle-open без Start/RF.
- [ ] Продолжить исправление live audio по Mayhem: IRQ подаёт готовый PCM/нули,
  decoder остаётся вне IRQ; обеспечить flush/Stop/ownership. Реализация ещё
  не изменена, Audio fill late этой GUI-правкой не исправляется.
- [ ] Первая аппаратная проверка: boot через проверенную DFU/USB firmware,
  RX IQ blocks растёт, Lost не растёт, Stop/повторный RX/Exit проходят.
  Затем приём известного открытого DMR-сигнала. Физический RX пока не подтверждён.
- [x] RX producer вытесняет вокодер через PendSV; DMA IRQ выше по приоритету.
  Audio использует три блока по 10 ms с guarded finite chain; Mayhem 32-word
  IRQ buffers не переносились. Реальный временной запас требует проверки.
- [x] Реализованы pre-r6 RX-службы питания/clocks, tuning/gain/LPF,
  Fs/4/IQ inversion; CPLD prerequisite установлен для DFU→USB→reset.
- [x] Подключены SGPIO/GPDMA, snapshot/backlog и проверка перезаписи источника
  до/после копирования. Порванный блок не передаётся в DSP.
- [x] Приоритетный RX consumer без ChibiOS, профиль 200 MHz.
- [ ] Получить live DMR sync/CC, затем открытый voice stream и непрерывный звук.
  Одновременно вывести короткие счётчики потерь IQ/audio underrun, чтобы
  отличить слабый RF от пропуска обслуживания. Не строить отдельную систему профилирования.

Результат: реальная речь с RF-входа. Наличие только sync или только текста CC
не считается завершением DMR Voice.

### 5. Полноценный небольшой экран и устойчивый выход

- [ ] Частота, RF amp/LNA/VGA, громкость, Searching/Voice/Data, CC/SRC/DST,
  Group/Private и Exit; общая brass-тема. Без сохранения настроек на SD в первой версии.
- [ ] Retune через IPC quiesce/ACK очищает DSP/очереди и mute; статусы передаются
  с M4 в M0 GUI безопасным snapshot. Обновлять только изменившиеся поля, без waterfall/full framebuffer.
- [ ] Проверить речь во время ввода/перерисовки и при возврате после отсутствия
  сигнала. Lacon выполняется исключительно на M0; обработка RX и decoder — на M4.
  Не вызывать GUI из DSP/IRQ; любые изменения Lacon должны быть универсальными.
- [ ] Остановить все аппаратные ресурсы до выгрузки app. Проверить повторный
  запуск DMR и запуск hello после DMR; ошибки старта не оставляют занятую DMA/IRQ.

### 6. Приёмка

- [ ] Владелец подтверждает разборчивую открытую DMR-речь на целевом H4M/pre-r6,
  корректные CC/SRC/DST на известном сигнале, retune/volume/Exit и повторный вход.
- [ ] В известном устойчивом RX-сценарии GUI не вызывает необъяснённых потерь IQ
  или систематических audio underrun. Ошибки при слабом сигнале не выдавать
  за успешное декодирование.
- [ ] Один итоговый отчёт двух ELF/MAP плюс нужная проверка стеков именно DMR;
  резервы менять только если требуется реальному приложению. Не продолжать
  измерения hello и не оптимизировать память заранее.
- [ ] Обновить команды сборки/загрузки и таблицу банков по готовой реализации.
  Аппаратный успех отмечать только по подтверждению владельца.

## Происхождение и ограничения переноса

DMR wrappers/PHY/FEC/vocoder в изученном дереве содержат notices
Copyright (C) 2026 Belousov Oleg aka R1CBU, GPL-2.0-or-later; общие части Mayhem
содержат notices Jared Boone/ShareBrained, Furrtek и других авторов.
Linker содержит Apache-2.0 notices ChibiOS/Jared Boone. При переносе каждого
файла сохранить его notices и записать commit/path в licenses/документации.
Наличие заголовка в ASM не заменяет фиксацию происхождения включённых таблиц.
Общую лицензию PortaOS этим документом не выбирать. Фактически перенесённые
файлы и изменения — [SOURCES.md](apps/dmr_voice/SOURCES.md).

Известные неопределённости: размер полного RF/PHY/audio тракта и скорость DMR в
PortaOS, конкретный кодек H4M, требуемое состояние HackRF CPLD, GPDMA-доступ
к выбранным буферам, реальные размеры M0-кода/данных и контексты обслуживания
RX/вокодера на M4. Разделение M0 GUI / M4 DSP и 200 MHz уже выбраны владельцем;
неопределённость касается реализации, а не возврата к однопроцессорному варианту.

## Локальные reference

Пути ниже относятся к исследованному локальному commit, не к произвольной
последней версии upstream.

- [DMR UI](../portapack-mayhem.strijar/firmware/application/external/dmr_voice/ui_dmr_voice.cpp),
  [UI fields](../portapack-mayhem.strijar/firmware/application/external/dmr_voice/ui_dmr_voice.hpp),
  [processor](../portapack-mayhem.strijar/firmware/baseband/proc_dmr_voice.cpp).
- [Build list](../portapack-mayhem.strijar/firmware/baseband/CMakeLists.txt),
  [linker](../portapack-mayhem.strijar/firmware/baseband/vocoder/dmr_voice.ld),
  [extended layout](../portapack-mayhem.strijar/firmware/common/external_app_layout.hpp),
  [shared scratch](../portapack-mayhem.strijar/firmware/common/portapack_shared_memory.hpp).
- [RX thread](../portapack-mayhem.strijar/firmware/baseband/dmr/rx_thread.cpp),
  [DMA backlog](../portapack-mayhem.strijar/firmware/baseband/rx_dma_backlog.hpp),
  [baseband DMA](../portapack-mayhem.strijar/firmware/baseband/baseband_dma.cpp),
  [SGPIO](../portapack-mayhem.strijar/firmware/common/baseband_sgpio.cpp),
  [DMA channels/mux](../portapack-mayhem.strijar/firmware/common/portapack_dma.hpp).
- [FIR/decimation](../portapack-mayhem.strijar/firmware/baseband/dsp_decimate.cpp),
  [PHY](../portapack-mayhem.strijar/firmware/baseband/dmr/src/phy/rx.c),
  [discriminator](../portapack-mayhem.strijar/firmware/baseband/dmr/src/phy/discriminator.c),
  [matched filter](../portapack-mayhem.strijar/firmware/baseband/dmr/src/phy/matched_filter.c),
  [LC](../portapack-mayhem.strijar/firmware/baseband/dmr/call_info.cpp),
  [AMBE FEC](../portapack-mayhem.strijar/firmware/baseband/dmr/ambe_fec.c).
- [Decoder](../portapack-mayhem.strijar/firmware/baseband/vocoder/decoder.cpp),
  [RX ASM](../portapack-mayhem.strijar/firmware/baseband/vocoder/vocoder_rx.S),
  [common ASM](../portapack-mayhem.strijar/firmware/baseband/vocoder/vocoder_common.S),
  [voice output](../portapack-mayhem.strijar/firmware/baseband/dmr/voice_output.cpp),
  [PCM](../portapack-mayhem.strijar/firmware/baseband/dmr/voice_pcm.hpp).
- [Radio](../portapack-mayhem.strijar/firmware/application/radio.cpp),
  [ReceiverModel](../portapack-mayhem.strijar/firmware/application/receiver_model.cpp),
  [RF path](../portapack-mayhem.strijar/firmware/application/rf_path.cpp),
  [clock manager](../portapack-mayhem.strijar/firmware/application/clock_manager.cpp),
  [boot/clocks/CPLD/audio detection](../portapack-mayhem.strijar/firmware/application/portapack.cpp),
  [CPLD SRAM load](../portapack-mayhem.strijar/firmware/common/cpld_update.cpp).
- [Board pin setup](../portapack-mayhem.strijar/firmware/chibios-portapack/boards/PORTAPACK_APPLICATION/board.cpp),
  [GPIO mapping](../portapack-mayhem.strijar/firmware/common/gpio.hpp),
  [audio](../portapack-mayhem.strijar/firmware/application/audio.cpp),
  [WM8731](../portapack-mayhem.strijar/firmware/common/wm8731.cpp),
  [AK4951](../portapack-mayhem.strijar/firmware/common/ak4951.cpp).
- [M0 startup/remap reference](../portapack-mayhem.strijar/firmware/chibios-portapack/boards/PORTAPACK_APPLICATION/board.cpp),
  [M0 linker](../portapack-mayhem.strijar/firmware/chibios-portapack/os/ports/GCC/ARMCMx/LPC43xx_M0/ld/LPC43xx_M0.ld),
  [core control](../portapack-mayhem.strijar/firmware/application/core_control.cpp),
  [CREG events/CGU](../portapack-mayhem.strijar/firmware/common/lpc43xx_cpp.hpp),
  [core/peripheral reference clocks](../portapack-mayhem.strijar/firmware/common/hackrf_hal.hpp).
- PortaOS: [ABI](system/app_abi.hpp), [loader](storage/app_load.cpp),
  [validator](storage/app_image.cpp), [linker](platform/lpc4320/xip.ld),
  [clocks](platform/lpc4320/platform.cpp), [IRQ guard](platform/lpc4320/interrupts.hpp),
  [GUI pump](system/sd_browser.cpp), [LCD/control latch](boards/h4m/lcd.cpp).
- Lacon: [synchronous refresh](lacon/src/display/display.cpp),
  [output contract](lacon/src/display/display_output.hpp).

## Статус этой итерации

Первый `build/apps/dmr_voice.app` готов для проверки на устройстве: M0 Lacon
экран/Exit, M4 настоящий decoder/FEC, 6 channel frames → 960 PCM samples,
FNV `77fd6bad`. Без RF и аудио. ABI 2, контейнер v2; нужно обновить и прошивку,
и hello.app/DMR app. На предыдущей прошивке эти apps не запускаются.

BIN 131040 B, ELF M0/M4 186888/12100 B, hello.app 1524 B,
dmr_voice.app 65192 B. M4 payload: code/rodata 64136 B, BSS 2048 B, PSP 8192 B;
M0 app code 944 B, PSP 8192 B; GUI объекты используют общий M0 heap.
19 host-тестов проходят; QEMU сравнивает PCM с исходным Mayhem и проверяет
повторный вызов payload через M4 PSP bridge. LED stage-пробы штатного boot
удалены, индикация фатальных ошибок сохранена для работы без отладчика.
Lacon и Mayhem не изменены. Команды, банки и файлы — [BRINGUP.md](BRINGUP.md#dmr-voice-первый-m4-payload).

Следующий минимальный шаг: на устройстве открыть DMR → `M4 AMBE: PCM OK`,
Exit → `APP returned 42`, повторный DMR, затем hello → `M4 link OK`.
Этот аппаратный результат пока **не подтверждён**. После него — этап 2,
определение кодека и I2S output; для проверки разборчивой речи нужен более
длинный непрерывный подтверждённый речевой набор.


### Уточнение после аппаратной проверки

Владелец подтвердил ожидаемый результат DMR, Exit/restart и hello, но сообщил
15 секунд до окна DMR. По его запросу текущая сборка использует
`PORTAOS_APP_VERIFY=OFF`: один проход без CRC payload/readback RAM; metadata,
карта и build-id проверяются. Также устранено повторное чтение одного сектора
FAT при запросах по 128 B. 19 host-тестов проходят для полной и быстрой загрузки.
Время новой сборки на устройстве ещё не подтверждено.


Владелец подтвердил загрузку за 2 секунды, но заметил медленную отрисовку DMR.
По его следующему запросу Start M4 перенесён после первой синхронной отрисовки
окна; callback/cookie принадлежат загрузчику, Stop/park остаётся его обязанностью.
После decode M4 ждёт WFE/SEV вместо непрерывного опроса resident Flash.
Host-тест проверяет порядок refresh → Start и отсутствие Start при ошибке flush.
Первый показ/Exit с новым ожиданием на железе пока не проверены.


### Исправление Exit после WFE

Владелец сообщил: загрузка по-прежнему 2 секунды, Exit зависает с семью
RX-вспышками. WFE заменён на WFI по действующему resident-контракту IRQ1
(enabled, PRIMASK=1). Start latch/pending очищается до ACK запуска.
QEMU проходит pending-IRQ Stop/reset/повторный вход, но не воспроизводит
аппаратный сбой WFE; исправление на устройстве пока не подтверждено.


### Аппаратное подтверждение WFI

Владелец подтвердил: всё работает, Exit и повторный запуск проходят,
зависаний нет. Проверка первого decoder/FEC payload на устройстве завершена
в этом объёме. Следующий минимальный шаг — этап 2: определить аудиокодек H4M
и подключить I2S output; RF пока не подключать.


### Текущая проверка аудио

Обновить firmware и оба apps, открыть DMR. Ожидается WM8731 или AK4951 / 24 kHz,
короткий тон 1 кГц, затем тихий AMBE-фрагмент; `M4 AMBE: PCM OK` и
`Playback complete`. Громкость 0 — mute, Replay повторяет тест. Проверить Exit
и повторный вход. Это аппаратная проверка аудиотракта, не приём RF/разборчивой речи.
20 host-тестов и QEMU проходят, фактического подтверждения звука пока нет.
Размеры и команды — последняя секция BRINGUP.md.


## 2026-12-02 — диагностический RX без аудио

По указанию владельца после аппаратной ошибки -55 live RX временно переведён
в режим IQ → frontend → PHY → signalling. Вокодер, AMBE-очередь и audio DMA
в этом режиме не используются; PHY исполняется в foreground M4, без PendSV
producer. DMA ch0 и безопасное копирование snapshot сохранены. Test сохраняет
самостоятельный речевой self-test. RX держит codec muted, включая перемещение
ползунка громкости.

GUI: IQ — обработанные блоки по 2048 IQ; L — потери; Sync V/D — обнаруженные
voice/data sync в завершённых burst; B — все PHY burst, включая tracked без sync;
P — относительная TDMA-фаза (не гарантированный сетевой TS); CC — известный
Color Code; source > destination показываются только при валидном LC.
Счётчики накопительные до следующего Start, переживают reset при пропуске IQ.
Текущие CC/ID/phase при reset очищаются. При ошибке сохраняются конечные счётчики.
Наличие IQ без Sync V/D не доказывает приём DMR. D sync не означает успешный LC.
Старый показатель времени PendSV RX в этом режиме не измеряется и не выводится.
Диагностика IPC информационная, не атомарный снимок всех полей.

Проверено программно: сборка images, linker ASSERT и штатные проверки отдельных
ISA/банков/стеков; сборка .app и привязка к build ID; host test_dmr_gui; Cortex-M4
QEMU oracle на существующих fixtures — recorded IQ → DMR sync/accepted burst,
отсутствие вызовов audio, gap/error/cancel/stop; прежние PCM/self-test проверки
также прошли. Системный QEMU не поддерживает mps2-an386, использован имеющийся
/tmp/portaos-qemu/build/qemu-system-arm. Независимые fixture/RX DMA проверки не
повторялись (--skip-fixtures). Аппаратного подтверждения нового RX пока нет.

Сборка:
```
cmake --build build --target images -j 4
python3 apps/dmr_voice/build.py
```

Загрузка владельцем: из работающей USB-прошивки HackRF выполнить
`hackrf_spiflash -w build/portaos.bin`, затем перезапустить устройство.
Это XIP SPI Flash image, не RAM DFU image. На SD вручную заменить
`dmr_voice.app` файлом `build/apps/dmr_voice.app`; firmware и .app обязательно
из этой одной сборки. Запись Flash/CPLD/SD агентом не выполнялась.

Размеры файлов: portaos.elf 200612 B, portaos_m4.elf 27028 B,
portaos.bin 138472 B, dmr.elf 43044 B, dsp.elf 114060 B, dmr_voice.app 91040 B.
Размещение секций (байты):

| Банк/образ | Секции |
|---|---|
| Flash M4 0x14000000 | vectors 320, text 10620, build_id 36, exidx 8; полный LMA 11240/16384 |
| Flash M0 0x14004000 | vectors 192, text 121760, build_id 36, exidx 8, init_array 4; полный LMA 122088 |
| SRAM0 0x10000000 | boot ramfunc 220 временно; затем DSP .code 86352/98304 |
| SRAM1 0x10080000 | DSP .data 520 + .bss 30136 = 30656/32768; PSP отдельно 8192 по 0x10088000 |
| AHB0 0x20000000 | M0 .data 88, .bss 4144, heap 16384, stack 8192 |
| AHB1 0x20008000 | app .code 4056, .data/.bss 0 |
| ETB 0x2000c000 | M0 app stack 8192 |
| ETB 0x2000e000 | IPC <=256; resident .data 16, .rx_copy 16, .bss 568; MSP 4096 |

Изменённые в этой итерации файлы: apps/dmr_voice/{live_rx.cpp,live_rx.hpp,
pipeline.cpp,pipeline.hpp,main.cpp}, system/dsp_abi.hpp,
platform/lpc4320/{core_link.hpp,boot_m4.cpp,platform_m0.cpp},
tools/{test_dmr_gui.cpp,test_dmr_decoder.py,dmr_oracle/live_rx.cpp},
TODO.md и TODO_DMR.md. Lacon и остальные submodule этой итерацией не изменены.
Другие .md, кроме AGENTS.md и DMR_PIPELINE.md, по указанию владельца не читались;
эта запись добавлена без чтения предыдущих разделов TODO.

Локальные reference: ../portapack-mayhem.strijar/firmware/baseband/
{proc_dmr_voice.cpp,dmr/voice_output.cpp,dmr/voice_pcm.hpp,dmr/src/phy/rx.c},
../portapack-mayhem.strijar/firmware/common/baseband_sgpio.cpp;
аппаратный IQ transport в этой итерации не менялся.

Ограничения: причина прежнего audio -55 не устранена и не объявляется
устранённой — аудиотракт исключён из live RX. Ошибки RX DMA остаются фатальными.
Декодирование на записанном IQ не подтверждает RF/ADC/clock/IQ на устройстве.
Следующий минимальный шаг: RX на известном DMR-канале, проверить IQ/L и Sync V/D,
затем CC/LC и Stop/restart. Если новый экран всё ещё показывает -55, сначала
проверить загрузку новой согласованной пары firmware/.app.


## 2026-12-02 — аппаратно подтверждён DMR signalling RX

Владелец подтвердил работу диагностического RX без аудио: ID и Color Code
отображаются корректно, счётчик голосовых burst увеличивается. Это подтверждает
на устройстве тракт RF/ADC → IQ DMA → frontend → PHY → DMR signalling/LC
для проверенного сигнала. Частота, длительность и значения потерь не сообщены;
не считать это подтверждением всех диапазонов или длительной работы без потерь.

Аудио в этом режиме отключено. Причина прежних остановок -55 и работа
совместного IQ/audio тракта остаются непроверенными. Stop/restart отдельным
сообщением владельца не подтверждены. Следующий минимальный шаг — возвращать
аудиотракт поэтапно, начиная с непрерывного вывода тишины одновременно с этим
подтверждённым signalling RX, ещё без вокодера.

Эта итерация изменяет только TODO.md и TODO_DMR.md; прошивка и submodule
не менялись, сборка и тесты не повторялись. Запись добавлена без чтения прежнего
содержимого .md согласно ограничению владельца.


## 2026-12-02 — DMR signalling + непрерывная тишина через audio DMA

По согласованию с владельцем к подтверждённому signalling RX добавлен вывод
нулевого PCM через существующий audio_stream_rx. IQ/PHY остаётся в foreground:
service обрабатывает не более трёх IQ-блоков за вызов, затем возвращает управление
обслуживанию аудио. PendSV producer не используется. AMBE-очередь отключена,
FEC/вокодер не вызываются; Test сохранён. Codec остаётся muted, но I2S TX/DMA
работают с настоящими нулевыми PCM-буферами. Никаких записей RF TX/Flash/CPLD/SD.

В resident добавлены четыре информационных счётчика audio_metrics: число TC IRQ,
число опубликованных 10-мс PCM-блоков (включая prefill), число stereo words,
для которых очередь оказалась пустой, максимальный интервал IRQ в микросекундах.
GUI показывает A (TC IRQ) и U (starvation words) вместо строки codec при RX;
при ошибке код остаётся в строке codec, A/U сохраняются в строке громкости,
DMR-счётчики остаются на экране. Ожидается A около 750/с и U=0. Рост A сам по себе
не доказывает непрерывность PCM: для этого проверять также U. В этой диагностике
реальные и подставленные при starvation samples оба равны нулю.

Коды: -42/-43/-44 — ошибка RX DMA/учёта, -52 — audio DMA error,
-53 — audio progress timeout, -58 — некорректный LLI/слишком большой интервал
аудио IRQ, -60 — не удалось подтвердить остановку RX. Прежняя причина -55
не объявляется исправленной; вокодер ещё исключён из нагрузки.

Проверено: images и linker/ISA/банки/стек проверки, сборка .app и build-ID binding,
host test_dmr_gui; Cortex-M4 QEMU oracle — recorded IQ → DMR + нулевой PCM,
gap/RX error/audio error/cancel/stop, ранее существовавшие PCM/lifecycle тесты.
Live RX тест моделирует audio_stream и проверяет каждый PCM word; совместная
электрическая работа SGPIO/I2S DMA и реальное время IRQ требуют устройства.
Независимые fixtures/RX DMA тесты не повторялись:
`PATH=/tmp/portaos-qemu/build:$PATH python3 tools/test_dmr_decoder.py --skip-fixtures`.
Аппаратно подтверждён пока предыдущий RX без audio DMA; эта версия не проверена.

Сборка и ручная загрузка владельцем:
```
cmake --build build --target images -j 4
python3 apps/dmr_voice/build.py
hackrf_spiflash -w build/portaos.bin
```
Последнюю команду выполнять из работающей USB-прошивки HackRF, затем перезапуск.
Образ — XIP SPI Flash, не RAM DFU. Вручную обновить на SD dmr_voice.app из
build/apps/dmr_voice.app. Обновлять оба файла одной сборки; агент их не записывал.

Размеры файлов: portaos.elf 200612 B, portaos_m4.elf 27028 B,
portaos.bin 138528 B, dmr.elf 43256 B, dsp.elf 114228 B, dmr_voice.app 91252 B.
Секции по банкам, байты:

| Банк/образ | Секции |
|---|---|
| Flash M4 0x14000000 | vectors 320, text 10708, build_id 36, exidx 8; полный LMA 11328/16384 |
| Flash M0 0x14004000 | vectors 192, text 121816, build_id 36, exidx 8, init_array 4; полный LMA 122144 |
| SRAM0 0x10000000 | временный boot ramfunc 220; DSP .code 86472/98304 |
| SRAM1 0x10080000 | DSP .data 520 + .bss 30136 = 30656/32768; PSP отдельно 8192 по 0x10088000 |
| AHB0 0x20000000 | M0 .data 88, .bss 4144, heap 16384, stack 8192 |
| AHB1 0x20008000 | app .code 4148, .data/.bss 0 |
| ETB 0x2000c000 | M0 app stack 8192 |
| ETB 0x2000e000 | IPC <=256; resident .data 16, .rx_copy 16, .bss 568; MSP 4096 |

Изменённые файлы этой итерации: apps/dmr_voice/{live_rx.cpp,live_rx.hpp,main.cpp},
system/dsp_abi.hpp, platform/lpc4320/{audio_m4.cpp,core_link.hpp,platform_m0.cpp,
boot_m4.cpp}, tools/{dmr_oracle/live_rx.cpp,test_dmr_gui.cpp,test_dmr_decoder.py},
TODO.md и TODO_DMR.md. Применён semantic-c-cpp-spacing. Submodule не менялись.
Local reference: ../portapack-mayhem.strijar/firmware/baseband/dmr/voice_output.cpp
(audio DMA ping-pong/ISR); lacon/src/widgets/label.hpp (GUI API).
Другие .md, кроме разрешённых AGENTS.md/DMR_PIPELINE.md и обязательного SKILL.md,
не читались; эта запись добавлена без чтения прежнего содержимого TODO.

Следующий минимальный аппаратный шаг: на прежнем DMR-канале запустить RX,
проверить A растёт, U=0, IQ/L и Sync/CC/ID продолжают обновляться; затем Stop/RX.
При остановке сохранить код, A/U, IQ/L и Sync. Только после устойчивого результата
возвращать вокодер.


## 2026-12-02 — аппаратный результат RX + silent audio DMA

Владелец подтвердил: A растёт, U=0, CC/ID продолжают обновляться, но иногда
пропадают и отображаются хуже, чем в предыдущем RX без аудио. В наблюдавшемся
интервале опустошение аудиоочереди не зарегистрировано. Это не подтверждает
непрерывность IQ или устойчивость совместного тракта; вокодер остаётся отключён.

При просмотре кода найден кандидат для проверки: audio_m4.cpp после foreground
service/refill безусловно переходит к WFI (если нет Stop), не проверяя оставшийся
IQ backlog. live_rx.cpp обрабатывает максимум три блока за service. Если IQ
накопился во время обработки, возможен сон при уже ожидающем IQ. Фактическая
связь с исчезновением CC/ID пока не установлена. CC/ID также очищаются при ошибке
EMB/full LC, а не только при пропуске IQ. У владельца запрошены изменения L и
поведение Sync V/D/B в момент исчезновения CC/ID.

Изменена только документация (TODO.md, TODO_DMR.md), добавлением без чтения
прежнего содержимого. Прошивка, submodule не менялись; тесты не повторялись.


## 2026-12-02 — убрать сон при foreground RX + audio DMA

Владелец уточнил аппаратный результат предыдущей версии: L медленно растёт,
Sync V растёт, Sync D срабатывает в начале и конце передачи. Таким образом,
потери IQ подтверждены при U=0. Точная причина всех потерь пока не доказана.

В platform/lpc4320/audio_m4.cpp диагностический receive-путь больше не вызывает
WFI после service/refill. DMA IRQ мог уже быть обработан во время DSP; такой IRQ
не гарантирует пробуждение последующего WFI, хотя IQ backlog уже непуст.
Теперь цикл немедленно повторяет проверки Stop/error, IQ service и audio refill.
Прерывания остаются разрешены. Test/one-shot сохраняют прежнее ожидание.
Вокодер отключён, PCM по-прежнему нулевой; новые буферы и ABI не добавлены.
Это намеренный busy polling M4 для диагностики, не окончательная схема сна.
Reference: ../portapack-mayhem.strijar/firmware/baseband/dmr/rx_thread.cpp,
DmrRxThread::copy_next(): атомарная проверка backlog перед ожиданием semaphore.

Сборка images и .app прошла, штатные linker/ISA/банки/стек и build-ID проверки
прошли. Нерелевантные повторные codec/GUI тесты не запускались: исправление
затрагивает время обслуживания RX, которое требует проверки на устройстве.
Аппаратный результат новой версии пока отсутствует. Применён semantic spacing
после clang-format. Изменены audio_m4.cpp, TODO.md, TODO_DMR.md; submodule не менялись.

Команды сборки:
```
cmake --build build --target images -j 4
python3 apps/dmr_voice/build.py
```
Ручная загрузка владельцем из работающей USB-прошивки HackRF:
`hackrf_spiflash -w build/portaos.bin`, затем перезапуск. Это SPI Flash XIP image,
не RAM DFU. На SD заменить dmr_voice.app из build/apps/dmr_voice.app: новая
привязка build ID требует согласованной пары, несмотря на прежние размеры файлов.
Запись Flash/CPLD/SD агентом не выполнялась.

Размеры файлов: portaos.elf 200612 B, portaos_m4.elf 27028 B,
portaos.bin 138528 B, dmr.elf 43256 B, dsp.elf 114228 B, dmr_voice.app 91252 B.
Секции по банкам (байты): Flash M4 vectors/text/build_id/exidx=320/10708/36/8,
полный LMA 11328/16384; Flash M0 vectors/text/build_id/exidx/init_array=
192/121816/36/8/4, полный LMA 122144. SRAM0 boot ramfunc 220 временно,
затем DSP .code 86472/98304. SRAM1 DSP .data 520 + .bss 30136 = 30656/32768,
PSP отдельно 8192 по 0x10088000. AHB0 M0 .data/.bss/heap/stack=
88/4144/16384/8192; AHB1 app .code 4148, .data/.bss 0; ETB low app stack 8192;
ETB upper IPC <=256, resident .data/.rx_copy/.bss/MSP=16/16/568/4096.

Следующий минимальный шаг: на том же сигнале проверить скорость роста L,
стабильность CC/ID и U=0. Если L продолжит расти, измерять худшее время DSP и
backlog/copy losses; не считать удаление WFI доказанным устранением всех потерь.
Запись добавлена в TODO без чтения предыдущего содержимого .md.


## 2026-12-02 — аппаратно подтверждено исправление обслуживания RX

Владелец проверил версию RX + silent audio DMA без WFI в receive-цикле:
«L не растет, ID/CC работает штатно». На проверенном сигнале после изменения
новые потери IQ не наблюдаются, signalling работает штатно. Это подтверждает
устранение наблюдавшейся деградации RX при совместной работе с audio DMA.
Длительность проверки не сообщена; не распространять результат на все режимы
и длительную нагрузку. U=0 был подтверждён для предыдущей версии; в последнем
сообщении значение U отдельно не уточнялось.

Вокодер остаётся отключённым, PCM нулевой. Следующий минимальный шаг —
подключить декодирование речи к этому непрерывно обслуживаемому RX/audio циклу,
сохранив контроль L/U и разделение причин ошибок. Работа с нагрузкой вокодера
и Stop/restart этим сообщением не подтверждены.

Изменена только документация: TODO.md и TODO_DMR.md, добавлением без чтения
прежнего содержимого. Прошивка и submodule не менялись; сборка и тесты не повторялись.


## 2026-12-02 — подключён вокодер live RX

По указанию владельца после аппаратного подтверждения RX + silent audio DMA
подключён голосовой тракт. Pipeline::init() включает очередь AMBE и FEC/vocoder.
IQ/PHY теперь обслуживается единственным существующим PendSV worker; его IRQ
приоритет ниже DMA, выше foreground вокодера. Это позволяет продолжать приём
во время декодирования 20-мс кадра. Foreground audio service проверяет ошибку
RX и поколение Pipeline; при смене поколения выполняется AudioFlush и повторный
запуск аудио с очищенным состоянием интерполяции. Worker и cookie снимаются через
rx_stop до освобождения локального Receive. IRQ не выполняет FEC/vocoder.
Исправление resident receive-loop без WFI сохранено.

На старте и после опустошения очереди ожидаются три AMBE-кадра (60 мс речи),
до этого callback выдаёт нули. Это prebuffer сжатых кадров, не Mayhem PCM ring
640 samples/80 ms. Далее decode выдаёт 160 PCM16, применяется gain x2,
насыщение и линейная интерполяция 8→24 кГц, L=R. Половина 20-мс кадра сохраняется
между 10-мс callback. Во время decode IRQ разрешены; устаревший PCM отвергается
по generation до публикации. Политика ошибок FEC/EMB и очистки очереди пока прежняя.
GUI снова разрешает громкость при RX; счётчики IQ/L, Sync, CC/ID и A/U сохранены.
U считает только starvation готовых PCM-блоков, не ожидание AMBE prebuffer.

Проверено программно: images, linker/ISA/банки/стек и .app/build-ID validation;
host test_dmr_gui; Cortex-M4 QEMU oracle — recorded IQ→3 AMBE→PCM→stereo,
hash c6ccc60d совпал с прежним эталоном Mayhem при gain x2; rebuffer после
опустошения, gap/flush, RX error, audio error, cancel/Stop. Существующие проверки
прерывания pipeline во время decode и PCM self-test также прошли. Live oracle
использует моделированный audio_stream/вызов RX worker; не измеряет реальное
время вокодера и периферии. Независимые fixtures/RX DMA проверки не повторялись:
`PATH=/tmp/portaos-qemu/build:$PATH python3 tools/test_dmr_decoder.py --skip-fixtures`.
Аппаратный live voice и новая комбинация PendSV RX + vocoder ещё не подтверждены.

Сборка:
```
cmake --build build --target images -j 4
python3 apps/dmr_voice/build.py
```
На устройстве с последней подтверждённой resident прошивкой (receive без WFI)
достаточно вручную заменить на SD dmr_voice.app файлом build/apps/dmr_voice.app.
Резидентная логика/ABI в этой итерации не менялись (в dsp_abi.hpp изменён только
комментарий режима). Если требуется загрузить соответствующую resident прошивку,
из работающей USB-прошивки HackRF владелец выполняет
`hackrf_spiflash -w build/portaos.bin`, затем перезапуск. Это XIP SPI Flash image,
не RAM DFU. Запись Flash/CPLD/SD агентом не выполнялась.

Размеры файлов: portaos.elf 200612 B, portaos_m4.elf 27028 B,
portaos.bin 138528 B, dmr.elf 43256 B, dsp.elf 114316 B, dmr_voice.app 91612 B.
Секции по банкам, байты:

| Банк/образ | Секции |
|---|---|
| Flash M4 0x14000000 | vectors/text/build_id/exidx 320/10708/36/8; полный LMA 11328/16384 |
| Flash M0 0x14004000 | vectors/text/build_id/exidx/init_array 192/121816/36/8/4; полный LMA 122144 |
| SRAM0 0x10000000 | временный boot ramfunc 220; DSP .code 86832/98304 |
| SRAM1 0x10080000 | DSP .data 520 + .bss 30136 = 30656/32768; PSP отдельно 8192 по 0x10088000 |
| AHB0 0x20000000 | M0 .data/.bss/heap/stack 88/4144/16384/8192 |
| AHB1 0x20008000 | app .code 4148, .data/.bss 0 |
| ETB 0x2000c000 | M0 app stack 8192 |
| ETB 0x2000e000 | IPC <=256; resident .data/.rx_copy/.bss/MSP 16/16/568/4096 |

Receive с одним PCM-кадром размещается на PSP, не добавляет большого .bss буфера.
Linker ASSERT проверяют размещение; runtime stack high-water этой итерацией
не измерялся.

Изменённые файлы: apps/dmr_voice/{live_rx.cpp,live_rx.hpp,main.cpp},
system/dsp_abi.hpp (комментарий), tools/{dmr_oracle/live_rx.cpp,test_dmr_gui.cpp,
test_dmr_decoder.py}, TODO.md, TODO_DMR.md. Применён semantic-c-cpp-spacing.
Lacon и прочие submodule не менялись. Reference:
../portapack-mayhem.strijar/firmware/baseband/dmr/voice_output.cpp,
platform/lpc4320/{rx_worker_m4.cpp,app_call.S}, lacon/src/widgets/label.hpp.
Другие .md, кроме ранее разрешённых и обязательного skill, не читались;
эта запись добавлена без чтения предыдущего содержимого TODO.

Следующий минимальный аппаратный шаг: на том же DMR-канале проверить голос,
рост A, отсутствие роста L/U и стабильность CC/ID; затем Stop/RX. При ухудшении
зафиксировать L/U и код ошибки. До этого устойчивость под нагрузкой вокодера
не считать подтверждённой.


## 2026-12-02 — ограничить PendSV RX временем декодирования, уточнить audio timeout

Аппаратный результат предыдущей voice-версии от владельца: A растёт даже без
передачи, U быстро растёт, затем остановка -53. Рост A без передачи ожидаем для
непрерывного I2S. Рост U подтверждает starvation готовых PCM-блоков; -53 означает
audio progress timeout. Постоянная работа RX в PendSV подозревается в лишении
foreground времени для refill, но профилированием причина пока не доказана.

apps/dmr_voice/live_rx.cpp: service снова обслуживает IQ в foreground, как в
подтверждённом silent RX. Зарегистрированный PendSV callback выполняет RX только
когда foreground находится внутри Pipeline::decode (FEC/reset/vocoder).
Флаг decoding переключается под коротким InterruptGuard; во время самого decode
IRQ разрешены. Foreground service и PendSV никогда не обрабатывают IQ одновременно.
Вне decode PendSV callback сразу возвращается. Вокодер, prebuffer, generation/flush
и Stop ownership сохранены. WFI в resident receive-loop по-прежнему отсутствует.

platform/lpc4320/audio_m4.cpp: для receive progress watchdog использует число
TC IRQ (audio_metrics[0]), а не source address кольцевого DMA. Адрес может
повториться между опросами и не доказывает остановку. Порог 300 мс сохранён;
ошибки DMA/IRQ и starvation не скрываются. Эта правка сама по себе не лечит U.
Обычный self-test/one-shot путь сохраняет прежний контроль source address.

Проверено: images/linker/ISA/банки/стек и .app/build-ID validation; Cortex-M4 QEMU
oracle на существующих fixtures — recorded IQ→PCM c6ccc60d, prebuffer/flush,
RX/audio error, cancel/Stop. Новый probe на границе реального vocoder проверяет,
что RX callback допускается во время трёх decode и не читает IQ вне decode.
Существующие epoch/interleaving/PCM проверки также прошли. Live oracle моделирует
периферию/callback scheduling, не измеряет устройство. Повторные fixture/GUI тесты
не запускались. Исправление быстрого роста U и -53 аппаратно ещё не подтверждено.

Сборка:
```
cmake --build build --target images -j 4
python3 apps/dmr_voice/build.py
```
Теперь обновляются ОБА файла, поскольку изменён resident watchdog: владелец
из работающей USB-прошивки HackRF выполняет
`hackrf_spiflash -w build/portaos.bin`, затем перезапуск, и вручную заменяет
на SD dmr_voice.app файлом build/apps/dmr_voice.app. Образ XIP SPI Flash,
не RAM DFU. Запись Flash/CPLD/SD агентом не выполнялась.

Размеры файлов: portaos.elf 200612 B, portaos_m4.elf 27028 B,
portaos.bin 138528 B, dmr.elf 43256 B, dsp.elf 114412 B, dmr_voice.app 91660 B.
Секции по банкам, байты: Flash M4 vectors/text/build_id/exidx=320/10740/36/8,
полный LMA 11360/16384; Flash M0 vectors/text/build_id/exidx/init_array=
192/121816/36/8/4, полный LMA 122144. SRAM0 временный boot ramfunc 220,
DSP .code 86880/98304. SRAM1 DSP .data 520 + .bss 30136 = 30656/32768,
PSP отдельно 8192 по 0x10088000. AHB0 M0 .data/.bss/heap/stack=
88/4144/16384/8192; AHB1 app .code 4148, .data/.bss 0; ETB low app stack 8192;
ETB upper IPC <=256, resident .data/.rx_copy/.bss/MSP=16/16/568/4096.

Изменённые файлы: apps/dmr_voice/{live_rx.cpp,live_rx.hpp},
platform/lpc4320/audio_m4.cpp, tools/dmr_oracle/{live_rx.cpp,pipeline.cpp},
TODO.md и TODO_DMR.md. Применён semantic-c-cpp-spacing. Submodule не менялись.
Local references: ../portapack-mayhem.strijar/firmware/baseband/dmr/rx_thread.cpp
и voice_output.cpp; platform/lpc4320/rx_worker_m4.cpp. Новых аппаратных регистров
и изменений pinout нет. TODO дополнены без чтения предыдущего содержимого.

Следующий минимальный аппаратный шаг: сначала RX без передачи — A растёт, U
не должен расти; затем известный DMR voice — проверить L/U, CC/ID и речь.
Если U растёт уже без передачи, не относить это к AMBE decode без измерений.


## 2026-12-02 — сохранение текущего варианта как WIP

По запросу владельца текущие изменения сохраняются WIP-коммитом. Последняя
правка переключения foreground/PendSV RX и audio progress watchdog остаётся
аппаратно непроверенной; предыдущие аппаратные результаты не расширяются.
Сборка и тесты при сохранении не повторялись, выполнена проверка whitespace diff.
Lacon остаётся на 2aea2b8e3e657c172424c3db93f708cbc539ba79; добавляемый HackRF
фиксируется на уже выбранном в рабочем каталоге b80cddb56bbfd01c9a951dc5000826b53f463767.
Оба submodule чистые, их исходники этим действием не меняются. Push не выполняется.


## 2026-12-02 — PCM 8 кГц / 80 мс, интерполяция в IRQ, удалён встроенный Test

По указанию владельца выполнен первый шаг приближения аудиотракта к Mayhem:
готовый mono PCM16 на 8 кГц хранится в кольце 640 samples (1280 B, 80 ms).
Резидентный audio DMA IRQ интерполирует ×3 и дублирует L/R в прежние два
32-word stereo буфера (256 B). Формула/округление, полный prebuffer и rebuffer
соответствуют Mayhem voice_pcm.hpp. Gain пока сохранён x2, как в PortaOS.

Foreground получает один AMBE frame, декодирует 160 PCM samples и пишет только
в свободный участок кольца. IRQ может читать опубликованные samples во время
декодирования. Публикация целого кадра выполняется под коротким InterruptGuard
после повторного service/generation check. При отсутствии AMBE callback возвращает
0 («пока нет кадра»), кольцо не заполняется искусственной тишиной. DMA продолжает
выводить нули до 640 samples. При underrun — линейный переход к нулю и ожидание
полного кольца. Flush/Stop отключают IRQ и подтверждают остановку DMA до очистки
кольца и освобождения callback; при failed quiesce память остаётся во владении.

**Диагностика изменилась:** A — прежнее число audio TC IRQ (~750/s), U — число
событий опустошения уже играющего PCM-кольца, а не количество stereo words.
Начальное ожидание и rebuffer U не увеличивают. Окончание речи без своевременно
принятого terminator/reset также может дать одно событие; U не является счётчиком
ошибок AMBE/FEC. audio_metrics[1] теперь считает опубликованные 20-ms PCM frames.

RX scheduling пока прежний: foreground service, PendSV только внутри decode;
FEC/EMB/reset policy и gain не перенесены заново. Полный перенос организации
Mayhem pipeline остаётся следующим этапом. RTOS не добавлена. ABI 2 и .app v2
сохранены; DspContext расширен typed audio_pcm_rx callback, согласованность
firmware/app по build ID обязательна.

По отдельному указанию владельца удалены кнопка Test, встроенные тон/речевой
sample/self-test и IQ self-test source/fixture. Pipeline storage перенесён из
удалённого iq_test.cpp в pipeline.cpp. В GUI остались RX/Stop/Exit. Golden PCM,
frames.hpp и speech.hpp сохранены для программных oracle-проверок, в .app они
не входят. Обычный resident stereo API сохранён для существующего контракта.

Память: app audio array 2928 → 1280 B, app .bss 30136 → 28488 B (−1648 B).
Resident .bss 568 → 584 B (+16 B). Общая экономия SRAM: **1632 B**.
Длительность запаса готового PCM выросла 30 → 80 ms. Буферы звука занимают
1280 + 256 = 1536 B без descriptors/control/временного codec frame.

Проверено программно:
- images: linker ASSERT, отдельные ISA/ABI/банки/стеки, XIP/vector checks;
- сборки DMR и hello, 582 typed imports, build-ID binding и отказ wrong build;
- host pcm_ring: 480 samples не запускают звук, незавершённый frame невидим IRQ,
  полный prebuffer, wrap, интерполяция/округление, underrun/rebuffer/reset;
- host dmr_gui_start: RX/Stop/restart, RF/audio/start errors, fatal owner, нет Test;
- Cortex-M4 QEMU: recorded IQ → PCM → interpolation hash c6ccc60d, generation/
  flush/RX error/cancel/Stop, PSP/IRQ lifecycle; исходные PCM hashes 77fd6bad и
  808b18a7 сохранены;
- реальный resident audio_pcm_rx с моделью MMIO: пустой вход U=0, непрерывный PCM,
  starvation U=1, flush между fill/commit без публикации, Stop/restart, invalid
  frame, DMA error, late IRQ и timeout, очистка строго 1280 B без выхода за границы.

Команды выполненных проверок:
```
cmake --build build --target images -j 4
python3.11 apps/dmr_voice/build.py
python3.11 apps/hello/build.py
cmake --build build/host --target test_dmr_gui test_pcm_ring -j 4
ctest --test-dir build/host -R 'pcm_ring|dmr_gui_start' --output-on-failure
PATH=/tmp/portaos-qemu/build:$PATH python3.11 tools/test_dmr_decoder.py --skip-fixtures
```
Независимые RF/frontend/LC fixtures и RX DMA suite повторно не запускались.
QEMU не измеряет сроки обработки на LPC4320. Новая версия аппаратно не проверена;
прежнее подтверждение IQ/signalling не расширяется на непрерывную речь.

Ручная загрузка владельцем из работающей USB-прошивки HackRF:
```
hackrf_spiflash -w build/portaos.bin
```
После перезапуска заменить на SD **оба** файла build/apps/dmr_voice.app и
build/apps/hello.app: build ID firmware изменился. BIN — единый XIP для SPI Flash,
не DFU RAM; ROM recovery описан в BRINGUP.md. Агент Flash/CPLD/SD не записывал,
RF TX не включал.

Размеры файлов: portaos.elf 200612 B, portaos_m4.elf 26988 B,
portaos.bin 138528 B, dmr.elf 42824 B, dsp.elf 105504 B,
dmr_voice.app 82440 B (было 91660), hello.app 1524 B.

| Банк/образ | Секции, байты |
|---|---|
| Flash M4 0x14000000 | vectors/text/build_id/exidx = 320/10884/36/8; полный LMA 11504/16384 |
| Flash M0 0x14004000 | vectors/text/build_id/exidx/init_array = 192/121816/36/8/4; полный LMA 122144 |
| SRAM0 0x10000000 | boot ramfunc 220 временно; затем DSP .code 77956/98304 |
| SRAM1 0x10080000 | DSP .data 520 + .bss 28488 = 29008/32768; остаток 3760; PSP 8192 отдельно по 0x10088000 |
| AHB0 0x20000000 | M0 .data/.bss/heap/MSP = 88/4144/16384/8192 |
| AHB1 0x20008000 | DMR UI .code 3852; .data/.bss 0 |
| ETB 0x2000c000 | M0 app stack 8192 |
| ETB 0x2000e000 | IPC <=256; resident .data/.rx_copy/.bss/MSP = 16/16/584/4096 |

Изменённые исходники:
- apps/dmr_voice/{build.py,dsp.cpp,live_rx.cpp,live_rx.hpp,main.cpp,pipeline.cpp,pipeline.hpp};
- удалены apps/dmr_voice/{iq_test.cpp,iq_fixture.S,iq_fixture.iq16};
- platform/lpc4320/{audio_m4.cpp,audio_m4.hpp,boot_m4.cpp,core_link.hpp}, новый pcm_ring.hpp;
- system/dsp_abi.hpp;
- tools/dmr_oracle/{audio_hw.cpp,live_rx.cpp,main.cpp}, tools/test_dmr_decoder.py,
  tools/test_dmr_gui.cpp, новый tools/test_pcm_ring.cpp, tools/host-tests/CMakeLists.txt;
- README.md, TODO.md, TODO_DMR.md, apps/dmr_voice/{DMR_PIPELINE.md,CONTAINER.md,SOURCES.md}.

C++ отформатирован clang-format 17 с конфигурацией semantic-c-cpp-spacing и
последующим semantic pass (clang-format-18 из skill script отсутствует).
Lacon/HackRF submodules не изменялись, commits/push не выполнялись.

Локальные reference: [Mayhem PCM ring](../portapack-mayhem.strijar/firmware/baseband/dmr/voice_pcm.hpp),
[Mayhem audio DMA](../portapack-mayhem.strijar/firmware/baseband/dmr/voice_output.cpp),
[Mayhem RX thread](../portapack-mayhem.strijar/firmware/baseband/dmr/rx_thread.cpp),
[Lacon Label](lacon/src/widgets/label.hpp). Copyright/provenance сохранены в новом
pcm_ring.hpp и SOURCES.md. Регистры/pinout/частоты не менялись.

Следующий минимальный шаг: аппаратно проверить текущий шаг — RX без передачи
(A растёт, U=0), затем длинная известная DMR передача (речь/L/U/CC/ID), Stop/RX.
После этого отдельно переносить организацию RX/voice service и оставшиеся правила
Mayhem pipeline. Устранение прежнего роста U этой сборкой пока не подтверждено.


## 2026-12-02 — аппаратный результат mono PCM: растёт L, U=0

Владелец проверил новую сборку и сообщил: «L растет даже без сигнала, U=0.
ID/CC показывается но не стабильно». Это подтверждает потери IQ в текущем
совместном RX/audio режиме. Скорость роста L, длительность наблюдения и наличие
реальной передачи в момент появления ID/CC пока не уточнены. Устойчивый live
voice и Stop/restart этим сообщением не подтверждены.

U в этой версии считает опустошение уже запущенного PCM-кольца. Если 640 samples
не были накоплены, U останется нулевым; U=0 не доказывает ни воспроизведение речи,
ни исправность IQ-тракта. Причина потерь пока не установлена.

Сверены текущие пути: rx_dma_copy учитывает в L отброшенный backlog и небезопасные
копии; live_rx::receive при изменении missed сбрасывает Pipeline, включая PHY,
call info/CC/ID и очередь AMBE. Смена generation запрашивает AudioFlush. Поэтому
потери IQ сами вызывают очистку metadata; это известное поведение кода, но оно
не устанавливает первичную причину роста L или всех изменений CC/ID.

Существующий rx_metrics[0] измеряет только обработку через PendSV, который
в этой версии выполняет RX только во время decode. Он не даёт полного времени
foreground RX без речи. QEMU/MMIO-проверки предыдущего шага не воспроизводят
реальные сроки совместного SGPIO/DSP/I2S на LPC4320 и не являются доказательством
устранения аппаратного сбоя. Без измерений не приписывать потери вокодеру или
недостаточной мощности железа: Mayhem работает на том же устройстве.

У владельца запрошены имеющиеся наблюдения: порядок скорости роста L и
появляется ли ID/CC только во время реальной передачи. Следующий диагностический
шаг — разделить backlog/copy losses и измерить foreground RX/audio IRQ/flush,
либо использовать доступную аппаратную трассу; не менять расписание вслепую.
В этой итерации изменены только README.md, TODO.md и TODO_DMR.md. Исходники,
прошивка и submodules не изменялись, сборка/тесты/аппаратная запись не выполнялись.


## 2026-12-02 — диагностика потерь IQ в foreground

Владелец уточнил результат mono PCM сборки: L растёт **десятками в секунду**,
ID/CC появляются только при реальной передаче, но пропадают. U=0. Это не
подтверждает непрерывное воспроизведение: PCM может не достигать prebuffer из-за
reset. Первичная причина IQ losses не установлена.

Подготовлена диагностическая сборка без смены расписания RX/декодера/PCM.
Прежний rx_metrics[0] измерял среднее время блока только внутри PendSV callback;
без речи callback не обрабатывает IQ, поэтому показатель не охватывал проблему.
Теперь успешный rx_dma_copy запоминает начало копирования, а существующий
payload_publish завершает измерение после обработки одного блока. rx_metrics[0]
— максимум copy+DSP+signalling на **один** IQ block, включая вытеснение IRQ.
Неудачная/пустая копия не создаёт замер; повторный publish не учитывает idle time.
Start/Stop сбрасывают незавершённый замер. Удалён прежний замер вокруг PendSV,
чтобы не смешивать среднее по нескольким блокам с новым максимумом одного блока.
DspContext/CoreLink layout и ABI не расширены. Resident .bss вырос на 8 B.

GUI при RX показывает:
- Drop B — отброшенные блоки backlog; C — отвергнутые небезопасные копии.
  Эта строка временно заменяет Sync V/D; burst/phase/CC/ID сохранены.
- RX/Copy X/Y us — максимальное время copy+DSP и максимальное время копирования.
  Максимумы независимы и могут относиться к разным блокам; их нельзя вычитать
  для точного времени DSP. Время ожидания следующего блока в RX не включается.
- A/U остаются в прежней строке; при ошибке сохраняется прежняя финальная сводка.

Это инструмент измерения, не заявленное исправление L. Номинальный интервал IQ
блока — 833 us; единичный максимум выше него ещё не доказывает постоянную
перегрузку. QEMU подтверждает корректность измерительного пути, а не реальные
сроки LPC4320. На устройстве диагностическая сборка пока не проверена.

Проверено: images/linker/ISA/банки/векторы, DMR/hello build-ID binding и 582
импорта; host dmr_gui_start; Cortex-M4 QEMU test_rx_dma.py (foreground timing
при отсутствии worker, повторный publish/empty copy, PendSV timing/preemption,
DMA backlog/copy/stop/restart и изоляция ch2). Codec/PCM и независимые PHY fixtures
повторно не запускались: их логика не менялась.

Сборка:
```
cmake --build build --target images -j 4
python3.11 apps/dmr_voice/build.py
python3.11 apps/hello/build.py
```
Проверки:
```
cmake --build build/host --target test_dmr_gui -j 4
ctest --test-dir build/host -R dmr_gui_start --output-on-failure
PATH=/tmp/portaos-qemu/build:$PATH python3.11 tools/test_rx_dma.py
```
Ручная загрузка владельцем из USB-прошивки HackRF:
```
hackrf_spiflash -w build/portaos.bin
```
Затем перезапуск и замена build/apps/dmr_voice.app и build/apps/hello.app на SD.
Firmware и .app обновляются вместе из-за build ID. BIN — XIP SPI Flash,
не DFU RAM. Агент Flash/CPLD/SD не записывал, RF TX не включал.

Размеры файлов: portaos.elf 200612 B, portaos_m4.elf 27244 B,
portaos.bin 138528 B, dmr.elf 42952 B, dsp.elf 105504 B,
dmr_voice.app 82536 B, hello.app 1524 B.

| Банк/образ | Секции, байты |
|---|---|
| Flash M4 0x14000000 | vectors/text/build_id/exidx = 320/10932/36/8; полный LMA 11552/16384 |
| Flash M0 0x14004000 | vectors/text/build_id/exidx/init_array = 192/121816/36/8/4; полный LMA 122144 |
| SRAM0 0x10000000 | boot ramfunc 220 временно; затем DSP .code 77956/98304 |
| SRAM1 0x10080000 | DSP .data/.bss = 520/28488; остаток 3760; PSP 8192 по 0x10088000 |
| AHB0 0x20000000 | M0 .data/.bss/heap/MSP = 88/4144/16384/8192 |
| AHB1 0x20008000 | DMR UI .code 3948; .data/.bss 0 |
| ETB 0x2000c000 | M0 app stack 8192 |
| ETB 0x2000e000 | IPC <=256; resident .data/.rx_copy/.bss/MSP = 16/16/592/4096 |

Изменены в этой итерации: platform/lpc4320/{rx_dma_m4.cpp,rx_dma_m4.hpp,
rx_worker_m4.cpp,boot_m4.cpp,core_link.hpp}, system/dsp_abi.hpp (комментарий),
apps/dmr_voice/main.cpp, tools/dmr_oracle/rx_dma.cpp, tools/test_dmr_gui.cpp,
README.md, TODO.md, TODO_DMR.md. Применён semantic-c-cpp-spacing после
clang-format 17 с конфигурацией skill; submodules не изменялись, commit/push нет.
Reference: [Mayhem RX](../portapack-mayhem.strijar/firmware/baseband/dmr/rx_thread.cpp),
[Mayhem backlog](../portapack-mayhem.strijar/firmware/baseband/rx_dma_backlog.hpp),
[Lacon Label](lacon/src/widgets/label.hpp). Используется существующий TIMER0
200 MHz, адрес/clock/pinout не менялись.

Следующий минимальный шаг: один короткий RX без передачи, записать IQ/L,
Drop B/C и RX/Copy спустя примерно 10 s. Это нужно для локализации уже
подтверждённой потери IQ; повторять codec/self-tests или менять pipeline до
получения измерений этой итерацией не предлагается.


## 2026-12-02 — перенос поведения Mayhem после RX stopped -51

Владелец сообщил на предыдущей диагностической версии: RX stopped -51,
Drop B 24 / C 12, RX/Copy 959/284 us; ранее L рос десятками в секунду без
сигнала, U=0, ID/CC были неустойчивы. -51 — audio error -1 с live offset -50;
конкретная проверка входа audio, возвратившая -1 на железе, не установлена.
По указанию владельца дальнейшие диагностические расширения не добавлялись;
вместо них перенесены правила существующей реализации Mayhem.

Что изменено:
- Один RX owner в PendSV: drain/retry до отсутствия готового snapshot,
  RX может прерывать foreground вне зависимости от текущей фазы codec.
- Весь block2048 проходит FIR, затем advance/settling и PHY16; FIR не сбрасывается
  при IQ gap. Settling 49152 raw samples при старте и минимум 4915 при gap.
- Таймаут речи 0.5 s срабатывает один раз; тишина не вызывает reset на каждом
  channel sample. CallInfo перенесён из Mayhem, неверный EMB сохраняет прежние IDs.
- Очередь 9 AMBE: переполнение отбрасывает входящий burst, сохраняя очередь;
  плохой FEC даёт 160 нулей и reset codec перед следующим кадром, без flush очереди.
- Смена epoch немедленно очищает PCM/interpolation и stereo ping-pong buffers,
  сохраняя работающий DMA. Foreground проверяет epoch и публикует кадр под одним
  IRQ guard; decoder/FEC выполняются с прежней маской IRQ вне guard.
- Gain ×4 с saturation, как Mayhem; DSP `-O2`; GUI/reporting раз в 600 IQ blocks.
  PCM 640 mono8k и DMA 2×32 stereo24k сохранены, RTOS не добавлена.

Программно проверено: сборка images/dmr/hello с linker ASSERT и проверками
контейнера/imports/build ID; host GUI и PCM ring (2/2); CallInfo против реального
класса Mayhem на host и Cortex-M4; QEMU decoder/pipeline/live RX/audio DMA,
включая PendSV preemption, epoch cancellation, overflow, silent FEC и soft flush.
Raw PCM побайтно совпадает с сохранённым Mayhem reference: 6 кадров 77fd6bad,
178 кадров 808b18a7. Stereo gain ×4/interpolation: 86f514f5.
Генерация новых golden PCM не выполнялась. QEMU не измеряет реальные дедлайны IQ/DMA.

Команды сборки:
```sh
cmake --build build --target images -j 4
python3.11 apps/dmr_voice/build.py
python3.11 apps/hello/build.py
```
Проверки, уже выполненные:
```sh
cmake --build build/host --target test_dmr_gui test_pcm_ring -j 4
ctest --test-dir build/host -R 'pcm_ring|dmr_gui_start' --output-on-failure
PATH=/tmp/portaos-qemu/build:$PATH python3.11 tools/test_dmr_call.py
PATH=/tmp/portaos-qemu/build:$PATH python3.11 tools/test_dmr_decoder.py --skip-fixtures
```
Ручная загрузка владельцем из проверенной USB-прошивки HackRF в RAM:
```sh
hackrf_spiflash -w build/portaos.bin
```
Затем перезапуск, заменить dmr_voice.app и hello.app на SD файлами из build/apps.
Firmware и apps нужны вместе (новый build ID, DspContext 60 B, ABI 2/.app v2).
BIN — XIP SPI Flash, не DFU RAM. Агент Flash/CPLD/SD не записывал, RF TX не включал.

Файлы: portaos.bin 138528 B; portaos.elf 200612 B; portaos_m4.elf 27372 B;
dmr.elf 42912 B; dsp.elf 105096 B; dmr_voice.app 82500 B; hello.app 1524 B.

| Банк/образ | Секции, байты |
|---|---|
| Flash M4 0x14000000 | vectors/text/build_id/exidx 320/11060/36/8; полный LMA 11680/16384 |
| Flash M0 0x14004000 | vectors/text/build_id/exidx/init_array 192/121816/36/8/4; полный LMA 122144 |
| SRAM0 0x10000000 | временный boot ramfunc 220; DSP .code 77944/98304 |
| SRAM1 0x10080000 | DSP .data/.bss 520/28488; свободно 3760; PSP 8192 по 0x10088000 |
| AHB0 0x20000000 | M0 .data/.bss/heap/MSP 88/4144/16384/8192 |
| AHB1 0x20008000 | UI .code 3924; .data/.bss 0 |
| ETB 0x2000c000 | M0 app stack 8192 |
| ETB 0x2000e000 | IPC <=256; M4 .data/.rx_copy/.bss/MSP 16/16/592/4096 |

Изменены для переноса: apps/dmr_voice/{call_info.cpp,call_info.hpp,pipeline.cpp,
pipeline.hpp,live_rx.cpp,live_rx.hpp,receiver.c,receiver.h,main.cpp,build.py},
platform/lpc4320/{audio_m4.cpp,audio_m4.hpp,pcm_ring.hpp,boot_m4.cpp},
system/dsp_abi.hpp; tools/dmr_call/check.cpp, tools/dmr_oracle/{pipeline.cpp,
live_rx.cpp,audio_hw.cpp}, tools/{test_dmr_call.py,test_dmr_decoder.py};
README.md, TODO.md, TODO_DMR.md, apps/dmr_voice/{CONTAINER.md,DMR_PIPELINE.md,SOURCES.md}.
Предыдущие изменения mono ring/Test/диагностики остаются в рабочем дереве.
Применён semantic-c-cpp-spacing после clang-format17; submodules не изменялись,
commit/push не выполнялись.

Reference: [voice_output.cpp](../portapack-mayhem.strijar/firmware/baseband/dmr/voice_output.cpp),
[proc_dmr_voice.cpp](../portapack-mayhem.strijar/firmware/baseband/proc_dmr_voice.cpp),
[rx_thread.cpp](../portapack-mayhem.strijar/firmware/baseband/dmr/rx_thread.cpp),
[voice_pcm.hpp](../portapack-mayhem.strijar/firmware/baseband/dmr/voice_pcm.hpp),
[call_info.cpp](../portapack-mayhem.strijar/firmware/baseband/dmr/call_info.cpp).
Регистры/clock/pinout не менялись; resident DMA lifecycle и память остаются PortaOS.
Вместо ChibiOS используются PendSV и foreground polling. GUI пока публикует
signalling периодически, без досрочного Mayhem audio_active event.

Следующий минимальный шаг: аппаратный RX с реальной DMR-передачей и один
Stop/restart; проверить звук, ID/CC, L/U и отсутствие -51. Это первая аппаратная
проверка данного переноса, не повтор codec self-test. Исправление симптомов,
устойчивость realtime и необходимость последующих изменений не подтверждены.


## 2026-12-02 — звук подтверждён; audio IRQ перенесён из XIP в RAM

Владелец проверил предыдущий перенос: звук появился, но прерывается,
U растёт несколько раз в секунду, RX/Copy 2982/315 us. Оба Drop B/C равны 0.
Это подтверждение live voice, но не устойчивого аудио. RX/Copy содержит
максимумы с начала RX, а не среднюю загрузку. Отсутствие Drop не доказывает
полноту AMBE, а U фиксирует опустошение ранее играющего PCM ring.

Найдено отличие от Mayhem: resident audio_dma_irq и RxAudio::consume
исполнялись из SPI Flash (0x14002574/0x14001a64). В Mayhem DMR baseband,
включая interpolation/IRQ, загружается в SRAM0 (shadow по 0).
Эта итерация переносит только эти два участка в уже существующий resident
RAM copy range .rx_copy; алгоритм и частоты не меняются. Обычные register/timer
helpers и общий DMA IRQ dispatcher пока остаются в XIP. Это устранение
конкретного отличия размещения, не доказанный диагноз причины U.

Теперь consume находится по 0x2000e120, audio_dma_irq по 0x2000e244.
Startup копирует весь диапазон 0x2000e110..0x2000e360 до включения IRQ,
после RAM probe; app loader эту RAM не переиспользует. MSP остаётся
0x2000f000..0x20010000, запас между bss и MSP — 2640 B.
Дополнительный resident RAM расход 576 B. Регистры, DMA descriptors,
приоритеты IRQ, PCM ring и payload не менялись.

Проверки: новый check_dual_core отклонил предыдущий ELF за XIP audio IRQ;
после переноса проверяет размещение IRQ/interpolation, LMA/copy bounds и
прежний запрет Flash calls внутри самого portaos_rx_copy. Все linker ASSERT
и image/app checks пройдены. QEMU decoder --skip-fixtures: PCM прежний,
soft flush, starvation, IRQ lifecycle и Stop/restart проходят. QEMU не
воспроизводит задержки SPIFI на реальном LPC4320, снижение U не подтверждено.

Сборка:
```sh
cmake --build build --target images -j 4
python3.11 apps/dmr_voice/build.py
python3.11 apps/hello/build.py
```
Программная проверка, уже выполнена:
```sh
PATH=/tmp/portaos-qemu/build:$PATH python3.11 tools/test_dmr_decoder.py --skip-fixtures
```
Ручная загрузка владельцем из проверенной USB-прошивки HackRF в RAM:
```sh
hackrf_spiflash -w build/portaos.bin
```
Затем перезапуск, заменить dmr_voice.app и hello.app на SD из build/apps
(изменился firmware build ID). BIN остаётся XIP SPI Flash, не DFU RAM.
Агент аппаратную загрузку не выполнял, TX не включал.

Размеры: portaos.bin 138528 B; portaos.elf 200612 B; portaos_m4.elf 28296 B;
dmr.elf 42912 B; dsp.elf 105096 B; dmr_voice.app 82500 B; hello.app 1524 B.

| Банк/образ | Секции, байты |
|---|---|
| Flash M4 0x14000000 | vectors/text/build_id/exidx 320/10524/36/8; полный LMA 11720/16384 |
| Flash M0 0x14004000 | vectors/text/build_id/exidx/init_array 192/121816/36/8/4; полный LMA 122144 |
| SRAM0 0x10000000 | boot ramfunc 220 временно; DSP .code 77944/98304 |
| SRAM1 0x10080000 | DSP .data/.bss 520/28488; свободно 3760; PSP 8192 по 0x10088000 |
| AHB0 0x20000000 | M0 .data/.bss/heap/MSP 88/4144/16384/8192 |
| AHB1 0x20008000 | UI .code 3924; .data/.bss 0 |
| ETB 0x2000c000 | M0 app stack 8192 |
| ETB 0x2000e000 | IPC <=256; M4 .data/.rx_copy/.bss/MSP 16/592/592/4096 |

Изменены: platform/lpc4320/{audio_m4.cpp,m4.ld}, tools/check_dual_core.py,
README.md, TODO.md, TODO_DMR.md, apps/dmr_voice/DMR_PIPELINE.md.
C++ оформлен semantic-c-cpp-spacing после clang-format17.
Submodules не изменялись, commit/push нет.
Reference: [Mayhem audio IRQ](../portapack-mayhem.strijar/firmware/baseband/dmr/voice_output.cpp),
[Mayhem DMR linker](../portapack-mayhem.strijar/firmware/baseband/vocoder/dmr_voice.ld),
[PortaOS startup](platform/lpc4320/startup.S), [resident linker](platform/lpc4320/m4.ld).

Следующий минимальный шаг: на новой сборке одна непрерывная передача;
сравнить прерывания звука, скорость роста U и RX/Copy при Drop B/C=0.
Не считать аппаратную проблему исправленной до результата владельца.


## 2026-12-02 — U +20 за 10 s; отдельная проверка периода GUI

Владелец сообщил после переноса audio IRQ в RAM: U вырос на 20 за 10 секунд,
звук прерывается примерно дважды в секунду. Устойчивое аудио не достигнуто;
нельзя утверждать, что перенос IRQ устранил причину. Ранее Drop B/C были 0.

Частота симптома совпадает с периодом GUI status (600 IQ blocks, около 0.5 s).
Это корреляция, не доказательство причинности. Подготовлен отдельный
`build/apps/dmr_voice_slow_status.app`: первая публикация остаётся немедленной,
последующие GUI updates идут через 6000 blocks (около 5 s без потерь).
M4 signalling по-прежнему публикуется раз в 600 blocks. Таким образом,
изменяется только частота перерисовки M0, не RX/audio pipeline.

Сборка:
```sh
python3.11 apps/dmr_voice/build.py --slow-status
```
Обычная команда без параметра сохраняет период 0.5 s и имя dmr_voice.app.
Для сравнения создаётся отдельный каталог build/apps/dmr_voice_slow_status;
обычные ELF/app не заменены. Байт-в-байт проверено совпадение dsp-code.bin
(77944 B, SHA256 8d3d2d7c762ed93d228c8ab851782367e4c1b0cebc8a2a51a20db9015b659816)
и dsp-data.bin (520 B) с обычным приложением. Image/import/build-ID checks
и существующий host GUI test пройдены. Codec/IRQ проверки повторно не запускались.

Загрузка: владельцу достаточно скопировать dmr_voice_slow_status.app на SD
рядом с обычным приложением и выбрать его в launcher. SPI Flash перепрошивать
не нужно: используется предыдущая собранная firmware с audio IRQ в RAM.
Агент SD/Flash не записывал. Это временный вариант для сравнения, не заявленное
исправление и не возвращение встроенного Test.

Размеры сравниваемого варианта: .app 82508 B, GUI ELF 42920 B, DSP ELF 105096 B.
Обычный .app остаётся 82500 B. Resident BIN/ELF не менялись:
portaos.bin 138528 B, portaos.elf 200612 B, portaos_m4.elf 28296 B.

| Банк/образ | Секции, байты |
|---|---|
| AHB1 UI | .code 3932 (обычная 3924); .data/.bss 0 |
| SRAM0 DSP | .code 77944/98304, без изменений |
| SRAM1 DSP | .data/.bss 520/28488; PSP 8192, без изменений |
| Flash M4 | vectors/text/build_id/exidx 320/10524/36/8; LMA 11720, без изменений |
| Flash M0 | vectors/text/build_id/exidx/init_array 192/121816/36/8/4; LMA 122144, без изменений |
| AHB0 M0 | .data/.bss/heap/MSP 88/4144/16384/8192, без изменений |
| ETB | app stack 8192; IPC <=256; M4 .data/.rx_copy/.bss/MSP 16/592/592/4096, без изменений |

Изменены: apps/dmr_voice/{main.cpp,build.py}, TODO.md, TODO_DMR.md, README.md.
C++ — semantic-c-cpp-spacing после clang-format17. Submodules не менялись.
Аппаратные регистры/clock/pinout не менялись. Reference для сравнения поведения:
[Mayhem status](../portapack-mayhem.strijar/firmware/baseband/proc_dmr_voice.cpp),
[Mayhem audio rate](../portapack-mayhem.strijar/firmware/application/audio.cpp),
[PortaOS GUI pump](system/sd_browser.cpp).

Следующий минимальный шаг — непрерывная передача 15–20 s в slow-status app.
Сравнить частоту слышимых обрывов и прирост U. Если обрывы остаются около 2/s,
периодическая перерисовка не объясняет их частоту; если следуют за обновлением
раз в 5 s, это свидетельство влияния GUI/shared resources, но ещё не локализация
конкретной шины или функции. Дополнительно запрошен прирост A за 10 s:
при 24 kHz и 32 stereo words/block ожидается примерно 7500 блоков.
Новые аппаратные результаты пока не получены; причина underrun не доказана.


## 2026-12-02 — убраны live counters, CC/ID только при изменении

Владелец подтвердил: слышимый обрыв совпадает с обновлением счётчиков.
По его указанию из рабочего GUI удалены IQ/L, Drop B/C, B/P, A/U и RX/Copy.
Остались CC и source/destination IDs; set_text вызывается только при изменении
CC, достоверности IDs либо самих достоверных IDs. Изменения счётчиков, фазы
и скрытых недостоверных IDs не вызывают перерисовку. При утрате достоверности
показывается `LC IDs: ?`, при неизвестном CC — `CC ?`.
Volume снова остаётся подписью громкости. Сообщения Start/Stop/error/fatal
сохранены. Периодического таймера GUI status больше нет. M4 metadata продолжает
публиковаться с прежней частотой; GUI отображает изменение при получении нового
snapshot. DSP, IRQ, ABI, firmware и диагностические поля IPC не менялись.

Временный --slow-status и macro удалены, отдельный deployable
build/apps/dmr_voice_slow_status.app удалён. Старый вариант на SD, если он там
есть, владелец может удалить. Обычный build снова выпускает только dmr_voice.app.

Сборка:
```sh
python3.11 apps/dmr_voice/build.py
```
Проверено: imports/container/build ID, существующие GUI lifecycle cases плюс
новый сценарий с подсчётом реальных DisplayOutput::flush: меняющиеся counters
и скрытые IDs не вызывают flush, изменения видимого CC/ID/validity вызывают.
Host dmr_gui_start проходит (9 сценариев). dsp-code.bin и dsp-data.bin побайтно
совпадают с предыдущей сборкой; QEMU codec/DMA повторно не запускались.
```sh
cmake --build build/host --target test_dmr_gui -j 4
ctest --test-dir build/host -R dmr_gui_start --output-on-failure
```
Загрузка: заменить на SD только build/apps/dmr_voice.app. Перепрошивка Flash
и обновление hello не нужны; build ID firmware прежний. Агент SD/Flash не
записывал. Стабильный звук после этого изменения пока не подтверждён владельцем.

Размеры: dmr_voice.app 82184 B (−316 B от обычного предыдущего), dmr.elf 42340 B,
dsp.elf 105096 B. Resident без изменений: portaos.bin 138528 B,
portaos.elf 200612 B, portaos_m4.elf 28296 B; hello.app 1524 B.

| Банк/образ | Секции, байты |
|---|---|
| AHB1 UI | .code 3608 (ранее 3924); .data/.bss 0 |
| SRAM0 DSP | .code 77944/98304; boot ramfunc 220 временно, без изменений |
| SRAM1 DSP | .data/.bss 520/28488; PSP 8192, без изменений |
| Flash M4 | vectors/text/build_id/exidx 320/10524/36/8; LMA 11720, без изменений |
| Flash M0 | vectors/text/build_id/exidx/init_array 192/121816/36/8/4; LMA 122144, без изменений |
| AHB0 M0 | .data/.bss/heap/MSP 88/4144/16384/8192, без изменений |
| ETB | app stack 8192; IPC <=256; M4 .data/.rx_copy/.bss/MSP 16/592/592/4096, без изменений |

Изменены: apps/dmr_voice/{main.cpp,build.py,DMR_PIPELINE.md},
tools/test_dmr_gui.cpp, README.md, TODO.md, TODO_DMR.md.
C++ оформлен semantic-c-cpp-spacing после clang-format17.
Lacon/submodules не менялись, commit/push нет. Аппаратных решений эта итерация
не меняет. Локальные reference: [Lacon label](lacon/src/widgets/label.cpp),
[Mayhem status](../portapack-mayhem.strijar/firmware/baseband/proc_dmr_voice.cpp).
Следующий минимальный шаг — обычный приём с новым .app. Периодический источник
перерисовки устранён; возможный одиночный обрыв при реальном изменении CC/ID
или другом действии GUI этим изменением не исключён.


## 2026-12-02 — рабочий DMR Voice подтверждён владельцем

После удаления периодической перерисовки счётчиков владелец сообщил:
«Отлично — починилось» и поручил закоммитить рабочий вариант.
Зафиксировано аппаратное подтверждение устранения наблюдавшихся прерываний
звука. CC/ID обновляются только при изменении отображаемых значений.
Подтверждение относится к проверенному владельцем приёму; отдельные длительные,
нагрузочные или новые Stop/restart проверки в этой итерации не заявляются.

В коммит включены накопленные изменения переноса pipeline Mayhem, mono8k PCM,
interpolation в RAM IRQ, удаления встроенного Test, GUI и программных проверок.
Сейчас изменена только документация о результате владельца; рабочие исходники
прошивки и приложения не менялись, пересборка и повторные тесты не требуются.
Submodules не изменялись. Push не запрошен и не выполняется.
Следующий шаг — дальнейшие улучшения от этого подтверждённого рабочего состояния
по следующему указанию владельца.


## 2026-12-02 — удалён подмодуль HackRF, бинарное поведение сохранено

По указанию владельца проверены реальные compiler dependencies и удалена
внешняя зависимость hackrf вместе с требованием вложенного libopencm3.
Использовались только sgpio.c, gpio_lpc.c и 11 заголовков (7 HackRF + 4
libopencm3), всего 114460 B исходного C/H. В linked image используются
sgpio_config, sgpio_set_slice_mode, sgpio_configure, stream enable/disable,
set_mixer_invert и gpio_write. detected_platform остаётся фиксированным
PortaOS pre-r6 адаптером. Библиотека libopencm3 не собиралась и не собирается.

Все 13 файлов скопированы без изменения байтов в third_party/hackrf_rx;
сохранены notices, GPL2/LGPL3/GPL3, исходные ревизии и SHA256 manifest.
Не импортированы USB/TX, board startup, CPLD/Flash programmers и прочие
аппаратные подсистемы. Полные необходимые заголовки оставлены без урезания,
чтобы не менять уже проверенный драйвер. CMake target теперь sgpio_rx_m4;
oracle test_rx_dma использует те же локальные исходники/заголовки.

Gitlink hackrf, запись .gitmodules и рабочая копия подмодуля удалены.
.gitmodules теперь содержит только lacon; Lacon не изменялся.
Git objects прежнего подмодуля в .git/modules не вычищались: это локальная
история, не зависимость сборки и не часть дерева исходников.

Проверки после удаления checkout:
```sh
cmake --build build --target images --clean-first -j 4
PATH=/tmp/portaos-qemu/build:$PATH python3.11 tools/test_rx_dma.py
```
Чистая сборка и image/linker ASSERT прошли. QEMU: SGPIO clock/reset/pinmux,
slices/start/stop, RX DMA backlog/torn-copy/error, PendSV preemption/FPU,
cancel/lifetime/restart и изоляция audio channel прошли.
13 SHA256 совпадают с исходными файлами. Все allocated file-backed sections
обоих ELF, включая build ID, совпадают с предыдущими. portaos.bin побайтно
идентичен: SHA256 a403e03edb8f2f215a9a02dac44f306e55cb8f1767066ffaf417b8674ad5dc90.
Код приложения не менялся; повтор codec/GUI тестов и аппаратного приёма не нужен.

Размеры прежние: portaos.bin 138528 B; portaos.elf 200612 B;
portaos_m4.elf 28296 B; dmr_voice.app 82184 B; dmr.elf 42340 B;
dsp.elf 105096 B; hello.app 1524 B.

| Банк/образ | Секции, байты (без изменений) |
|---|---|
| Flash M4 | vectors/text/build_id/exidx 320/10524/36/8; LMA 11720/16384 |
| Flash M0 | vectors/text/build_id/exidx/init_array 192/121816/36/8/4; LMA 122144 |
| SRAM0 | boot ramfunc 220 временно; DSP .code 77944/98304 |
| SRAM1 | DSP .data/.bss 520/28488; PSP 8192 |
| AHB0 | M0 .data/.bss/heap/MSP 88/4144/16384/8192 |
| AHB1 | DMR UI .code 3608; .data/.bss 0 |
| ETB | app stack 8192; IPC <=256; M4 .data/.rx_copy/.bss/MSP 16/592/592/4096 |

Для обычной сборки: cmake --build build --target images -j 4;
приложения при необходимости собираются python3.11 apps/dmr_voice/build.py
и python3.11 apps/hello/build.py. В этой итерации загрузка на железо не нужна:
образ и build ID прежние, существующие apps совместимы. Если нужна загрузка
на другое устройство, прежний ручной маршрут из HackRF USB firmware в RAM:
```sh
hackrf_spiflash -w build/portaos.bin
```
Это внешний инструмент загрузки, а не зависимость исходников PortaOS.
Агент SD/Flash/CPLD не записывал, RF TX не включал.

Изменены: .gitmodules, удалён gitlink hackrf, CMakeLists.txt,
tools/test_rx_dma.py, README.md, TODO.md, TODO_DMR.md,
apps/dmr_voice/SOURCES.md; добавлен third_party/hackrf_rx (13 исходных файлов,
3 файла лицензий, README.md и manifest.json). C++ не менялся; upstream C/H
не переформатировались для сохранения их точной копии.
Reference: [локальный драйвер](third_party/hackrf_rx/common/sgpio.c),
[GPIO](third_party/hackrf_rx/common/gpio_lpc.c),
[Mayhem SGPIO](../portapack-mayhem.strijar/firmware/common/baseband_sgpio.cpp).
Новых аппаратных решений нет. По дополнительному указанию владельца изменения
фиксируются отдельным коммитом; push не запрошен. Следующий шаг — дальнейшие
улучшения от рабочего состояния без внешней зависимости HackRF.


## 2026-12-02 — блочный курсор частоты DMR Voice

По примеру lacon/examples/spinbox/main.cpp::field стиль применён к
Part::Cursor/State::Default: непрозрачный фон (BgOpacity=255), светлый блок
и тёмная цифра. Цвета переиспользуют общий styles.focus темы Brass
(BgColor #ffd18b, TextColor #131e35); отдельные цвета/стили не дублируются.
Прежняя подсветка всего Spinbox через Part::Main/Focused снята, обычный фон
поля остаётся styles.row. Частота, шаг, управление, CC/ID и DSP не менялись.

Изменён apps/dmr_voice/main.cpp (две строки настройки стиля), README.md,
TODO.md и TODO_DMR.md. C++ проверен по semantic-c-cpp-spacing после clang-format17;
дополнительные пустые строки внутри единой цепочки настройки не нужны.
Lacon уже обновлён владельцем до 7d8de295cb86d6ed8cb1440780f9f1427827773c;
агент его исходники и gitlink не менял. Неотслеживаемый lacon/build не затрагивался.
Новые тесты для изменения стиля не добавлялись; существующий GUI test прошёл.
Сборка images и проверки imports/container/build ID прошли. При пересборке
в M0 вошёл обновлённый Lacon: .text вырос на 1016 B, build ID изменился.
Приложения пересобраны после firmware, включая hello. Codec/DMA повторно не тестировались.

Сборка:
```sh
cmake --build build --target images -j 4
python3.11 apps/dmr_voice/build.py
python3.11 apps/hello/build.py
```
Проверка:
```sh
cmake --build build/host --target test_dmr_gui -j 4
ctest --test-dir build/host -R dmr_gui_start --output-on-failure
```
Установка владельцем из проверенной HackRF USB firmware в RAM:
```sh
hackrf_spiflash -w build/portaos.bin
```
Затем перезапуск и замена dmr_voice.app и hello.app на SD из build/apps.
Новый build ID требует согласованного комплекта; один новый .app со старой
firmware не подходит. BIN — XIP SPI Flash, не DFU RAM. Агент Flash/SD не записывал.

Размеры: portaos.bin 139544 B; portaos.elf 204900 B; portaos_m4.elf 28296 B;
dmr_voice.app 82216 B; dmr.elf 42652 B; dsp.elf 105096 B; hello.app 1524 B.

| Банк/образ | Секции, байты |
|---|---|
| Flash M0 | vectors/text/build_id/exidx/init_array 192/122832/36/8/4; LMA 123160 |
| Flash M4 | vectors/text/build_id/exidx 320/10524/36/8; LMA 11720/16384 |
| SRAM0 | boot ramfunc 220 временно; DSP .code 77944/98304 |
| SRAM1 | DSP .data/.bss 520/28488; PSP 8192 |
| AHB0 | M0 .data/.bss/heap/MSP 88/4144/16384/8192 |
| AHB1 | DMR UI .code 3640; .data/.bss 0 |
| ETB | app stack 8192; IPC <=256; M4 .data/.rx_copy/.bss/MSP 16/592/592/4096 |

Reference: [Spinbox example](lacon/examples/spinbox/main.cpp),
[cursor rendering](lacon/src/widgets/textarea.cpp), [Brass theme](system/theme.cpp).
Аппаратные регистры/clock/pinout не менялись. Внешний вид на устройстве ещё не
подтверждён; следующий минимальный шаг — посмотреть выделение разряда при обычном
изменении частоты. Специальный повторный RF/audio тест для стиля не запрашивается.
Коммит и push этой итерацией не выполнялись.


## 2026-12-02 — RX при входе и частота на лету без Stop

По указанию владельца DMR запускает RX автоматически после первого GUI pump
и успешной подготовки codec. Начальная частота остаётся 433.500000 MHz.
Изменение Spinbox применяется автоматически; ручной Stop перед настройкой
не нужен, успешный retune не вызывает dsp_stop/dsp_start и не переинициализирует
DMA. Кнопки RX/Stop/Exit оставлены: Stop останавливает явно, RX возобновляет;
RX при работающем приёме также не перезапускает поток.

RF сохраняет существующий план двух LO и Fs/4 offset, LNA24/VGA32, 100..1000 MHz.
prepare_rx и retune_rx используют общий расчёт/запись RFFC5072/MAX2837.
Live retune не трогает ADC/sample clocks/SGPIO; MAX временно переводится в
standby при записи PLL, затем возвращается в RX. GPIO Q_INVERT и low-band path
сохраняются. RF failure не выключает clocks под работающим DMA: GUI сначала
паркует M4 через штатный Stop.

GUI mute → RF retune → M0 configure sequence → M4 reset ACK → восстановление
громкости. RX owner сбрасывает PHY/AMBE/PCM/CC/ID, сохраняет FIR и пропускает
20 ms IQ, как Mayhem DmrVoiceConfigure. Пустой signalling опубликован до ACK;
старый декодируемый кадр не проходит epoch check. Ожидание ACK ограничено 100 ms.
Это ACK сброса, не PLL-lock/DMR-lock. При ошибке RF или ACK — mute и штатный Stop
с сообщением RX tune. Между частотами допустима пауза на настройку/синхронизацию
и 80 ms PCM prebuffer, без остановки DMA.

Начальный Start ACK может предшествовать готовности RX. Ранний ввод сохраняет
последнюю частоту до первого IQ block. Несколько изменений до обработки
объединяются в последнее. При явном Stop изменение поля не включает приём.
CC/ID по-прежнему обновляются только при изменениях, счётчики не возвращались.

ABI 2 / контейнер v2 сохранены, добавлены callbacks в конце Context/DspContext.
ARM sizeof: Context 56 B, DspContext 68 B, CoreLink 180/256 B. Configure request
и ACK сбрасываются на Start; остановка/владение памятью не менялись.

Проверки:
- Сборка images/dmr/hello, linker ASSERT, M0/M4 ISA/startup/banks, imports и build ID.
- Host GUI: 13 сценариев, включая автозапуск, early Exit, live retune без Stop/Start,
  несколько изменений/одно применение, одинаковую частоту, RF/ACK ошибки,
  ручной Stop/новый RX и изменение во время первоначального запуска.
- Host MAX2837/RFFC5072: PLL/gain/order/failure checks прошли (3/3 ctest вместе с GUI).
- Cortex-M4 QEMU: retune во время декодирования старого кадра; старые queued/PCM
  данные отбрасываются, ACK публикуется с пустым signalling, повторный fixture
  декодируется в той же RX/audio-сессии. Raw PCM reference и stereo hash прежние.
- Реальные PLL settling, RF перестройка и ACK timing на устройстве ещё не проверены.
  M0 timeout/error реакции в GUI проверены mock callback, QEMU проверяет M4 reset.

Сборка:
```sh
cmake --build build --target images -j 4
python3.11 apps/dmr_voice/build.py
python3.11 apps/hello/build.py
```
Проверки, уже выполненные:
```sh
cmake --build build/host --target test_dmr_gui test_max2837 test_rffc5072 -j 4
ctest --test-dir build/host -R 'dmr_gui_start|max2837|rffc5072' --output-on-failure
PATH=/tmp/portaos-qemu/build:$PATH python3.11 tools/test_dmr_decoder.py --skip-fixtures
```
Установка владельцем из проверенной HackRF USB firmware в RAM:
```sh
hackrf_spiflash -w build/portaos.bin
```
Перезапуск и замена dmr_voice.app и hello.app на SD из build/apps обязательны:
новые callbacks и build ID требуют согласованного комплекта. BIN остаётся XIP
SPI Flash, не DFU RAM. Агент Flash/SD/CPLD не записывал, RF TX не включал.

Размеры: portaos.bin 139888 B; portaos.elf 205280 B; portaos_m4.elf 28516 B;
dmr_voice.app 82720 B; dmr.elf 43120 B; dsp.elf 105248 B; hello.app 1524 B.

| Банк/образ | Секции, байты |
|---|---|
| Flash M4 | vectors/text/build_id/exidx 320/10580/36/8; LMA 11776/16384 |
| Flash M0 | vectors/text/build_id/exidx/init_array 192/123172/36/8/4; LMA 123504 |
| SRAM0 | boot ramfunc 220 временно; DSP .code 78144/98304 |
| SRAM1 | DSP .data/.bss 520/28488; свободно 3760; PSP 8192 |
| AHB0 | M0 .data/.bss/heap/MSP 88/4144/16384/8192 |
| AHB1 | DMR UI .code 3944; .data/.bss 0 |
| ETB | app stack 8192; IPC 180/256; M4 .data/.rx_copy/.bss/MSP 16/592/592/4096 |

Изменены для этой задачи: apps/dmr_voice/{main.cpp,live_rx.cpp,pipeline.cpp,
pipeline.hpp,CONTAINER.md,DMR_PIPELINE.md}, boards/h4m/{rf_bus.cpp,rf_bus.hpp,
max2837.hpp,rffc5072.hpp}, platform/lpc4320/{platform_m0.cpp,boot_m4.cpp,
core_link.hpp,m4_payload.hpp}, system/{app_abi.hpp,dsp_abi.hpp,sd_browser.cpp},
tools/{test_dmr_gui.cpp,test_dmr_decoder.py}, tools/dmr_oracle/live_rx.cpp,
README.md, TODO.md, TODO_DMR.md. Предыдущий стиль блочного курсора остаётся
в рабочем дереве. semantic-c-cpp-spacing выполнен после clang-format17.
Lacon/submodules не менялись, commit/push не выполнялись.

Reference: [Mayhem UI/retune](../portapack-mayhem.strijar/firmware/application/external/dmr_voice/ui_dmr_voice.cpp),
[Mayhem Configure/settling](../portapack-mayhem.strijar/firmware/baseband/proc_dmr_voice.cpp),
[существующий RF plan](boards/h4m/rf_bus.cpp),
[MAX2837](boards/h4m/max2837.cpp), [RFFC5072](boards/h4m/rffc5072.cpp).
Следующий минимальный шаг: открыть DMR (RX должен начаться сам), поменять частоту
во время приёма и вернуться на передающую станцию; проверить новый CC/ID/звук,
затем один Stop/RX. Аппаратный результат этого изменения ещё не подтверждён.


## 2026-12-02 — компактный экран DMR Voice

Удалены кнопки RX/Stop, заголовок DMR Voice и постоянные подписи кодека/audio.
Верхняя строка: `RX MHz:` слева, поле частоты справа; высота поля равна
Font::line_height(), блочный курсор сохранён. Ниже CC/ID, громкость и Exit.
Автозапуск RX и live retune сохранены; Exit останавливает/паркует M4 через
launcher. Ошибки, включая fatal snapshot, выводятся в общей области статуса.
После ошибки повторный запуск выполняется выходом и входом в приложение.

Изменены в этой итерации: apps/dmr_voice/main.cpp, tools/test_dmr_gui.cpp,
apps/dmr_voice/CONTAINER.md, README.md, TODO.md, TODO_DMR.md.
C++: clang-format и последующая проверка semantic-c-cpp-spacing.
Lacon и аппаратный/DSP код этой итерацией не изменены.

Сборка и адаптированная существующая GUI-проверка прошли:
```sh
python3.11 apps/dmr_voice/build.py
cmake --build build/host --target test_dmr_gui -j4
ctest --test-dir build/host -R dmr_gui_start --output-on-failure
```
Проверены 13 сценариев автозапуска/ошибок/live retune, отсутствие лишних redraw,
высота поля по метрике шрифта и единственная кнопка Exit. Повторять DSP/RF
проверки для этой правки не потребовалось. На устройстве новая компоновка
не проверена; следующий минимальный шаг — посмотреть её при обычном запуске.

Размеры: dmr_voice.app 81924 B (−796 B), dmr.elf 42152 B; dsp.elf 105248 B.
Resident без изменений: portaos.bin 139888 B, portaos.elf 205280 B,
portaos_m4.elf 28516 B, hello.app 1524 B.

| Банк/образ | Секции, байты |
|---|---|
| Flash M4 | vectors/text/build_id/exidx 320/10580/36/8; LMA 11776/16384 |
| Flash M0 | vectors/text/build_id/exidx/init_array 192/123172/36/8/4; LMA 123504 |
| SRAM0 | boot ramfunc 220 временно; DSP .code 78144/98304 |
| SRAM1 | DSP .data/.bss 520/28488; свободно 3760; PSP 8192 |
| AHB0 | M0 .data/.bss/heap/MSP 88/4144/16384/8192 |
| AHB1 | DMR UI .code 3148; .data/.bss 0 |
| ETB | app stack 8192; IPC 180/256; M4 .data/.rx_copy/.bss/MSP 16/592/592/4096 |

Установка: заменить build/apps/dmr_voice.app на SD вручную. Если предыдущая
версия resident с live retune ещё не установлена, нужен согласованный комплект:
```sh
cmake --build build --target images -j4
python3.11 apps/dmr_voice/build.py
python3.11 apps/hello/build.py
hackrf_spiflash -w build/portaos.bin
```
Последнюю команду выполняет владелец из проверенной HackRF USB firmware в RAM,
затем заменяет оба .app на SD. XIP BIN не предназначен для DFU RAM загрузки.
Запись Flash/SD/CPLD, RF TX, commit/push не выполнялись.

Reference: [Lacon Spinbox](lacon/examples/spinbox/main.cpp),
[Textarea/font geometry](lacon/src/widgets/textarea.cpp),
[Mayhem DMR lifecycle](../portapack-mayhem.strijar/firmware/application/external/dmr_voice/ui_dmr_voice.cpp).
Новых аппаратных решений здесь нет.


## 2026-12-02 — Volume под частотой

Под меткой RX MHz: размещена статическая метка Volume без числового значения.
Слайдер под полем частоты: x=88, ширина 144, высота Font::line_height();
между строками 12 px. CC/ID сдвинуты ниже. Callback громкости теперь только
применяет значение к аудио, не обновляя подпись. Автозапуск/retune не изменены.

Изменены apps/dmr_voice/main.cpp, tools/test_dmr_gui.cpp (ожидаемая подпись),
README.md, TODO.md, TODO_DMR.md. clang-format и проверка semantic-c-cpp-spacing
выполнены. Сборка приложения и существующая GUI-проверка прошли:
```sh
python3.11 apps/dmr_voice/build.py
cmake --build build/host --target test_dmr_gui -j4
ctest --test-dir build/host -R dmr_gui_start --output-on-failure
```
Размер dmr_voice.app 81856 B; dmr.elf 42068 B; AHB1 .code 3080 B,
.data/.bss 0. Остальные банки и образы без изменений относительно таблицы
предыдущей итерации: DSP .code/.data/.bss 78144/520/28488 B,
dsp.elf 105248 B; portaos.bin 139888 B; M0/M4 ELF 205280/28516 B.

Установка — вручную заменить build/apps/dmr_voice.app на SD; resident с live
retune остаётся прежним, перепрошивка для этой правки не нужна. Команды установки
согласованного resident при необходимости приведены в предыдущем разделе.
На железе эта компоновка не проверена; следующий шаг — обычный просмотр экрана.
Аппаратный код и Lacon не менялись, commit/push не выполнялись.
Reference: [Lacon Slider](lacon/src/widgets/slider.cpp),
[Mayhem DMR UI](../portapack-mayhem.strijar/firmware/application/external/dmr_voice/ui_dmr_voice.cpp).


## 2026-12-02 — видимый бегунок громкости без фокуса

Для Part::Knob/Default использован общий светлый styles.focus (#ffd18b).
При фокусе остаётся тёмный styles.button: бегунок контрастирует со светлым
фоном активного слайдера. Новые стили и изменения Lacon не потребовались.
Изменены apps/dmr_voice/main.cpp, README.md, TODO.md, TODO_DMR.md.
clang-format и проверка semantic-c-cpp-spacing выполнены.

Сборка `python3.11 apps/dmr_voice/build.py` прошла, imports/build ID проверены.
Для изменения цвета повторные DSP/GUI тесты не запускались. На устройстве
цвет ещё не проверен; следующий шаг — посмотреть бегунок при смене фокуса.
Установка: вручную заменить build/apps/dmr_voice.app на SD, без перепрошивки.

dmr_voice.app 81872 B; dmr.elf 42084 B; AHB1 .code 3096 B, .data/.bss 0.
Остальные банки без изменений (таблица выше): DSP .code/.data/.bss
78144/520/28488 B; dsp.elf 105248 B; portaos.bin 139888 B;
M0/M4 ELF 205280/28516 B. Аппаратных изменений нет.
Reference: [Lacon Slider](lacon/src/widgets/slider.cpp),
[общая палитра](system/theme.cpp). Commit/push не выполнялись.


## 2026-12-02 — исправлена прозрачность бегунка

Владелец сообщил: предыдущая смена цвета не дала результата. Причина:
styles.focus задаёт BgColor, но не BgOpacity; у Part::Knob фон оставался
прозрачным. Добавлен локальный BgOpacity=255 для Knob/Default.
Host GUI воспроизвёл ошибку проверкой реального RGB565 пикселя в центре
бегунка до исправления. После исправления проверены светлый бегунок без
фокуса, тёмный при фокусе и возврат светлого после потери фокуса.
Все существующие сценарии GUI также прошли. На железе исправление ещё
не подтверждено; следующий шаг — посмотреть бегунок после замены приложения.

Изменены apps/dmr_voice/main.cpp, tools/test_dmr_gui.cpp, README.md, TODO.md,
TODO_DMR.md. clang-format и проверка semantic-c-cpp-spacing выполнены.
Сборка и проверки:
```sh
python3.11 apps/dmr_voice/build.py
cmake --build build/host --target test_dmr_gui -j4
ctest --test-dir build/host -R dmr_gui_start --output-on-failure
```
Установка: вручную заменить build/apps/dmr_voice.app на SD, без перепрошивки.
Размер app 81896 B, GUI ELF 42108 B; AHB1 .code 3120 B, .data/.bss 0.
Остальные банки без изменений относительно таблицы компактного экрана выше:
DSP .code/.data/.bss 78144/520/28488 B, DSP ELF 105248 B;
portaos.bin 139888 B, M0/M4 ELF 205280/28516 B.
Reference: [отрисовка частей Lacon](lacon/src/core/object_draw.cpp),
[значения стилей по умолчанию](lacon/src/core/style.cpp),
[Slider](lacon/src/widgets/slider.cpp). Lacon и аппаратный код не изменены.
Commit/push не выполнялись.


## 2026-12-02 — скруглённый Slider по примеру Lacon

Перенесена геометрия decorate() из lacon/examples/slider/main.cpp:
Radius=coord_max и BgOpacity=255 у Main/Indicator/Knob, padding бегунка 5 px
со всех сторон. Размер дорожки и выравнивание по полю частоты сохранены;
круглый бегунок выступает за дорожку, как в примере. Цвета из текущих общих
стилей Brass: row — дорожка, pressed — заполнение, focus — светлый бегунок.
При фокусе дорожка светлая и бегунок тёмный (row), при нажатии бегунок pressed.
Для focused Knob используется row вместо button, чтобы Radius=0 из button
не отменял скругление. Lacon не изменён.

Изменены apps/dmr_voice/main.cpp, README.md, TODO.md, TODO_DMR.md.
clang-format и semantic-c-cpp-spacing проверены. Сборка и существующая GUI
проверка, включая видимость бегунка при смене фокуса, прошли:
```sh
python3.11 apps/dmr_voice/build.py
cmake --build build/host --target test_dmr_gui -j4
ctest --test-dir build/host -R dmr_gui_start --output-on-failure
```
Установка: вручную заменить build/apps/dmr_voice.app на SD, без перепрошивки.
Размер app 82088 B, GUI ELF 42300 B; AHB1 .code 3312 B, .data/.bss 0.
Другие банки без изменений (таблица компактного экрана выше): DSP .code/.data/
.bss 78144/520/28488 B, DSP ELF 105248 B; portaos.bin 139888 B,
M0/M4 ELF 205280/28516 B. Аппаратных изменений нет.
На устройстве новое оформление ещё не проверено; следующий шаг — просмотр
при обычном запуске. Commit/push не выполнялись.
Reference: [Slider example](lacon/examples/slider/main.cpp),
[Brass palette](system/theme.cpp), [style resolution](lacon/src/core/object_style.cpp).


## 2026-12-02 — дорожка и бегунок уменьшены вдвое

По уточнению владельца дорожка уменьшена, а не увеличена: 18 → 9 px.
Диаметр бегунка 28 → 14 px: высота дорожки 9 и суммарный padding 5 px
(2 слева/сверху, 3 справа/снизу). Слайдер центрирован по строке Volume,
ширина 144 и x=88 сохранены. Скругления и цвета без изменений.
Изменены apps/dmr_voice/main.cpp, README.md, TODO.md, TODO_DMR.md.
clang-format и semantic-c-cpp-spacing проверены.

Сборка и существующая GUI-проверка прошли:
```sh
python3.11 apps/dmr_voice/build.py
cmake --build build/host --target test_dmr_gui -j4
ctest --test-dir build/host -R dmr_gui_start --output-on-failure
```
Установка: вручную заменить build/apps/dmr_voice.app на SD, без перепрошивки.
Размер app 82120 B, GUI ELF 42332 B; AHB1 .code 3344 B, .data/.bss 0.
Другие банки без изменений относительно таблицы компактного экрана выше:
DSP .code/.data/.bss 78144/520/28488 B, DSP ELF 105248 B;
portaos.bin 139888 B, M0/M4 ELF 205280/28516 B.
Аппаратный код и Lacon не менялись. На устройстве размер ещё не проверен;
следующий шаг — просмотр при обычном запуске. Commit/push не выполнялись.
Reference: [геометрия Slider](lacon/src/widgets/slider.cpp),
[пример Slider](lacon/examples/slider/main.cpp).


## 2026-12-02 — история пяти вызовов с отложенным сдвигом

Реализованы пять отдельных строк вида `CC:0 12345 -> 323244`, новые сверху.
При первых полных CC/ID меняется только верхняя строка; нижние четыре остаются
неподвижными во время вызова. Повторные и изменившиеся статусы не вызывают
перерисовок: поздние уточнения остаются в RAM до завершения. При окончании
вызов добавляется только при отличии CC/source/destination от последней записи;
самая старая из пяти вытесняется. Неизвестные CC/ID не добавляются. История
сохраняется при retune, но живёт только до выхода из приложения, без записи SD.

M4 передаёт RxCallActive в свободном bit 4 flags. Признак берётся из существующих
selected_phase/silence_samples и сбрасывается терминатором/reset/таймаутом 0.5 s,
которые очищают PCM. Публикация signalling при изменениях выполняется сразу
после блока IQ, а не только через 0.5 s. Формат и размеры ABI/IPC не менялись.
Это активность вызова, не Mayhem audio_active (состояние очереди/PCM tail).

Выявлено при проверке: Lacon Label::set_text инвалидирует и одинаковый текст.
Добавлено сравнение до вызова, поэтому повторы не дают даже лишних flush.
Каждая строка имеет область 224×18; большой общий текстовый Label не используется.

Изменены в этой итерации: apps/dmr_voice/{main.cpp,live_rx.cpp,pipeline.cpp,
CONTAINER.md,DMR_PIPELINE.md}, system/dsp_abi.hpp, tools/test_dmr_gui.cpp,
tools/dmr_oracle/pipeline.cpp, README.md, TODO.md, TODO_DMR.md.
C++ отформатирован clang-format, затем проверен semantic-c-cpp-spacing.
Lacon не изменён; commit/push и аппаратные записи не выполнялись.

Проверено:
- Host GUI: 13 сценариев; история, повторы без flush, поздние ID, временная
  невалидность, отложенные уточнения, смена CC, переполнение пяти записей,
  вызов без ID, retune и прежние ошибки/lifecycle/видимость слайдера.
- Во время активного вызова нет LCD flush в области нижних четырёх строк.
- Cortex-M4 QEMU: активность на voice/header, сброс на terminator и timeout;
  остальные pipeline/live RX/retune/audio проверки прошли, PCM hashes прежние.
- Сборка images и app, imports/build ID и linker ASSERT прошли.
- Resident BIN SHA256 неизменен:
  `833fb1a077f2ca976d6a1f69f823b9fbfe42a096b4697036ec73cf66d533fb08`.

Команды:
```sh
cmake --build build --target images -j4
python3.11 apps/dmr_voice/build.py
cmake --build build/host --target test_dmr_gui -j4
ctest --test-dir build/host -R dmr_gui_start --output-on-failure
PATH=/tmp/portaos-qemu/build:$PATH python3.11 tools/test_dmr_decoder.py --skip-fixtures
```
Установка: вручную заменить build/apps/dmr_voice.app на SD. Перепрошивка
для этой итерации не нужна: resident BIN и build ID прежние.

Размеры: dmr_voice.app 82436 B; dmr.elf 42696 B; dsp.elf 105248 B;
portaos.bin 139888 B; portaos.elf 205280 B; portaos_m4.elf 28516 B.

| Банк/образ | Секции, байты |
|---|---|
| Flash M4 | vectors/text/build_id/exidx 320/10580/36/8; LMA 11776/16384 |
| Flash M0 | vectors/text/build_id/exidx/init_array 192/123172/36/8/4; LMA 123504 |
| SRAM0 | boot ramfunc 220 временно; DSP .code 78248/98304 |
| SRAM1 | DSP .data/.bss 520/28488; свободно 3760; PSP 8192 |
| AHB0 | M0 .data/.bss/heap/MSP 88/4144/16384/8192 |
| AHB1 | DMR UI .code 3556; .data/.bss 0 |
| ETB | app stack 8192; IPC 180/256; M4 .data/.rx_copy/.bss/MSP 16/592/592/4096 |

History занимает 96 B на M0 app stack плюс четыре обычных Label и их строки
в существующей GUI heap. Дополнительного framebuffer и очереди между ядрами нет.
Аппаратный результат ещё не подтверждён: если header пропущен, первая полная
строка появляется по embedded LC уже во время речи. Следующий минимальный
шаг — несколько разных и повторных вызовов: проверить звук в начале/конце,
отсутствие сдвига списка во время речи и порядок последних пяти записей.

Reference: [Mayhem publication](../portapack-mayhem.strijar/firmware/baseband/proc_dmr_voice.cpp),
[Mayhem lifecycle](../portapack-mayhem.strijar/firmware/baseband/dmr/voice_output.cpp),
[PortaOS CallInfo](apps/dmr_voice/call_info.cpp),
[Lacon Label](lacon/src/widgets/label.cpp). Новых аппаратных решений нет.


## 2026-12-02 — штатный выход DMR Voice возвращает 0

Обычный Exit и ранний Exit до запуска RX теперь возвращают 0 вместо 42.
Отрицательные коды ошибок сохранены. По указанию владельца загрузчик не изменён;
он по-прежнему выводит возвращённый код, теперь APP returned 0. Hello не менялся.
Владелец подтвердил предыдущую историю вызовов: «То что надо!».

Изменены apps/dmr_voice/{main.cpp,build.py,CONTAINER.md}, tools/test_dmr_gui.cpp,
TODO.md, TODO_DMR.md. C++: clang-format и проверка semantic-c-cpp-spacing.
Сборка и GUI-проверка штатного/раннего выхода и ошибочных возвратов прошли:
```sh
python3.11 apps/dmr_voice/build.py
cmake --build build/host --target test_dmr_gui -j4
ctest --test-dir build/host -R dmr_gui_start --output-on-failure
```
Установка: вручную заменить build/apps/dmr_voice.app на SD, без перепрошивки.
Размеры прежние: app 82436 B, GUI ELF 42696 B, DSP ELF 105248 B;
AHB1 .code/.data/.bss 3556/0/0 B; SRAM0 DSP .code 78248 B;
SRAM1 DSP .data/.bss 520/28488 B. Остальные банки — как в таблице истории выше.
Resident BIN 139888 B, M0/M4 ELF 205280/28516 B, без изменений.
Аппаратных решений нет; текущий контракт — system/app_abi.hpp,
обработка возврата — system/sd_browser.cpp (только прочитан).
Отдельная аппаратная проверка не требуется; следующий обычный Exit покажет 0.
На устройстве новый код выхода ещё не подтверждён. Commit/push не выполнялись.


## 2026-12-02 — очистка старых тестовых веток загрузчика

В system/main.cpp удалены альтернативные экраны bring-up (цветные полосы,
System started, input_test), измерение LCD flush и условные GUI/INPUT/SD_BROWSER
ветки. Рабочий путь всегда создаёт GUI и запускает SD browser; Display::valid
проверяется до передачи управления браузеру. В system/sd_browser.cpp удалены
ветки PORTAOS_MEMORY_DIAGNOSTICS, замеры/вывод heap/MSP/PSP, неиспользуемый
lcd_flush_cycles и fallback APP needs AHB data. Удалён SdBrowserView::memory.

В CMake убраны старые GUI/INPUT/SD_BROWSER defines и пользовательская опция
MEMORY_DIAGNOSTICS; для production явно задано 0. Отдельные host-тесты и их
runtime diagnostics остаются инструментами разработки, не частью загрузчика.
PORTAOS_APP_VERIFY сохранён: это проверка целостности приложения, не тестовый
экран. Текущее значение OFF не изменялось. Проверки bounds/build ID, контекста
CPU и обязательного park M4/остановки RF сохранены. Вывод APP returned 0 прежний.

Изменены CMakeLists.txt, system/{main.cpp,sd_browser.cpp,sd_browser_view.hpp},
tools/test_sd_browser.cpp, README.md, TODO.md, TODO_DMR.md.
C++: clang-format и последующая проверка semantic-c-cpp-spacing.
Lacon, аппаратные регистры, linker/startup и DSP не изменены.
Чужие staged удаления DMR_PIPELINE.md/speech.hpp оставлены без изменений.

Проверено: сборка images, linker ASSERT и проверка M0/M4 ISA/startup/banks/bridge;
пересборка DMR/hello с проверкой imports/build ID; host sd_browser, app_format,
app_reader, app_load — 4/4. DSP/QEMU повторно не запускался (DSP не менялся).
```sh
cmake --build build --target images -j4
python3.11 apps/dmr_voice/build.py
python3.11 apps/hello/build.py
cmake --build build/host --target test_sd_browser test_app_load test_app_reader check_app -j4
ctest --test-dir build/host -R '^(sd_browser|app_format|app_reader|app_load)$' --output-on-failure
```

Размеры: portaos.bin 139904 B; portaos.elf 205280 B; portaos_m4.elf 28516 B;
dmr_voice.app 82436 B, GUI ELF 42696 B, DSP ELF 105248 B; hello.app 1524 B.
Большинство удалённых веток уже исключались из binary; дополнительная проверка
Display::valid увеличила итоговый BIN на 16 B.

| Банк/образ | Секции, байты |
|---|---|
| Flash M4 | vectors/text/build_id/exidx 320/10580/36/8; LMA 11776/16384 |
| Flash M0 | vectors/text/build_id/exidx/init_array 192/123192/36/8/4; LMA 123520 |
| SRAM0 | boot ramfunc 220 временно; DSP .code 78248/98304 |
| SRAM1 | DSP .data/.bss 520/28488; свободно 3760; PSP 8192 |
| AHB0 | M0 .data/.bss/heap/MSP 88/4144/16384/8192 |
| AHB1 | DMR UI .code 3556; .data/.bss 0 |
| ETB | app stack 8192; IPC 180/256; M4 .data/.rx_copy/.bss/MSP 16/592/592/4096 |

Build ID M0 изменён: заменить оба .app на SD вместе с прошивкой. Установка
владельцем из проверенной HackRF USB firmware в RAM:
```sh
hackrf_spiflash -w build/portaos.bin
```
BIN остаётся XIP SPI Flash, не DFU RAM. Агент Flash/SD/CPLD не записывал.
На устройстве новая сборка не проверена; следующий минимальный шаг при обычном
обновлении — открыть DMR и выйти обратно в браузер. Отдельного аппаратного
тестового цикла для удаления выключенных веток не требуется. Commit не создан.
Reference: [текущая карта M0](platform/lpc4320/m0.ld),
[рабочий контракт app loader](storage/app_load.hpp),
[Lacon Display](lacon/src/display/display.cpp). Новых аппаратных решений нет.


## 2026-12-02 — автоматический Rescan после штатного выхода

После возврата приложения загрузчик сначала выполняет прежний teardown и
проверки DSP/CPU. Только при успешном завершении и коде 0 возвращает nullptr
как признак отсутствия ошибки. Браузер создаётся с фокусом на списке и сразу
выполняет scan: повторная инициализация SD, mount и загрузка корневого каталога.
При любом ненулевом коде показывает APP returned N с фокусом на Rescan.
Ошибки загрузки, DSP/контекста и SD не скрываются успешным кодом приложения.
Hello пока возвращает 42 и поэтому показывает его; DMR Voice возвращает 0.

Изменены system/sd_browser.cpp, tools/test_sd_browser.cpp (ненулевой код),
README.md, TODO.md, TODO_DMR.md. C++: clang-format и semantic-c-cpp-spacing.
Сборка images/DMR/hello и host sd_browser прошли. Host проверяет браузер и
вывод ошибки; аппаратный возврат из приложения проверяется при обычном Exit.
```sh
cmake --build build --target images -j4
python3.11 apps/dmr_voice/build.py
python3.11 apps/hello/build.py
cmake --build build/host --target test_sd_browser -j4
ctest --test-dir build/host -R '^sd_browser$' --output-on-failure
```

Размеры: portaos.bin 139928 B; portaos.elf 205280 B; portaos_m4.elf 28516 B;
dmr_voice.app 82436 B, GUI ELF 42696 B, DSP ELF 105248 B; hello.app 1524 B.
Flash M0 vectors/text/build_id/exidx/init_array 192/123212/36/8/4 B,
LMA 123544 B. Остальные банки как в таблице очистки загрузчика выше:
M4 Flash LMA 11776 B; SRAM0 DSP .code 78248 B; SRAM1 .data/.bss 520/28488 B,
PSP 8192 B; AHB0 .data/.bss/heap/MSP 88/4144/16384/8192 B;
AHB1 DMR .code/.data/.bss 3556/0/0 B; ETB app stack 8192 B, IPC 180/256 B,
M4 .data/.rx_copy/.bss/MSP 16/592/592/4096 B.

Установка согласованного комплекта: владелец из проверенной HackRF USB firmware
в RAM выполняет `hackrf_spiflash -w build/portaos.bin`, затем заменяет оба .app
на SD из build/apps. XIP BIN не предназначен для DFU RAM. Агент ничего
на устройство не записывал. На железе новый переход ещё не подтверждён;
следующий минимальный шаг — обычный Exit из DMR к списку файлов.
Reference: system/sd_browser_view.hpp (init/rescan/load), storage/fat.cpp.
Аппаратные решения, Lacon и DSP не изменены; commit не создан.
