# DMR Voice: полный тракт IQ → PCM → I2S

## 1. Область анализа и обозначения

Документ описывает **reference-реализацию Mayhem** из соседнего `../portapack-mayhem.strijar`, а не текущую реализацию PortaOS или универсальный DMR-приёмник. Исходная ревизия: `fd78b3b159f108d866931038dfdb2c6832ea447f`, дата анализа: 2026-12-02. Основная аппаратная конфигурация — HackRF One / LPC4320 + PortaPack. Отличия PRALINE приведены отдельно.

Размеры в байтах; КиБ = 1024 байта. Диапазоны памяти записаны как `[начало, конец)`: конечный адрес не входит в область. «IQ-отсчёт» — одна комплексная пара I/Q, а не один байт.

Источники сведений:

* Текущие C/C++/ASM-исходники и linker scripts — поведение и фиксированные области памяти.
* Дополнительная компиляция небольших `sizeof`/`offsetof`-проб ARM GCC 9 — размеры объектов текущих исходников с ABI Cortex-M4.
* Имеющийся `build/firmware/baseband/baseband_dmr_voice.elf` и `.map` — **пример конкретной сборки**, а не доказательство актуальности всех её адресов. Её `flags.make` содержит прежний путь `portapack-mayhem` и version string `c95f6035`; полноценная пересборка и аппаратные измерения в рамках анализа не выполнялись.

Основные точки входа: [proc_dmr_voice.cpp](firmware/baseband/proc_dmr_voice.cpp), [rx_thread.cpp](firmware/baseband/dmr/rx_thread.cpp), [voice_output.cpp](firmware/baseband/dmr/voice_output.cpp), [UI](firmware/application/external/dmr_voice/ui_dmr_voice.cpp).

Текущий перенос в PortaOS (2026-12-02): очередь 9 AMBE, CallInfo, выбор фазы,
таймаут 0.5 s, settling 20/2 ms, сохранение FIR при потерях, FEC silence,
gain ×4, mono PCM 640 samples и интерполяция в DMA IRQ соответствуют описанным
ниже правилам Mayhem. `reset_audio` очищает PCM без остановки DMA. Вместо
RX thread работает единственный PendSV owner; вместо EventDispatcher —
foreground audio loop. Кодек не вызывается из RX/IRQ. DSP собирается с `-O2`.

Адаптеры PortaOS сохранены: фиксированная память/контейнер ABI 2, resident DMA,
короткие PRIMASK-секции, IRQ wake для RX и polling foreground вместо ChibiOS.
FIR обрабатывает 2048 IQ через 16 вызовов существующего bit-exact ядра по 128,
затем передаёт 16 channel samples в PHY. GUI получает signalling каждые 0.5 s
обработанного IQ; досрочная публикация по audio_active из Mayhem пока не перенесена.
Карта памяти reference не определяет адреса PortaOS. Владелец подтвердил звук
и совпадение обрывов с обновлением GUI-счётчиков. Счётчики теперь удалены;
CC/ID перерисовываются только при изменении отображаемых значений. Resident
audio IRQ и интерполяция исполняются из RAM. Владелец подтвердил устранение прерываний звука после удаления
обновляемых счётчиков; команды и результаты — в конце
[TODO_DMR.md](../../TODO_DMR.md).

## 2. Схема и скорости данных

```mermaid
flowchart TD
    RF[RF / MAX283x / MAX5864 / CPLD или FPGA] --> SG[SGPIO: complex int8, 2.4576 Msps]
    SG --> DMA[DMA ch0: 4 блока по 2048 IQ]
    DMA --> COPY[RX thread: memcpy 4096 байт в snapshot]
    COPY --> D0[FS/4 shift + FIR24 /8: 307.2 ksps]
    D0 --> D1[FIR32 /8: 38.4 ksps]
    D1 --> CH[FIR32 /2: 19.2 ksps]
    CH --> FM[FM discriminator: float Hz]
    FM --> RRC[RRC33, 4 samples/symbol]
    RRC --> PHY[Sync / timing / CFO / TDMA / slicer]
    PHY --> B[Burst: 132 dibit, 264 bit]
    B --> Q[Выбор фазы TDMA: 3 AMBE кадра по 9 байт]
    Q --> FEC[Event loop: Golay / descramble / 49 бит]
    FEC --> VOC[AMBE ASM decoder: 160 PCM16, 8 kHz]
    VOC --> PCM[Gain x4 / saturation / PCM ring 640]
    PCM --> ISR[DMA ISR: linear interpolation x3, L=R]
    ISR --> A[DMA ch2: 2 x 32 stereo words]
    A --> I2S[I2S0: 24 kHz, stereo PCM16]
    I2S --> OUT[WM8731 или AK4951 / наушники / динамик]
```

| Участок | Частота | Формат | Количество за один RX-вызов | Объём результата |
|---|---:|---|---:|---:|
| SGPIO / snapshot | 2 457 600 комплексных отсчётов/с | signed I8,Q8 | 2048 | 4096 |
| Первый decimator | 307 200 | signed I16,Q16 | 256 | 1024 |
| Второй decimator | 38 400 | signed I16,Q16 | 32 | 128 |
| Channel FIR | 19 200 | signed I16,Q16 | 16 | 64 |
| Discriminator / RRC | 19 200 | float Hz | обычно 16, обработка по одному | скалярный поток |
| DMR symbols | 4800 символов/с | 4FSK, 2 бита/символ | границы не совпадают с RX-блоками | 9600 бит/с |
| Один voice burst | 3 codec frames | 3 × 72 channel bits | 27 байт | 60 мс речи |
| Один codec frame | 8000 PCM/с | 160 × int16 | 20 мс речи | 320 |
| I2S | 24 000 stereo frames/с | int16 L + int16 R | 32 frames на DMA-блок | 128 |

Полная программная децимация IQ: `8 × 8 × 2 = 128`. Один IQ DMA-блок приходит каждые `2048 / 2457600 = 0.833333 мс`; IRQ ch0 — 1200/с. I2S-блок длится `32 / 24000 = 1.333333 мс`; IRQ ch2 — 750/с. Поток IQ — 4 915 200 байт/с, I2S — 96 000 байт/с.

## 3. Ядра, загрузка и управление

### 3.1. Разделение M0 и M4

**M0** ведёт интерфейс, настраивает частоту RF, усиления, аналоговый фильтр, sample clock, I2S clock и аудиокодек. **M4** выполняет весь программный DSP, PHY, FEC, AMBE и обслуживание IQ/audio DMA. Звук не передаётся M0 сообщениями: M4 пишет I2S0 напрямую через DMA.

На входе в `DmrVoiceView`:

1. `baseband::run_dmr_voice_image()` запускает уже загруженный M4 image.
2. Устанавливаются target frequency, sampling rate `2457600`, baseband bandwidth `1750000`.
3. `audio::set_rate(Hz_24000)`, `audio::output::start()`, затем mute.
4. `receiver_model.enable()` включает приёмник; `configure_dmr_voice()` запрашивает reset DSP.

`DmrVoiceConfigureMessage` не несёт частоту/скорость: это запрос сброса. M4 ставит atomic `reset_requested`, а RX-поток применяет его на очередном IQ-блоке. Частоту и тракт M0 изменяет самостоятельно. При перенастройке UI немедленно выключает звук.

### 3.2. Extended image

DMR target — `baseband_dmr_voice.elf`, image tag `PDVO`, внешний файл `dmr_voice.ppma`, header version 4. Состав target и специальные флаги `-O2 -fstack-usage` заданы в [baseband/CMakeLists.txt](firmware/baseband/CMakeLists.txt). Образ использует [dmr_voice.ld](firmware/baseband/vocoder/dmr_voice.ld), а не обычную раскладку baseband.

[Загрузчик](firmware/application/ui_external_items_menu_loader.cpp), [layout](firmware/common/external_app_layout.hpp) и [packer](firmware/tools/export_external_apps.py):

1. Проверяют header, версию приложения, размеры, адрес UI и Thumb entry point.
2. Останавливают прежний M4 и ждут его перехода в постоянный parking loop: extended image перезаписывает банк, где прежде могли быть стек и heap.
3. Читают UI в `0x10088000`, M4 payload в `0x10000000`, проверяют checksum.
4. UI вызывает `run_dmr_voice_image()` → `run_prepared_image(0x10000000)`.
5. [core_control.cpp](firmware/application/core_control.cpp) пишет `LPC_CREG->M4MEMMAP = 0x10000000`, затем делает M4 reset, без общего reset периферии.
6. Startup копирует `.data`, очищает `.bss`, запускает HAL/ChibiOS и C++ constructors. `main()` создаёт процессор и запускает `EventDispatcher`.

Общий extended layout допускает 8 КиБ UI, но **именно DMR UI ограничен linker ASSERT до 4096 байт** во всех `external_tier*.ld`; оставшиеся 4096 заняты snapshot. При изменении packer/loader это более строгое ограничение необходимо сохранить.

## 4. Карта памяти и размещение исполняемого кода

### 4.1. Фиксированная карта HackRF One / LPC4320

| Физическая область | Размер | Назначение в DMR |
|---|---:|---|
| `0x10000000–0x10016000` | 88 КиБ | M4 image: vectors, код DSP/RTOS/vocoder, constants, начальные значения `.data` |
| `0x10016000–0x10017FF0` | 8176 | Постоянная shared memory M0↔M4 |
| `0x10017FF0–0x10018000` | 16 | Исполняемый parking loop остановленного M4 |
| `0x10080000–0x10088000` | 32 КиБ | M4 stacks, `.data`, `.bss`, heap |
| `0x10088000–0x10089000` | 4 КиБ | Код и связанные данные внешнего DMR UI на M0 |
| `0x10089000–0x1008A000` | 4 КиБ | Один стабильный snapshot IQ для DSP |
| `0x20000000–0x20008000` | 32 КиБ | AHB RAM0; основной DMR тракт здесь буферы не размещает |
| `0x20008000–0x2000C000` | 16 КиБ | AHB RAM1; основной DMR тракт здесь буферы не размещает |
| `0x2000C000–0x20010000` | 16 КиБ | AHB RAM2; основной DMR тракт здесь буферы не размещает |

Источник: [memory_map.hpp](firmware/common/memory_map.hpp). Имена `local_sram_0` и `local_sram_1` соответствуют аппаратным локальным банкам, иногда называемым bank 1 и bank 2; ориентироваться следует на адреса.

### 4.2. VMA, LMA и SRAM вместо flash

В `dmr_voice.ld` область `flash (rx)` имеет origin `0x00000000`, length `88k`. Это **имя linker region, не физическая flash**. M4 исполняет образ через remap: логический адрес `0x00000000` соответствует загруженному SRAM по `0x10000000`.

* `startup` содержит vectors, начинается с 0, выравнивание 16.
* `constructors`, `destructors`, `.text`, `.rodata*`, glue, ARM unwind tables размещаются в code region.
* Код decimator, PHY, FEC, `vocoder_rx.S`, `vocoder_common.S`, обработчики DMA и RTOS находится в этом же SRAM image. Отдельной DSP-overlay или внешнего аппаратного AMBE нет.
* Lookup tables ассемблерного vocoder, RRC, sync templates и `vocoder_decoder_initial_state[2048]` также находятся в code region. Некоторые таблицы ASM лежат непосредственно в `.text`.
* `.data` имеет VMA в банке `0x10080000`, а LMA `_textdata = _etext` в конце code image. При старте значения копируются в VMA.
* `.ramtext`, если такая секция появится, включена в `.data`: её выполнение будет из data bank. Нельзя автоматически относить её к основному code bank.
* `.bss`, stack и heap не хранятся полным содержимым в загружаемом image.

Это статически слинкованный ARM Thumb/Cortex-M4 код. Для другой архитектуры C/C++ части переносимы после замены SIMD/RTOS/HAL, но `vocoder_*.S` требуют совместимой ARM ISA/ABI либо другой реализации декодера. Файл `portable_decoder_state.inc` содержит исходное состояние, а не переносимую C-реализацию AMBE.

### 4.3. Стеки и heap

Linker жёстко задаёт:

| Объект | Адреса / размер |
|---|---|
| MSP, exceptions/interrupts | `0x10080000–0x10080400`, 1024 байта |
| PSP main / event loop / vocoder | `0x10080400–0x10081400`, 4096 байт |
| Начало `.data` | `0x10081400` |
| RX thread working area | статическая `.bss`, `WORKING_AREA(..., 2048)` |
| Heap | от `_end = __heap_base__` до `0x10088000` |

`WORKING_AREA(..., 2048)` — **не 2048 байт целиком**: ChibiOS добавляет Thread/context/interrupt reserve и alignment. В имеющемся ELF RX working area занимает `0x958 = 2392` байта; idle working area — `0x168 = 360`. Не переносить только число 2048 как полный размер RAM под поток.

Основные динамические выделения текущего ARM ABI:

| Выделение | Полезные данные | Бюджет с 8-байтовым heap header |
|---|---:|---:|
| `DmrVoiceProcessor` | 704 | 712 |
| `dmr_phy_rx` | 3608 | 3616 |
| Channel FIR mirrored samples | 64 × complex16 = 256 | 264 |
| Channel FIR reversed complex taps | 32 × complex16 = 128 | 136 |
| IQ DMA array | 8192 × complex8 = 16384 | 16392 |
| **Всего** | **21080** | **21120** |

Linker ASSERT требует минимум `21120 + 512 = 21632` свободных байт до стартовых выделений. Адрес каждого heap-объекта **не фиксирован** и не содержится в `.map`: зависит от allocator и порядка выделений. FIR выделяется при конфигурации, PHY через `chHeapAlloc`, IQ-кольцо — внутри RX-потока. В runtime DSP-цикле новые буферы не создаются.

`DmrVoiceOutput` (312 байт), очередь AMBE, LC state, состояния decimators и RX-control уже входят в 704 байта процессора; повторно прибавлять их к heap нельзя. `dmr_phy_rx` владеет всеми PHY histories/pending/tracker, отдельного heap под RRC нет. PHY сохраняется до перезагрузки образа; исходник прямо помечает его как image-owned allocation.

RSSI worker в DMR не создаётся: комментарий linker объясняет это экономией 1680 байт. Наличие общих RSSI symbols в ELF не означает работающий RSSI DMA.

### 4.4. Адреса имеющегося ELF — только пример сборки

Получено `arm-none-eabi-size -A` и `arm-none-eabi-nm -n -S -C`:

| Символ/секция | Адрес | Размер |
|---|---:|---:|
| `startup` | `0x00000000` | 276 |
| `constructors` | `0x00000114` | 8 |
| `.text` | `0x00000120` | 87436 |
| `_etext` / `_textdata` | `0x000156B8` | — |
| `.data` | `0x10081400` | 4 |
| `.bss` | `0x10081404` | 5436 |
| RX working area | `0x10081408` | 2392 |
| `audio_samples` | `0x10081D64` | 256 |
| `audio_lli` | `0x10081E64` | 32 |
| vocoder mutable `state` | `0x10081E88` | 2048 |
| IQ `lli_loop` | `0x100828E4` | 64 |
| `__heap_base__` | `0x10082940` | до `0x10088000`: 22208 |
| vocoder initial state в code image | `0x000147DC` | 2048 |

Загружаемая часть с `.data`: `0x156BC = 87740` байт; до 88 КиБ остаётся 2372 байта. Heap после перечисленных стартовых выделений по этой раскладке: `22208 − 21120 = 1088` байт. Это расчёт, не измерение минимального runtime-запаса. Размер ELF с debug sections гораздо больше объёма загружаемого кода.

### 4.5. Shared scratch

[SharedMemory](firmware/common/portapack_shared_memory.hpp) содержит union `bb_data`, внутри которого DMR использует:

```cpp
struct {
    int16_t pcm[640];  // 1280 bytes
    int16_t iq[512];   // 1024 bytes = 256 complex16
} dmr_voice;
```

Это 2304 байта существующего union, а не дополнительная область поверх shared memory. `pcm` и `iq` **не перекрываются друг с другом**, но вся структура перекрывает scratch других приложений.

ARM compile probe текущих исходников: `offsetof(SharedMemory, bb_data) = 4200 = 0x1068`, `sizeof(SharedMemory) = 6712` для non-PRALINE. Поэтому:

| Объект | HackRF One | Размер |
|---|---:|---:|
| PCM ring | `0x10017068–0x10017568` | 1280 |
| IQ decimation scratch | `0x10017568–0x10017968` | 1024 |

При изменении структуры/ABI эти адреса надо пересчитать. Поле `shared_memory` в таблице symbols — ссылка на объект по фиксированному адресу, а не сам объект в `.bss`. Здесь же существуют две очереди сообщений по 2048 байт; они не являются IQ/PCM-очередями.

## 5. Аппаратный вход IQ и SGPIO

Для HackRF One [radio.cpp](firmware/application/radio.cpp) использует MAX2837/MAX2839 в зависимости от board и MAX5864 как baseband codec. CPLD подаёт мультиплексированные I/Q на SGPIO. Программный контракт — последовательные signed bytes `I0,Q0,I1,Q1,...`, `complex8_t` размером 2 байта; один 32-битный DMA transfer переносит две IQ-пары.

DMR запрашивает аналоговую полосу 1.75 МГц. Это широкополосный AFE-фильтр, **не DMR channel filter**: узкая селекция выполняется цифровыми FIR ниже.

`ReceiverModel::tuning_offset()` для DMR выбирает `−Fs/4 = −614400 Гц` относительно target + hidden offset. DMR не объявляет поддержку динамического выбора FS/4-направления (`run_prepared_image` оставляет `rx_fs4_supported=false`), а первый decimator использует фиксированный `Shift::Down`. Для переноса zero-IF IQ по центру канала эту ступень надо изменить: повторное применение FS/4 к уже центрированному IQ уничтожит нужный канал. Знак I/Q и инверсия спектра должны соответствовать контракту приёмника.

[ClockManager](firmware/application/clock_manager.cpp) для обычного HackRF задаёт codec clock на Fs, CPLD/SGPIO clocks на 2Fs = 4.9152 МГц; маршрутизация Si5351 отличается у r9. Контракт DSP Fs относится к комплексным парам.

[SGPIO](firmware/common/baseband_sgpio.cpp):

* Активен single-slice mode, data slice A (`REG_SS[0]`), захват 1 байта за clock, rising edge.
* D0…D7 — входы, SGPIO8/9 — clock/capture; direction управляется отдельно.
* `POS=3`: 4 байта на shadow-register transfer.
* Slice H с `REG=REG_SS=0x11111111`, `POS=31` формирует DMA request; DMAMUX peripheral 0 подключён к SGPIO14.
* При настройке `DISABLE` держится HIGH; сначала настраиваются slices/DMA, затем `streaming_enable()` разрешает поток.
* Адрес источника DMA: `&LPC_SGPIO->REG_SS[0]`, без increment. Не следует заменять его на `REG[0]`.

## 6. IQ DMA и безопасное получение блока

### 6.1. DMA channel 0

Параметры из [baseband_dma.cpp](firmware/baseband/baseband_dma.cpp), [portapack_dma.hpp](firmware/common/portapack_dma.hpp):

| Параметр | Значение |
|---|---|
| GPDMA channel | **0**, наивысший аппаратный приоритет |
| Request peripheral | 0 → SGPIO14 |
| Направление | peripheral → memory, DMA controller flow control (`2`) |
| Source | `LPC_SGPIO->REG_SS[0]`, fixed |
| Destination | IQ heap ring, increment |
| Width | 32-bit source и destination (`swidth=dwidth=2`) |
| Burst | 1 transfer (`sbsize=dbsize=0`) |
| TransferSize | 1024 слова = 4096 байт = 2048 IQ |
| AHB master | source 0, destination 1, LLI fetch 0 |
| LLI | 4 × 16 байт = 64 байта, статическая `.bss` |
| Ring data | 4 × 4096 = 16384 байта, M4 heap |
| IRQ | terminal count на каждом блоке + error |

LLI содержит четыре 32-битных поля: `srcaddr`, `destaddr`, `lli`, `control`. Дескриптор i ссылается на `(i+1)%4`. DMA непрерывен: не останавливается на время DSP и не ждёт consumer.

Кольцо покрывает 3.333333 мс IQ. Один блок сейчас записывается, **не более трёх** являются доступной историей. Крайний срок копирования конкретного завершённого блока до следующей его записи — примерно 2.5 мс; это не разрешение блокировать IRQ на 2.5 мс.

### 6.2. Специальный `DmrRxThread`

Обычный путь `BasebandThread` → `baseband::dma::wait_for_buffer()` не используется. DMR создаёт поток `NORMALPRIO + 20 = 84` (основной поток имеет normal priority 64), working area 2048 + RTOS overhead; в `run()` выделяет IQ ring, настраивает общую DMA-механику, затем заменяет handlers **только ch0** своими.

Регистр channel LLI указывает на следующий descriptor, то есть на один впереди активного:

```text
next = (channel.next_lli()->destaddr - dma_base) / 4096
active = (next + 3) & 3
completed = (active + 3) & 3
```

ISR вызывает `backlog.complete(completed)` и `chBSemSignalI`. [RxDmaBacklog](firmware/baseband/rx_dma_backlog.hpp) хранит sequence counters, а не четыре очередных указателя. Он восстанавливает продвижение по индексу последнего блока, учитывает несколько соседних completions, слившихся в один IRQ, и оставляет максимум три читаемых блока.

`copy_next()`:

1. Под `chSysLock()` атомарно проверяет backlog и ждёт semaphore, если работы нет.
2. Выбирает старейший ещё доступный блок; избыточную историю считает потерянной.
3. Проверяет, что аппаратный active index не равен выбранному.
4. Снимает lock и делает `memcpy(snapshot, source, 4096)`.
5. Снова под lock проверяет active index, sequence age (`produced - sequence < 3`) и DMA error.
6. Только после успешной проверки передаёт snapshot в `execute()`; иначе считает потерю и пробует следующий блок.

Snapshot **один**, по `0x10089000`, его DMA не пишет. Именно он позволяет продолжать DSP после того, как исходный блок кольца уже снова занят DMA. Прямая обработка указателя в ring вместо этой копии меняет гарантии корректности.

У index-based восстановления есть предел: если IRQ не обслуживался несколько полных оборотов кольца, индекс сам по себе не сообщает число оборотов. Нельзя компенсировать произвольно длинные запреты IRQ этой схемой.

При DMA error ch0 отключается, поток просыпается и далее делает sleep 1 мс, чтобы его можно было завершить. Автоматического restart DMA здесь нет.

### 6.3. Discontinuity/reset

`shared_memory.m4_buffer_missed` обновляется из backlog; поле shared memory — `uint16_t`, хотя внутренний счётчик backlog — `uint32_t`. Процессор обнаруживает **изменение**, не вычисляет точную длительность пропуска.

При пропуске сбрасываются PHY и звук, устанавливается settling минимум `Fs/500` IQ-отсчётов (примерно 2 мс). По configure — `Fs/50 = 49152` (20 мс). Пока settling не истечёт, все три IQ FIR продолжают работать, но их результат не поступает в PHY. Таймер округляется фактической обработкой блоков по 2048.

Важная деталь: `reset()` процессора **не переинициализирует** три IQ FIR; их history вытесняется новыми данными в период settling. PHY reset очищает discriminator, RRC, sample ring, sync detector, pending bursts и tracker.

## 7. Цифровая селекция IQ

Все ступени выполняются последовательно в RX-потоке. Выходной scratch один: `shared_memory.bb_data.dmr_voice.iq`, 256 complex16 / 1024 байта. После decim0 следующие ступени работают **in-place** в начале того же буфера: 256 → 32 → 16.

### 7.1. FS/4 + FIR24 /8

`FIRC8xR16x24FS4Decim8`, default `Shift::Down`: перенос центра на `−Fs/4`, low-pass, decimation 8. ARM SIMD объединяет вращение, перестановки I/Q и FIR MAC; это не отдельный float mixer.

Коэффициенты `taps_16k0_decim_0` из [dsp_fir_taps.hpp](firmware/common/dsp_fir_taps.hpp):

```text
1, 67, 165, 340, 599, 944, 1361, 1820, 2278, 2684, 2988, 3152,
3152, 2988, 2684, 2278, 1820, 1361, 944, 599, 340, 165, 67, 1
```

Хранение внутри processor: delay `16 × vec2_s16 = 64` байта, taps `24 × int16 = 48`, scale 4; итого 116. MAC — complex32; выход через `__SMMULR(accum, 0x02000000)` и signed saturation 16 бит, то есть приблизительно `round(accum / 128)`.

### 7.2. FIR32 /8

`FIRC16xR16x32Decim8`, коэффициенты `taps_16k0_decim_1`:

```text
-26, -125, -180, -275, -342, -359, -286, -90,
250, 733, 1337, 2011, 2688, 3289, 3740, 3982,
3982, 3740, 3289, 2688, 2011, 1337, 733, 250,
-90, -286, -359, -342, -275, -180, -125, -26
```

Delay `24 × vec2_s16 = 96` байт, taps 64, scale 4; итого 164 внутри processor. Выход `__SMMULR(accum, 0x00020000)` с saturation: приблизительно `round(accum / 32768)`.

Названия/метаданные этих taps исторически рассчитаны для 3.072 МГц и 384 кГц. DMR фактически использует их при 2.4576 МГц и 307.2 кГц: **все частоты характеристик масштабируются на 0.8**. В configure передаются только массивы коэффициентов; metadata не перенастраивает FIR.

### 7.3. Channel FIR32 /2

`FIRAndDecimateComplex`: 38.4 → 19.2 кГц, passband согласно комментарию 0…5800 Гц, stopband от 9600 Гц. Коэффициенты непосредственно в `proc_dmr_voice.cpp`:

```text
-65, -202, -151, 217, 540, 131, -857, -1050,
504, 2253, 1206, -2807, -4874, 725, 13200, 23858,
23858, 13200, 725, -4874, -2807, 1206, 2253, 504,
-1050, -857, 131, 540, 217, -151, -202, -65
```

Taps нормированы к `1<<16`, хранятся в обратном порядке как complex16 с Q=0 (128 байт heap). Delay line зеркальная: 32 логических complex16, две копии = 256 байт heap. При добавлении очередных двух samples пишутся обе половины; свёртка читает непрерывное окно.

MAC использует 64-битные accumulators и ARM `SMLSLD`/`SMLALDX`; результат `>>16`, затем `SSAT(...,16)`. Массивы для SIMD должны быть выровнены минимум на 4 байта. Текущие длины блоков кратны всем decimation factors.

Линейно-фазовые групповые задержки FIR по коэффициентам: `11.5/2457600 + 15.5/307200 + 15.5/38400 ≈ 0.459 мс`. Это расчёт задержки фильтров; общая задержка также включает DMA batching, PHY и аудиобуфер.

## 8. PHY: 19.2 кГц IQ → DMR burst

Реализация: [receiver.c](firmware/baseband/dmr/receiver.c), [phy/rx.c](firmware/baseband/dmr/src/phy/rx.c). Receiver создаётся с callback и `track_timeslots=1`. Каждый из 16 complex16 преобразуется в float I/Q и передаётся отдельно; большого массива float IQ нет.

### 8.1. Частотный дискриминатор

[discriminator.c](firmware/baseband/dmr/src/phy/discriminator.c):

```text
z = current * conjugate(previous)
frequency_hz = arg(z) * 19200 / (2*pi)
```

Используются `float complex` и `cargf` (phase/atan2), а не approximation atan или бинарный frequency detector. Нормировать амплитуду IQ до единицы не требуется; эта ступень извлекает фазовую разность. Первый корректный sample только устанавливает previous.

NaN/Inf в I/Q сбрасывает весь PHY. Точный ноль IQ инвалидирует phase reference дискриминатора, но верхний RX-код подаёт нейтральную частоту 0 в RRC, сохраняя ход времени TDMA. Нельзя удалять нулевые samples: они могут соответствовать чужому/пустому слоту.

### 8.2. Matched filter

[matched_filter.c](firmware/baseband/dmr/src/phy/matched_filter.c): default delay 4 symbols, `rrc_4[33]`, 4 samples/symbol. Групповая задержка 16 samples = 0.833333 мс. Допустимы delay 3/4/5 и 25/33/41 taps; DMR использует 33.

История всегда резервирует `float history[41] = 164` байта внутри PHY; struct фильтра с pointer/count/head — 176 байт ARM ABI. Коэффициенты float лежат в code region. Для точного переноса копировать hex-float константы из [rrc_taps.inc](firmware/baseband/dmr/src/phy/rrc_taps.inc): runtime-синтеза фильтра нет. Один выход на каждый вход, дополнительной децимации здесь нет.

### 8.3. Sync detector и оценка CFO

4 шаблона, 24 символа / 48 бит, MSB first:

| Sync | Word |
|---|---|
| BS voice | `0x755FD7DF75F7` |
| MS voice | `0x7F7D5DD57DFD` |
| BS data | `0xDFF57D75DF5D` |
| MS data | `0xD5D7F77FD757` |

[sync_detector.c](firmware/baseband/dmr/src/phy/sync_detector.c) имеет ring `93 floats = 372` байта: `(24−1)×4+1`. На каждом новом sample считываются 24 значения с шагом 4, поэтому проверяются все sample phases.

Сначала дешёвый gate по covariance/energy без sqrt; затем точная нормированная корреляция из [sync.c](firmware/baseband/dmr/src/phy/sync.c):

```text
gain = covariance(expected, observed) / energy(expected)
offset = mean(observed) - gain * mean(expected)
score = covariance / sqrt(energy(expected) * energy(observed))
```

Порог default `0.97`, gain должен быть положительным. `offset_hz` оценивает CFO/DC discriminator, `gain_hz_per_level` — фактический масштаб девиации. Эти величины нормируют slicer; отдельного NCO/PLL для компенсации CFO на этом этапе нет.

Peak search ждёт соседние candidates около 4 samples, сохраняет максимум; затем подавляет перекрывающиеся обнаружения. Уточнение timing: 9 смещений от −0.5 до +0.5 sample с шагом 0.125 и линейной интерполяцией sample history.

### 8.4. Burst history, timing drift и slicer

PHY хранит `sample_ring[640]` = 2560 байт float, 33.333 мс истории, плюс **4 pending burst records** по 80 байт и один tracker 56 байт. Sync detector целиком — 456 байт. Полный `dmr_phy_rx` — 3608 байт; эти вложенные массивы не надо учитывать второй раз.

Sync начинается на dibit 54. Первый sample burst = `first_sync_sample − 54×4`. Burst = 132 dibits = 264 bits = 33 bytes; для завершения ждут `first + (132−1)×4 + 2`, чтобы хватило данных для интерполяции.

Drift refinement проверяет 11 гипотез −2500…+2500 ppm, шаг 500 ppm. Смещение sample для symbol s:

```text
sync_center = 54 + (24-1)/2 = 65.5
sample_offset = timing_offset + (s - sync_center) * drift_per_symbol
drift_per_symbol = 4 * ppm * 1e-6
```

Для каждой гипотезы заново оцениваются sync gain/offset. Качество считается на payload symbols вне sync: squared error до ближайшего уровня ±1/±3, каждый вклад ограничен 4. Ненулевой drift сохраняется, только если улучшает error относительно нулевого не менее чем примерно на 10%.

Slicer получает `(Hz − offset)/gain`:

| Условие | Dibit | Номинальный уровень |
|---|---|---:|
| `> 2` | `01` | +3 |
| `> 0` | `00` | +1 |
| `> -2` | `10` | −1 |
| иначе | `11` | −3 |

В burst байты упакованы по эфирному порядку: первый dibit в bits 7…6. Callback получает stack-local `dmr_burst_t` (80 байт ARM ABI): если перенос делает callback асинхронным, надо копировать данные, а не сохранять этот указатель.

### 8.5. TDMA tracking

Слот = 576 samples при 19.2 кГц = 30 мс = 144 symbols. Полезный burst занимает 132 symbols; шаг начал остаётся 144. После первого sync tracker строит сетку с чередованием 1/2.

**Это относительные фазы**, определённые от первого обнаруженного burst, а не надёжно декодированный физический номер TS1/TS2 сети. Для полноценного выбора сетевого timeslot потребуется дополнительная логика.

Для burst без sync используются предыдущие gain/offset/timing slope. Средняя eye error должна быть ≤0.20; после трёх плохих tracked bursts tracker выключается. Это burst-local коррекция и сетка, не непрерывная clock-recovery PLL и не адаптивный resampler.

## 9. Выбор разговора, signalling и очередь AMBE

`DmrVoiceProcessor::on_burst()` обновляет kind/color code и вызывает `voice.burst()` на RX-потоке.

* Voice sync принимается для BS/MS voice.
* Если фаза ещё не выбрана либо gap от последнего выбранного burst `>2304` samples (120 мс при 19.2 кГц), voice sync выбирает новую фазу и сбрасывает аудиобуферы.
* Burst другой фазы игнорируется для аудио.
* Data sync выбранной фазы сбрасывает голосовой тракт и пробует разобрать full LC header/terminator.
* Для burst без sync требуется корректный EMB; при ошибке сбрасывается сборка embedded LC и этот burst не поступает в очередь.
* Если EMB сообщает privacy, выполняется reset. Дешифрования нет; проверка privacy здесь не является исчерпывающим классификатором всех защищённых режимов.
* Через 0.5 секунды IQ-времени без принятой активности сбрасываются call/audio.

### 9.1. Color code и LC

Color code берётся из EMB либо slot type data burst. Voice sync сам по себе CC не несёт. Значение CC показывается UI; фильтра по CC в текущем тракте нет.

В [embedded.c](firmware/baseband/dmr/src/embedded.c) EMB состоит из bits 108…115 и 148…155, QR(16,7) декодируется перебором 128 слов, допускает расстояние ≤2. Payload fragment — bits 116…147 (32 бита). LC собирается по LCSS `1,3,3,2` в `raw[128]` (128 байт, каждый бит отдельным байтом), затем deinterleave, Hamming(16,11,4) для 7 строк, column parity и проверка checksum `sum(9 bytes) % 31`.

В [data.c](firmware/baseband/dmr/src/data.c) slot type — bits 98…107 и 156…165, 20-битное слово; nearest-codeword search по 256 вариантам, расстояние ≤3. Full LC извлекается из двух частей по 98 бит (0…97 и 166…263).

**Ограничение реализации:** `dmr_bptc_196_96_decode()` только выполняет deinterleave `(i*181)%196` и извлекает 96 information bits; коррекция строк/столбцов BPTC не реализована. Далее RS(12,9) parity проверяется с mask `0x96` (voice header) или `0x99` (terminator); исправления RS-ошибок тоже нет. Поэтому metadata LC менее устойчивы, чем предполагает название функции.

[call_info.cpp](firmware/baseband/dmr/call_info.cpp) принимает только незакрытый LC, feature set 0 и FLCO 0/3. Destination = bytes 3…5, source = bytes 6…8 (24-bit big-endian); FLCO 3 — private call. Это адресация private/group, не признак шифрования.

### 9.2. Извлечение речи

[voice.c](firmware/baseband/dmr/src/voice.c) склеивает bits 0…107 и 156…263, пропуская центральные 48 бит sync/embedded signalling. Получается 216 бит, три consecutive channel frames по 72 бита / 9 байт. Средний 72-битный кадр пересекает границу двух половин burst — нельзя просто взять по целому кадру с каждой стороны sync.

Очередь в `DmrVoiceOutput`: `Frame queue[9]`, каждый `data[9]`; полезная ёмкость 81 байт / 9 frames / 180 мс речи. Head/tail монотонные unsigned counters, index `%9`. Один burst добавляется атомарно целиком при `head-tail <=6`; иначе новые три кадра отбрасываются без частичной вставки. Отдельного overflow reset нет.

После enqueue ставится `EVT_MASK_SPECTRUM`. Название историческое: для DMR событие означает «обслужить voice queue», спектр не вычисляется. Event loop преобразует его в `UpdateSpectrumMessage`, и `on_message()` вызывает `voice.service()`.

## 10. FEC и AMBE-декодер

### 10.1. FEC: 72 channel bits → 49 codec bits

[ambe_fec.c](firmware/baseband/dmr/ambe_fec.c) выполняется в event-loop thread, не в RX IRQ/worker. Для точного воспроизведения bit mapping:

```text
A[24] = 0,4,8,12,16,20,24,28,32,36,40,44,48,52,56,60,64,68,1,5,9,13,17,21
B[23] = 25,29,33,37,41,45,49,53,57,61,65,69,2,6,10,14,18,22,26,30,34,38,42
C[25] = 46,50,54,58,62,66,70,3,7,11,15,19,23,27,31,35,39,43,47,51,55,59,63,67,71
```

Бит 0 — старший бит первого байта. A декодируется extended Golay(24,12), результат `da`. Scrambler:

```text
state = da * 16
repeat 24 times:
    state = (173 * state + 13849) & 65535
    sequence = (sequence << 1) | (state >> 15)
B ^= sequence >> 1
```

Для 23-bit B пробуются два варианта недостающего младшего бита: Golay decode `B<<1` и `(B<<1)|1`. Получается `db` (12 bits). C (25 bits) не защищена этой FEC. Codec payload: `da[12] || db[12] || C[25]`, всего 49 бит, MSB-first в 7 байтах; остальные 7 bits последнего байта нулевые.

Возврат `dmr_ambe_decode()` — число исправленных бит защищённых частей либо −1 при failure; это не оценка ошибок незащищённой C. При failure в PCM кладётся **160 нулей**, а следующий успешный decode предварительно сбросит vocoder state. Повторения предыдущего frame/специального PLC здесь нет.

### 10.2. Vocoder

[decoder.cpp](firmware/baseband/vocoder/decoder.cpp):

* Mutable `alignas(8) state[0x800]` = 2048 байт в M4 `.bss`.
* Reset копирует 2048 байт из `portable_decoder_state.inc`, расположенных в code region. Это не просто `memset(0)`.
* 49 bits разворачиваются в stack-local `int16_t bits[49]` = 98 байт, значения 0/1.
* `asm_decode_wav(pcm,80,bits,0,0,0,state)` синтезирует первую половину.
* `asm_decode_wav(pcm+80,80,bits,0,0,1,state)` — вторую.
* На выходе 160 signed PCM16 samples при 8 кГц, 20 мс речи.

Весь алгоритм синтеза и его таблицы находятся в [vocoder_rx.S](firmware/baseband/vocoder/vocoder_rx.S) и [vocoder_common.S](firmware/baseband/vocoder/vocoder_common.S), интерфейс — [vocoder_asm.h](firmware/baseband/vocoder/vocoder_asm.h). Для воспроизводимого переноса на Cortex-M4 переносить оба ASM файла, state image и wrapper совместно. Высокоуровневой C-спецификации внутренних математических стадий vocoder в проекте нет; смена архитектуры требует отдельного порта этого блока.

`service()` содержит локальные `Frame` 9 байт, `bits[7]`, `samples[160]` 320 байт; это main-thread stack, не heap. К ним добавляются stack frames FEC, wrapper и вложенных ASM routines. `.su` для C/C++ не покрывает полную глубину ASM call graph, поэтому 4 КиБ стека нельзя считать доказанным worst-case запасом только по одному `.su`.

### 10.3. Concurrency и epoch

FEC/vocoder работают **вне `chSysLock()`**, поэтому RX worker с более высоким приоритетом может прерывать дорогостоящий decode. Короткие critical sections нужны только для dequeue, PCM push и reset.

`reset_audio()` увеличивает `epoch`, обнуляет очереди/PCM/DMA buffers и выбранную фазу. `service()` запоминает epoch перед decode; если RX reset произошёл во время decode, результат старого разговора не добавляется в PCM. `decoder_epoch` заставляет reset vocoder непосредственно на event-loop thread: RX не трогает mutable codec state параллельно с ASM.

При переносе на несколько настоящих CPU `chSysLock()` недостаточно: в исходном проекте RX/event loop/IRQ работают на **одном M4**, а M0 не читает эти очереди. Нужна эквивалентная модель синхронизации, а не только `volatile`.

## 11. PCM-буфер, gain и resampling

[voice_gain.hpp](firmware/baseband/dmr/voice_gain.hpp): умножение PCM на 4 в int32 (+12.04 dB), clipping в `[−32768,32767]`. AGC, compressor, deemphasis, squelch и общий `AudioOutput` здесь не применяются; hardware volume остаётся отдельной настройкой.

[DmrVoicePcm](firmware/baseband/dmr/voice_pcm.hpp) хранит 640 mono PCM16 samples / 1280 байт в shared scratch. Ёмкость — четыре codec frames / 80 мс. Control state (head/tail/count/phase/previous/next) находится внутри `DmrVoiceOutput` в heap.

`service()` декодирует, пока очередь непуста и `pcm.free() >=160`. Воспроизведение стартует только при **полном** ring (`count ==640`), а не после первого frame. Это prebuffer для bursty прихода речи. При underrun вывод переходит к нулю, `playing=false`; следующий старт снова требует 640 samples.

В I2S DMA ISR вызывается `sample24k()`:

1. На phase 0 обновляет `previous`, достаёт один `next` из ring (или 0).
2. Для phases 0/1/2 выдаёт:

```text
value = previous + (next - previous) * (phase + 1) / 3
```

3. За три I2S frames потребляет один исходный sample 8 кГц.
4. После каждых 160 потреблённых PCM samples ставит wakeup event, чтобы event loop освободившееся место заполнил очередным codec frame.

Это **линейная интерполяция ×3**, без отдельного polyphase FIR. При смене output sample rate изменить только I2S clock недостаточно: ISR продолжит потреблять PCM в фиксированном отношении 3:1. За IRQ с 32 выходными frames потребляется попеременно 10 или 11 входных samples; phase сохраняется между IRQ.

`audio_active()` учитывает очередь AMBE, ring, `playing` и interpolation tail. Поэтому true может появиться ещё до старта слышимого PCM и исчезнуть после опустошения ring с небольшой задержкой на хвост.

## 12. Audio DMA, I2S и аналоговый выход

### 12.1. Собственный DMA channel 2

В [voice_output.cpp](firmware/baseband/dmr/voice_output.cpp) обычный `audio::dma::init_audio_out()` не вызывается. DMR создаёт собственные buffers/descriptors:

```cpp
alignas(4) uint32_t audio_samples[2][32]{}; // 256 bytes total
std::array<LLI, 2> audio_lli{};            // 32 bytes total
```

Оба — статическая `.bss` data bank M4, не shared PCM и не heap.

| Параметр | Значение |
|---|---|
| GPDMA channel | **2** |
| Request | peripheral 10 (`0xA`) → `I2S0_DMAREQ_2` |
| Direction | memory → peripheral, DMA-controlled (`1`) |
| Source | один `audio_samples[i]`, increment |
| Destination | `&LPC_I2S0->TXFIFO`, fixed |
| TransferSize | 32 × 32-bit words |
| Width | source/destination 32 bit (`2`) |
| Burst size fields | `sbsize=dbsize=4`, то есть **16 transfers**, не четыре |
| AHB masters | source 0, destination 1; LLI address low bit 0 |
| LLI chain | 0 → 1 → 0, два descriptor по 16 байт |
| Interrupts | terminal count каждого блока, error |

Конструктор подключает handlers, конфигурирует первый descriptor и включает DMA. Первоначально buffers нулевые. Для двух descriptors `channel.next_lli() - &audio_lli[0]` указывает на завершённый buffer, который ISR заполняет на следующий оборот.

Каждый output word:

```text
uint32_t word = uint16_t(mono_sample) * 0x10001
             = (uint16_t(sample) << 16) | uint16_t(sample)
```

Таким образом одинаковый PCM идёт в левый и правый каналы; отрицательные значения сохраняются как 16-bit two's complement. Содержимое DMA buffer — **32 stereo frames**, а не 32 mono samples попеременно L/R. Общая ёмкость ping-pong 64 stereo frames = 2.666667 мс.

После terminal count ISR имеет приблизительно время второго блока, 1.333 мс, для подготовки освобождённого buffer. FEC/vocoder внутри IRQ не выполняются. При DMA error канал отключается; автоматического восстановления нет. Деструктор отключает канал и делает I2S TX mute.

### 12.2. Общий IRQ и прочие каналы

[gpdma.cpp](firmware/common/gpdma.cpp) обрабатывает один `DMA_IRQHandler`, ChibiOS ISR lock уже взят при вызове callback. TC handlers обходятся в порядке ch0…ch7, затем очищается status; error callbacks — отдельным проходом. `LPC_DMA_IRQ_PRIORITY=3`, системный tick ChibiOS — 1000 Гц. DMA обслуживает sub-ms IQ независимо от tick.

Резервирование каналов в проекте: ch0 SGPIO, ch2 I2S TX, ch3 I2S RX, ch4 ADC1/RSSI, ch5 ADC0/touch. **В самом DMR voice data path работают ch0 и ch2**; ch3 для микрофона не запускается, RSSI worker отсутствует. M0/UI может отдельно использовать периферию, не относящуюся к voice DSP. DMAMUX первоначально устанавливает M0 в `portapack.cpp`.

### 12.3. I2S и кодек

[audio.cpp](firmware/application/audio.cpp): I2S0 master, 16-bit words, stereo, `ws_halfperiod=15`, `txbitrate=7`, MCLK output enabled. TX request идёт по DMA2, FIFO depth threshold 4. `audio::set_rate()` меняет divider base audio clock через clock manager. Для 24 кГц stereo16 serial bit clock по формату равен 768 кГц.

M0 инициализирует codec/I2S до запуска приложения. Поддерживаются WM8731 и AK4951; выбор в [portapack.cpp](firmware/application/portapack.cpp) по обнаружению codec. I2C настраивает codec, но PCM по I2C не передаётся.

M4 сообщает `DmrVoiceStatusMessage` каждые примерно 0.5 с IQ-времени и немедленно при изменении `audio_active`. M0 по нему вызывает `audio::output::unmute()`/`mute()`: I2S mute + headphone/speaker enable/disable. Navigation mute имеет приоритет; M4 не должен самостоятельно включать усилитель в обход M0.

Смена частоты сбрасывает DSP и mute, выход из приложения делает audio stop, receiver disable, baseband shutdown. Общий shutdown M4 выключает audio DMA/NVIC/tick и переходит в 16-байтовый parking loop, расположенный вне перезагружаемых областей.

## 13. Сводная ведомость буферов

В таблице вложенные объекты показаны для понимания состава; суммировать все строки как независимые выделения нельзя.

| Буфер/состояние | Число × длина | Байты | Область | Producer → consumer |
|---|---:|---:|---|---|
| IQ DMA data | 4 × 2048 complex8 | 16384 | M4 heap в `0x10080000–0x10088000` | SGPIO DMA → RX copy |
| IQ LLI | 4 × 16 | 64 | M4 `.bss` | CPU init → DMA |
| IQ snapshot | 1 × 2048 complex8 | 4096 | fixed `0x10089000` | RX copy → decim0 |
| IQ decimation scratch | 1 × 256 complex16 | 1024 | shared `bb_data.dmr_voice.iq` | decim0 → decim1 → channel |
| Decim0 delay/taps/scale | 64 + 48 + 4 | 116 | внутри processor heap | RX only |
| Decim1 delay/taps/scale | 96 + 64 + 4 | 164 | внутри processor heap | RX only |
| Channel history | 2 × 32 complex16 | 256 | отдельный heap | RX only |
| Channel taps reversed | 32 complex16 | 128 | отдельный heap | RX only |
| RRC history | 41 float, используются 33 | 164 | внутри PHY heap | RX only |
| Sync samples | 93 float | 372 | внутри PHY heap | RX only |
| Burst sample history | 640 float | 2560 | внутри PHY heap | RX only |
| Pending bursts | 4 × 80 | 320 | внутри PHY heap | RX only |
| Timeslot tracker | 1 | 56 | внутри PHY heap | RX only |
| Burst для callback | 1 × struct | 80 | RX stack | PHY → синхронный callback |
| Extracted voice payload | 27 uint8 | 27 | RX stack | extractor → queue copy |
| Embedded LC raw | 128 uint8 + 2 unsigned | 136 | внутри call/processor heap | RX only |
| AMBE queue | 9 × 9 uint8 | 81 | внутри processor heap | RX → event loop |
| FEC output | 7 uint8 | 7 | event-loop stack | FEC → vocoder wrapper |
| Vocoder bit vector | 49 int16 | 98 | event-loop stack | wrapper → ASM |
| Decoded PCM frame | 160 int16 | 320 | event-loop stack | decoder → gain → ring |
| Vocoder persistent state | 1 × 0x800 | 2048 | M4 `.bss`, align 8 | event loop only |
| Vocoder reset image | 1 × 0x800 | 2048 | M4 code/rodata | reset → state copy |
| PCM ring | 640 int16 | 1280 | shared `bb_data.dmr_voice.pcm` | event loop → audio ISR |
| I2S DMA data | 2 × 32 uint32 | 256 | M4 `.bss`, align 4 | audio ISR → DMA |
| I2S LLI | 2 × 16 | 32 | M4 `.bss` | CPU init → DMA |

Кроме таблицы существуют небольшие stack arrays для sync correlation/refinement, EMB/LC/FEC, scheduler state, semaphore, queue counters и alignment. Они объясняют, почему сумма полезных массивов меньше полного `sizeof`/размера `.bss`. Для RAM budget использовать полные allocations из раздела 4, а не только payload bytes.

## 14. Задержки и требования реального времени

* IQ block: 0.833 мс; кольцо 3.333 мс, максимум три завершённых readable blocks.
* FIR chain + RRC: примерно `0.459 + 0.833 = 1.292 мс` групповой задержки по коэффициентам, без batching и discriminator phase reference.
* Burst извлекается только после накопления всех 132 symbols; шаг TDMA 30 мс, выбранная фаза обычно повторяется каждые 60 мс.
* Три AMBE frames одного burst представляют 60 мс речи, но приходят вместе.
* PCM startup prebuffer — 80 мс; первый burst даёт только 480 samples, поэтому для заполнения 640 требуется хотя бы часть следующего burst выбранной фазы.
* AMBE queue хранит максимум 180 мс ещё не декодированной речи, PCM ring — максимум 80 мс декодированной. Это разные ступени; их ёмкости не равны постоянной задержке воспроизведения.
* Audio DMA ping-pong — 2.667 мс, один refill deadline около 1.333 мс.

Точную end-to-end latency из этих величин одной суммой получить нельзя: она зависит от момента acquisition, прихода voice sync, заполнения очередей, длительности codec decode и I2S/FIFO phase. Фактическое CPU time PHY/vocoder, jitter IRQ и stack high-water нужно измерять на целевом железе. Здесь приведены вычисляемые интервалы, а не результаты runtime-профилирования.

RX имеет приоритет над vocoder; это защищает IQ от длительного AMBE decode, но не делает систему неограниченно устойчивой к перегрузке. При недостаточной средней производительности будут IQ misses, AMBE queue drops или PCM underrun.

## 15. Особенности PRALINE

Программная цепочка DMR, фиксированные 88 КиБ code / 32 КиБ data и snapshot `0x10089000` сохраняются. У LPC4330 больше локальной SRAM: bank `0x10000000` — 128 КиБ, bank `0x10080000` — 72 КиБ. Shared memory располагается по `0x10090000`, parking loop — `0x10091FF0`. Если ABI первых полей SharedMemory сохраняется, PCM/IQ scratch соответственно `0x10091068` и `0x10091568`; PRALINE добавляет diagnostic counters после scratch.

AFE отличается: MAX2831 и FPGA. `ClockManager::set_sampling_frequency()` выбирает максимальную частоту до 40 МГц с последующей степенью двойки FPGA decimation. Для 2.4576 МГц расчёт даёт `n=4`, AFE = 39.3216 МГц, decimation /16. RX CLK0/CLK1 настраиваются на 2×AFE; RX FPGA filters сбрасываются при смене частоты, quarter shift восстанавливается отдельно.

SGPIO использует дополнительный slice D как источник clock и external-clock mode; это условная ветка `#ifdef PRALINE` в `baseband_sgpio.cpp`. M4 всё равно получает complex8 с эффективной частотой 2.4576 МГц. Параметры AFE/FPGA не следует механически переносить на HackRF One или считать частью программной децимации /128.

## 16. Что переносить и как проверять

### 16.1. Границы модулей

1. **Hardware frontend:** предоставить непрерывный signed IQ stream с известным sample rate, ориентацией спектра и смещением канала; настроить физический AFE отдельно.
2. **IQ transport:** DMA ring + completion sequence + snapshot или другой доказуемо безопасный ownership protocol. Передавать discontinuity downstream.
3. **Channel selection:** три FIR и их коэффициенты/масштабы; если frontend сразу даёт центрированный 19.2 кГц IQ, эти ступени можно заменить, сохранив полосу, ориентацию и уровень без clipping.
4. **PHY:** `dmr/include`, `dmr/src/phy`, `burst.c`, receiver callbacks и allocator adapter. Вход — 19.2 кГц complex float, выход — burst в эфирном порядке.
5. **Voice/signalling:** `voice.c`, `embedded.c`, `data.c`, `call_info.*`, выбор относительной фазы и очередь кадров.
6. **FEC/vocoder:** `ambe_fec.*`, `decoder.*`, оба ASM файла и initial-state include. Контракт: 9 channel bytes → 49 codec bits → 160 PCM16/8 кГц.
7. **PCM/output:** gain, prebuffer/underrun policy, interpolator ×3 либо resampler под свой DAC, DMA ownership, codec mute/volume.
8. **Execution:** как минимум разделить urgent RX и expensive codec. Не переносить vocoder в IQ DMA ISR. При ARM/FPU обеспечить корректное сохранение контекста при вытеснении (`CORTEX_USE_FPU` в этом target включён).

Все фиксированные SRAM-адреса здесь — особенность LPC43xx image loader, а не требование DMR. На другом MCU можно использовать обычную linker placement, но DMA должен видеть свои buffers/LLI. Если у нового CPU есть D-cache, добавить соответствующий ownership/cache maintenance: текущий код не содержит универсального решения для cached DMA memory.

### 16.2. Проверки переносимой реализации

* Test tone на смещении +Fs/4: проверить знак переноса, выходную частоту и I/Q packing; затем zero-IF случай отдельно.
* Сравнить FIR output с исходным кодом на одинаковом IQ, включая rounding/saturation и границы последовательных блоков.
* Проверить 4 sync words, CFO, fractional timing, ±clock drift, пустой чужой слот и IQ discontinuity.
* Проверить burst bit order и средний AMBE frame, пересекающий sync gap.
* Проверить Golay A/B и scrambler на известных векторах; отдельно failure и незащищённую C.
* Сравнить 160 PCM samples эталонного vocoder с переносом, включая две 80-sample половины и reset state.
* Нагрузить RX во время codec decode; проверить, что snapshot не рвётся, sequence counter учитывает отставание, а epoch блокирует устаревший PCM.
* Проверить startup при 480/640 samples, underrun/rebuffer, queue overflow и refill I2S после смены phase.
* Измерить stack high-water обоих потоков/IRQ, heap reserve, худшее время PHY burst refinement и codec frame, а также IRQ latency.
* Проверить retune, navigation mute, teardown/reload и отсутствие записи DMA в уже перезагруженную память.

### 16.3. Существенные ограничения текущего приложения

Нет ручного TS/CC/talkgroup-фильтра, двух одновременных декодеров слотов, decrypt, полноценной BPTC/RS-коррекции full LC, непрерывного SRO-resampler, сложного PLC или автоматического восстановления DMA error. Нет передачи речи обратно в RF: «передача звука» здесь — локальный вывод в I2S/DAC. Эти функции при необходимости нужно проектировать отдельно, а не считать присутствующими из-за названий DMR/LC/FEC-модулей.
