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


- [ ] Добавить аппаратные RX-службы по pre-r6 reference: питание, clocks,
  RF tuning/gain/LPF, согласованные Fs/4 и IQ inversion, проверка CPLD prerequisite.
- [ ] Подключить SGPIO/GPDMA, snapshot/backlog и проверку перезаписи источника
  до/после копирования. Не передавать порванный блок в DSP.
- [ ] Реализовать приоритетное обслуживание потока без ChibiOS и больших
  выделений в IRQ; рабочий профиль 200 MHz уже установлен этапом 0.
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
