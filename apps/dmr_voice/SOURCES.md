# DMR Voice: происхождение первого переноса

Источник — локальный Mayhem `../portapack-mayhem.strijar`, commit
`fd78b3b159f108d866931038dfdb2c6832ea447f`.
Из `firmware/baseband/vocoder/` перенесены `decoder.cpp`, `decoder.hpp`,
`vocoder_rx.S`, `vocoder_common.S`, `vocoder_asm.h`, `portable_decoder_state.inc`;
из `firmware/baseband/dmr/` — `ambe_fec.c`, `ambe_fec.h`.
Сохранены notices Copyright (C) 2026 Belousov Oleg aka R1CBU,
GPL-2.0-or-later; текст лицензии — [GPL-2.0](../../licenses/GPL-2.0.txt).
Initial-state таблица взята из того же каталога/commit вместе с decoder wrapper.
Общая лицензия PortaOS этим переносом не определяется.

Алгоритм не менялся. В обе ASM единицы добавлены `.type ..., %function` и
`.thumb_func` для глобальных `vocoder_code_N`: новый linker GCC 15 отвергал
межфайловые вызовы без ARM/Thumb type. Инструкции/таблицы не изменены.
C++ wrapper/header отформатированы по стилю PortaOS.
Нет Mayhem startup, RTOS, PRALINE/r9, GUI или RF-подсистемы.

## Вход и эталон

Шесть 72-битных channel frames в `frames.hpp` получены из `expected.dibits`
двух локальных fixtures в `../DMR/libdmr-wip/tests/vectors/`:

| JSON | SHA256 JSON | Запись и начало (complex sample) |
|---|---|---|
| `hackrf_ms_voice_01.json` | `ad708a24475cc9410edcd13a66fcc3a8cc6315941214030d1a2098793d4b2c41` | `recordings/dmr.iq`, 3400000 |
| `hackrf_ms_voice_low_01.json` | `4a7d17949cc3dfd73b1e05a671bc90698172cc9f24b1041fdff3da98577a8e4e` | `recordings/dmr_low.dat`, 7100000 |

Dibits развёрнуты старшим битом вперёд, из 264 бит удалены sync-биты [108,156),
оставшиеся 216 разделены на три 72-битных кадра. FEC всех шести даёт 0 исправлений.
Fixtures явно имеют `payload_verified_independently: false`: это проверка
эквивалентности переноса, а не доказательство разборчивой/открытой речи.
Две тройки из разных записей не являются непрерывной речевой последовательностью.

Эталон `tools/dmr_oracle/reference.pcm`: PCM16 LE, 960 samples / 1920 B,
SHA256 `eda3efeea0ccc9af670b22fd881b2dbaa0f4cd41b545721abbeea0c73b9cad24`,
FNV-1a `77fd6bad`. Получен исходным неизменённым Mayhem decoder под Cortex-M4 QEMU,
GCC 10.3; импортированный decoder под GCC 15.2 даёт побитно тот же PCM.

```sh
python3.11 tools/test_dmr_decoder.py
# Только для явной регенерации эталона из исходного Mayhem:
python3.11 tools/test_dmr_decoder.py \
  --reference ../portapack-mayhem.strijar/firmware/baseband \
  --toolchain /home/master/toolchain/gcc-arm-none-eabi-10.3-2021.10/bin
```

Oracle дважды выполняет reset/decode. Для переноса дополнительно вызывает
реальный `dsp_entry` через M4 PSP bridge: decode/stop, ранняя отмена, повторный
decode/stop; проверяет результат и возврат MSP/PSP/CONTROL. Это не эмуляция
двухъядерного LPC4320 mailbox или аппаратного Stop/Exit.
FEC host-тест проверяет 49 codec bits, исправление трёх ошибок A, отказ при
четырёх ошибках A, исправление B и отсутствие защиты C.

Дополнительно oracle моделирует Stop, попавший между проверкой условия и
ожиданием: выставляет pending IRQ1 с PRIMASK=1, без SEVONPEND. Payload WFI
возвращается без вызова обработчика. Это проверяет данный путь возврата,
но не является регрессией аппаратного сбоя WFE: старая WFE-версия в QEMU
тоже проходит, LPC4320 CREG/TXEV эта машина не эмулирует.

## Первый вывод звука

Аппаратные адаптеры PortaOS (не изменения Lacon):

- `boards/h4m/audio.cpp`: последовательности и поля из Mayhem
  `firmware/common/wm8731.{cpp,hpp}`, `ak4951.{cpp,hpp}`,
  `firmware/application/audio.cpp`, `clock_manager.cpp`,
  `firmware/common/i2s.hpp`, `portapack_hal.hpp`, `portapack_io.cpp`,
  `firmware/chibios-portapack/boards/PORTAPACK_APPLICATION/board.cpp`.
- `platform/lpc4320/audio_m4.cpp`: channel 2 / DMAMUX peripheral 10 из
  `portapack_dma.hpp`; I2S/DMA поля из `i2s.hpp`, `gpdma.hpp`,
  пример потока из `firmware/baseband/dmr/voice_output.cpp`.
- Copyright Jared Boone/ShareBrained (2014, 2017) и Belousov Oleg/R1CBU (2026),
  GPL-2.0-or-later; notices сохранены в адаптированных файлах.
- MMIO адреса сверены с локальными `../hackrf/firmware/libopencm3/include/libopencm3/lpc43xx/`
  `cgu.h`, `ccu.h`, `creg.h`, `i2s.h`, `gpdma.h`, `memorymap.h` и Mayhem
  `firmware/chibios-portapack/os/hal/platforms/LPC43xx/lpc43xx.inc` (CCU2).
  RGU reset с сохранением остальных reset-состояний — `lpc43xx.c` там же.

В первой короткой проверке применялся gain ×4 с насыщением и линейная интерполяция ×3, как в Mayhem
`dmr/voice_gain.hpp` / `voice_pcm.hpp`; потокового ring тогда не было. Все шесть
кадров заранее декодировались в один буфер приложения: 2883 stereo words,
включая плавный переход к нулю. Packed PCM FNV-1a `989ecbe5` проверялся
в Cortex-M4 QEMU; исходный PCM FNV `77fd6bad` не изменился.

Перед AMBE воспроизводится собственный опорный синус 1 кГц / 100 мс,
амплитуда 4096, с короткими краями и нулевым хвостом. Используется тот же
буфер. Это делает проверку аудиовыхода однозначнее: исходный PCM этих fixtures
очень тихий (peak 212 до gain), а две тройки кадров не являются речевой фразой.
Тон не выдаётся за результат декодирования DMR.

Новая модель `tools/dmr_oracle/audio_hw.cpp` запускает настоящий M4 audio service
с моделируемыми LPC-периферийными регистрами и реальным Cortex-M4 SysTick/WFI:
completion/error/timeout/cancel, очистка DMA pointers и отказ park при stuck
active. Она не доказывает правильность электрических I2S clocks, фактическое
наличие кодека и слышимый звук — это следующая аппаратная проверка.


## Непрерывная речь и streaming

`speech.hpp` содержит 178 последовательных 49-битных codec frames из
локального `../DMR/mbelib-testing/sample.amb` (1428 B, SHA256
`2315862e6e0f470936799b9b87cf4954dd692126fff58ce1256c2023d3b77498`).
Это запись формата DSD `.amb`: header 4 B, затем 178 записей по 8 B:
error tag (все 0), шесть байт MSB-first и последний бит в младшем разряде
седьмого байта. При переносе отброшены tags/header, последний бит сдвинут
в bit 7 для `dmr_vocoder::decode`. Вход — codec frames, не RF/PHY/channel bits;
старые шесть channel frames остаются отдельным FEC self-test без воспроизведения.
Источник включал COPYRIGHT mbelib (2010, ISC); полный notice сохранён в
`speech.hpp`. Другой код mbelib в прошивку не переносился.

Эталон `tools/dmr_oracle/speech-reference.pcm`: PCM16LE mono 8 kHz,
28480 samples / 56960 B / 3,56 s. SHA256
`43183d3e532d31e8d373525cf9c0d6fda8e60fd5c2050136cb524603ec3f36cc`,
FNV `808b18a7`. Получен исходным Mayhem в QEMU с GCC 10.3; импортированный
decoder с GCC 15.2 выдаёт те же байты. Автор/транскрипт речи в локальных
материалах не указан; разборчивость и темп на устройстве проверяет владелец.

Новый выход: gain ×2 с насыщением, непрерывная linear ×3 интерполяция с
сохранением previous sample между блоками, packed stereo. PCM words 86400: 3-word ramp к нулю и padding последнего блока до 60 ms; FNV `2e009add` проверен независимым преобразованием
эталонного PCM в Python и настоящим callback приложения под QEMU.
`tools/test_dmr_decoder.py` создаёт `build/dmr_oracle/speech-reference.wav`
(8 kHz raw decoded) и `speech-playback.wav` (24 kHz stereo, тот же gain/output).

Очередь PortaOS: три 1440-word блока с 4-word промежутками, всего 17328 B
app RAM; четыре resident LLI (3 PCM + silence). DMA читает готовые блоки,
producer переписывает только освобождённый и публикует его после завершения
заполнения. Нулевая конечная LLI защищает от повторения старого PCM. Late-link
race распознаётся даже при последующем end-of-stream. Нулевой блок после
последнего PCM добавляет 60 ms тишины. Нет app IRQ/RTOS или полной PCM-копии.
Владелец подтвердил непрерывный звук с правильным темпом, повторный запуск
и выход во время речи без зависания. Локальные reference LLI/control — Mayhem
`common/gpdma.hpp`, `baseband/audio_dma.cpp`, `baseband/dmr/voice_output.cpp`.


## Первый участок PHY: 19,2 kHz → burst

Из того же Mayhem commit перенесены в `phy/`:
`include/dmr/{phy.h,burst.h}`, `src/burst.c`,
`src/phy/{rx.c,discriminator.c,discriminator.h,matched_filter.c,matched_filter.h,
rrc_taps.inc,sample_ring.h,sync.c,sync.h,sync_detector.c,sync_detector.h}`.
Все исходные GPL-2.0-or-later/copyright notices сохранены. Алгоритмы неизменны;
в `phy.h` и `rx.c` create/destroy заменены caller-owned init/storage_size,
проверяется размер и выравнивание 8 B. `allocation.h`/ChibiOS не импортированы.
Состояние принадлежит вызывающему коду; скрытого глобального PHY state нет.
Импорт C сохранён как C из-за исходного C99 complex API; C++/GUI не менялись.

`tools/dmr_phy/{frontend.c,check.c,m4.c}` — проверочные программы.
`tools/test_dmr_phy.py` читает две CS8-записи из `../DMR/libdmr-wip/tests/vectors`:

- `hackrf_ms_voice_01.cs8`: SHA256
  `4e6881d2aba96c9c3b71ebd77c8c74a4e6e2cf2693ede716f4c93b308724d138`.
- `hackrf_ms_voice_low_01.cs8`: SHA256
  `851a3a06f7eebe543e66c9e69a9790076cee553bce266e6ec2637ec1cbe2f0b6`.

Метаданные/происхождение записей описаны выше. Скрипт проверяет SHA256 и
использует неизменённый внешний `libdmr-wip/tools/hackrf_frontend.c` с liquid-dsp
для 2 MHz/+18,75 kHz → CF32 19,2 kHz. Этот код не копируется в PortaOS и не
линкуется с firmware. Производные IQ/fixture header существуют только в build.
Host reference собирает исходные Mayhem PHY-файлы с calloc/free вместо ChibiOS;
алгоритмы те же. Port использует caller-owned storage. Проверяются одинаковые
132 dibit, относительный slot и позиции 623/735. Из этих bursts получаются
те же шесть 72-bit channel frames, для которых ранее проверен PCM oracle.
Это не новая проверка разборчивости речи, CC/SRC/DST или privacy.


## Фиксированный frontend 2,4576 MHz → 19,2 kHz

`frontend.{hpp,cpp}` адаптирует три ступени из того же Mayhem commit:
`baseband/dsp_decimate.{hpp,cpp}` (`FIRC8xR16x24FS4Decim8`,
`FIRC16xR16x32Decim8`, `FIRAndDecimateComplex`),
`common/dsp_fir_taps.hpp` (`taps_16k0_decim_0/1`) и
`baseband/proc_dmr_voice.cpp` (`channel_taps`). Copyright Jared Boone 2014
и Belousov Oleg 2026/GPL-2.0-or-later сохранены; общая лицензия не выбиралась.

API фиксирован на 128 входных IQ8: Fs/4 down, /8, /8, /2, один IQ16 на выходе.
Перенесены рабочие циклы Mayhem: mac_fs4_shift/mac_shift и варианты
shift_and_store/new_samples, scale_round_and_pack, mirrored ring и развёртка
по восемь MAC из FIRAndDecimateComplex. Packed операции соответствуют
`common/simd.hpp`; локальные inline ASM заменяют зависимости CMSIS/vec types,
а scalar ветка служит host-проверке. Первые две ступени используют SMLAD/SMLSD,
SMMULR/SSAT; channel — SMLSLD/SMLALDX с int64 accumulator. Константные taps
упакованы при компиляции, Fs/4 реализован перестановкой I/Q и знаком taps,
как в Mayhem. Нет отдельных memmove истории.

Вместо unique_ptr/heap используются first_[16] и second_[24] packed words,
channel_[64] (зеркальное кольцо) и head: объект 420 B. Временный выход первой
ступени — восемь uint32_t на стеке. API 128→1 сохранён; нет промежуточного
буфера на полный DMA block. Порядок taps, rounding/saturation и сброс всего
frontend после разрыва/retune прежние. Channel taps симметричны: reversed taps
Mayhem совпадают с текущим массивом. Неполные входные блоки не поддерживаются.

Первые две ступени round >>7 и >>15 (SMMULR с исходными scale), последняя
truncation >>16. sum(abs(taps)) = 32798/39426: исходные int32 accumulators
не переполняются на допустимых входах. Последняя ступень требует int64.
Copyright/license notices сохранены; общий framework/RTOS не переносился.

`tools/dmr_frontend/check.cpp` компилирует **исходный внешний** dsp_decimate.cpp
с исходными CMSIS/LPC43xx SIMD definitions через test-only `hal.h`.
Вместо heap исходному dynamic FIR предоставлен ограниченный oracle arena;
прошивка его не использует. На M4 сравниваются все выходные IQ16 samples
с переносом; host scalar проверяется по тем же FNV hashes.

`tools/test_dmr_frontend.py` читает те же два CS8 fixture (SHA256 проверяются),
сдвигает канал +18,75 kHz к нулю, делает SciPy resample_poly 768/625,
переносит на +Fs/4 и квантует IQ8 с gain 0,8. Это производные записи, а не
новый аппаратный захват при 2,4576 MHz. Оба потока по 196608 complex samples
проходят исходный/перенесённый frontend побитно одинаково на M4. Host PHY затем
находит исходные bursts с позициями 601/713; отличие от прежних 623/735 связано
с другой фильтрацией/задержкой входного frontend. Производные IQ остаются в build.
Затем выполняется прежний PHY host/M4 oracle. Полный frontend+PHY ещё не собран
в едином M4 app; производительность на LPC4320 и RF приём не проверены.


## LC и состояние вызова

Из того же Mayhem commit без изменений перенесены в `phy/`
`include/dmr/{data.h,embedded.h}` и `src/{data.c,embedded.c}`.
`call_info.{hpp,cpp}` адаптирует `dmr/call_info.{hpp,cpp}` и правила lifecycle
из `dmr/voice_output.cpp`: выбор относительной TDMA-фазы, boundary/reset,
защищённый EMB privacy и timeout 0,5 s. GPL-2.0-or-later и copyright сохранены.
ChibiOS, аудио IRQ/очередь и heap не импортированы.

В PortaOS CallInfo сам принимает bursts и время в samples 19,2 kHz;
state 176 B на M4. Ошибка/unsupported LC очищает сами SRC/DST, а не только
valid. Смена CC и privacy не позволяет собрать LC из старых фрагментов;
чужой slot не меняет выбранный вызов и не продлевает timeout. Разрыв между
selected bursts более 1728 samples сбрасывает LC/ID; это середина между
нормальным интервалом 1152 и пропущенным 2304, допускающая timing drift.
Дубликаты/устаревшие индексы игнорируются. Retune/IQ-loss требуют общего reset.

`tools/dmr_call/fixtures.c` собирается с **внешними** libdmr encoders и создаёт
только локальные тестовые bytes заголовков/terminator/embedded LC в build.
Encoder/RF TX не входят в app, радиопередачи нет. Дополнительно check.cpp
содержит четыре известных center words из
`../DMR/libdmr-wip/tests/burst/test_embedded.c` (test.yaml), ожидаемые
SRC 2500693 / DST 9; проверяется также single-bit correction embedded payload.
`tools/test_dmr_call.py` выполняет одни сценарии с перенесёнными и исходными
Mayhem C decoders на host и с переносом под Cortex-M4 QEMU. Reference здесь
относится к C декодерам: новая логика CallInfo проверяется тестами ожидаемого
поведения, не заявляется эквивалентной старому Mayhem wrapper.

Full LC BPTC в этом Mayhem не исправляет ошибки; целостность проверяется RS.
Privacy пока только EMB-флаг; PI header/service options и остановка реальной
PCM-очереди при privacy относятся к следующей интеграции. Синтетические LC
не подтверждают IDs живого RF-вызова; короткие реальные IQ fixtures содержат
voice sync и не заменяют такую проверку.


## Объединённый M4 payload и IQ self-test

Дополнительно перенесены без изменения из того же Mayhem commit
`dmr/include/dmr/voice.h` и `dmr/src/voice.c` в `phy/`. `receiver.{h,c}` —
тонкий C99 complex bridge по `dmr/receiver.{h,c}` с caller-owned init вместо
create/heap. `pipeline.cpp` адаптирует порядок выбора/сброса из
`dmr/voice_output.cpp`; copyright/GPL notices сохранены. Аппаратные службы
Mayhem и RTOS не импортированы.

`Pipeline` связывает frontend → PHY → CallInfo → voice extract → AMBE FEC →
существующий vocoder. Один 480-sample PCM buffer; все 3 FEC frame проверяются
до decode. Foreign slot/duplicate не заменяют PCM. Privacy, плохой FEC,
LC/data boundary, timeout и gap очищают pending PCM/vocoder; unread burst
вызывает sticky overflow и очищает PCM. Явный reset очищает всю цепь.
Один global vocoder означает только одного одновременно работающего producer.
CallInfo::process теперь возвращает признак принятого voice burst без известного
EMB privacy. Это не определение шифрования до первого EMB или из PI header.

`iq_fixture.iq16`: 1536 interleaved little-endian IQ16 samples, 6144 B,
SHA256 `d6142563fe08ed65be4e5061c0c15439dcfc7a018dbcf73a022673578d57f683`.
Это первый `hackrf_ms_voice_01` после уже описанного resampling и frontend;
`tools/test_dmr_frontend.py` заново получает CF32 и проверяет точное соответствие
упакованному IQ16. ASM `.incbin` помещает fixture в SRAM0 code/rodata.

`iq_test.cpp` сначала проверяет PRNG frontend hash `3b3f8bf0`, затем fixture
даёт 3 channel frames и PCM hash `32b01950`: первые 480 samples прежнего
`reference.pcm`, полученного исходным Mayhem. На устройстве этот короткий PCM
не воспроизводится: после self-test и reset идёт неизменённая речь 178 кадров
через прежнюю DMA-очередь. Pipeline создаётся placement-new в BSS, не в heap
или PSP; initializer с ненулевыми CallInfo fields не раздувает `.data` на 5 KiB.
Дополнительный libm/newlib использует 520 B `.data`.

`tools/dmr_oracle/pipeline.cpp` на M4 читает оба производных IQ8 через semihosting,
прогоняет полный pipeline и сравнивает PCM с известными channel frames,
декодированными после reset. Протокольные fixtures дополнительно проверяют
очистку pending PCM. Уже опубликованные DMA блоки здесь не используются:
непрерывный RX→audio поток и его аппаратный flush пока не подключены.
`test_dmr_decoder.py` также проверяет отмену IQ self-test, повторный вход через
реальный PSP bridge с guard в нижних 64 B стека 8192 B; это не замер stack peak.


## Resident service и flush

`platform/lpc4320/audio_m4.cpp` получил optional bounded AudioService и
quiescent flush. DAO.MUTE bit 15/STOP/RESET сверены с Mayhem `common/i2s.hpp`,
порядок lifecycle — с `dmr/voice_output.cpp`; GPDMA halt/ownership сохранены
из уже проверенного PortaOS сервиса. Нет новой RTOS/ISR или RF driver.

`tools/dmr_oracle/audio_hw.cpp` проверяет 18 stream-сценариев, включая
service/flush и данные в PCM. Только в oracle (`PORTAOS_ORACLE_PAYLOAD`)
проверяемый audio SRAM window перенесён с отсутствующего на MPS2 адреса
0x10080000 в writable QEMU RAM 0x20010000..0x20018000, отдельно от PSP/MSP
oracle. Это позволяет проверять заполнение, очистку и отсутствие старого
PCM при restart. В firmware диапазон остаётся SRAM1 0x10080000..0x10088000.
Peripheral registers моделируются, SysTick/WFI исполняются на Cortex-M4 QEMU;
электрический I2S/mute такой тест не подтверждает.

DMR добавляет тихий stream-probe: три блока тишины, service flush после начала
polling, проверка всех slots/gaps на ноль, затем прежняя речь. Поведение
подтверждено программно; владелец подтвердил новую сборку: «работает без изменений».

## Владение GPDMA перед RX

`platform/lpc4320/dma_m4.{hpp,cpp}` отделяет clock/reset общего контроллера
от audio channel 2. Reference того же commit: `firmware/common/gpdma.hpp`
(clock branch, reset 19, CONFIG и channel ACTIVE), `portapack_dma.hpp`
(SGPIO channel 0, I2S TX channel 2, DMAMUX peripheral 10),
`firmware/baseband/baseband_dma.cpp` (совместная работа RX и аудио).
В новом адаптере сохранён notice Jared Boone/GPL-2.0-or-later.
Mayhem HAL/IRQ dispatcher не импортирован.

Oracle моделирует enabled канал 0 и sticky TC/error, проверяет сохранность
его регистров, clock/config/reset и чужих DMAMUX bits на каждом MMIO-доступе.
Это проверка изоляции управления каналами, не эмуляция SGPIO или реальной
одновременной пропускной способности RX/audio. Полная физическая модель
LPC4320 в QEMU отсутствует.

## Компактное аудио и сравнение памяти с Mayhem

Размеры проверены по тому же локальному commit: `dmr/voice_pcm.hpp` задаёт
640 mono PCM samples (1280 B), `dmr/voice_output.cpp` — два DMA-буфера по
32 stereo words (256 B) и две LLI. `common/portapack_shared_memory.hpp` хранит
PCM и IQ scratch 1024 B в shared union; `common/memory_map.hpp` размещает
этот shared region в верхних 8 KiB SRAM0 на LPC4320. Эти 2304 B нельзя
приписывать к использованию 32 KiB SRAM1 Mayhem.

`dmr/rx_thread.cpp`: RX ring 4 × 2048 IQ8 = 16384 B, snapshot 4096 B по
0x10089000. В PortaOS этот адрес принадлежит PSP, поэтому адрес не переносится.
Готового DMR ELF/MAP Mayhem в соседнем build нет: размеры буферов и лимиты
linker здесь взяты из исходников, полный фактический footprint Mayhem не заявлен.

В текущем PortaOS DMA slots — 3 × (240 + 4) words = 2928 B, PCM кадр Speech
160 samples хранится на PSP между вызовами fill. Это собственный кооперативный
producer, не импорт IRQ/кольца Mayhem. Тон генерируется тем же streaming API.
Полезные speech samples/interpolation не изменены; после 85440 stereo words
идёт прежний ramp из 3 words и padding до 85680 words (10 ms slots), FNV
`d6e299dd`. Старый FNV `2e009add` выше относится к padding 60 ms версии.
Decoder speech hash `808b18a7` прежний. Эталонный WAV пересоздаётся скриптом
из PCM исходного Mayhem; SIMD/PHY/LC/decoder алгоритмы не изменены.

Oracle проверяет output bounds каждого fill, сохранение половины кадра,
окончание speech точно на границе слота, ramp в следующем слоте, отмену
половины кадра и тона, повторный вход с чистым producer state и PSP guard.
Все 18 DMA stream-сценариев используют новый 1 ms polling, включая отсутствие
AudioService callback. Это программная проверка, не замер реального времени.

## Очередь AMBE перед foreground decode

Reference: локальные `firmware/baseband/dmr/voice_output.hpp` и
`voice_output.cpp` Mayhem той же ревизии: девять AMBE frames, раздельные
producer/decoder и epoch. PortaOS реализует собственную очередь с короткими
PRIMASK-секциями без ChibiOS/mutex. При overflow инвалидируется очередь и
текущий decode, вместо простого отбрасывания нового кадра. PCM принадлежит
consumer; decoder reset отложен до foreground. Алгоритмы FEC/вокодера прежние.
Oracle проверяет PRIMASK и поколение до/после вызова decoder через linker wrap;
12 случаев выполняют RX-инъекцию настоящим PendSV из app PSP. Это не IRQ
LPC4320 и не доказательство временных гарантий live RX.


## Resident IRQ перед подключением RX

M0APP TXEV — IRQ1 по локальному Mayhem
`firmware/chibios-portapack/os/hal/platforms/LPC43xx_M4/lpc43xx_m4.h`.
Очистка latch нулём в CREG.M0APPTXEVENT (offset 0x400) сверена с
`firmware/common/lpc43xx_cpp.hpp`. Resident обработчики и dispatch — собственный
код PortaOS; ChibiOS scheduler/dispatcher не перенесён. SysTick только будит
существующий audio polling. QEMU использует настоящие IRQ1/SysTick, а LPC
CREG/DMA/I2S остаются программной моделью.


## RX DMA channel 0

Локальный Mayhem той же ревизии: `firmware/baseband/baseband_dma.cpp`
(четыре LLI, burst 1, word transfers, SGPIO master 0 / memory master 1),
`dmr/rx_thread.cpp` (active index из next LLI, snapshot до/после),
`rx_dma_backlog.hpp` (coalescing и максимум три читаемых блока),
`firmware/common/{gpdma.hpp,portapack_dma.hpp}` (channel 0, request 0 SGPIO14).
В `platform/lpc4320/rx_dma_m4.cpp` сохранены Jared Boone/Belousov Oleg notices.
ChibiOS, heap/thread и фиксированный адрес snapshot не переносились.
Дополнительно PortaOS отвергает неоднозначную задержку >= трёх block periods
по TIMER0; повторный TC с тем же индексом тоже fault вместо угадывания оборота.
MMIO сверено с `firmware/chibios-portapack/os/hal/platforms/LPC43xx/lpc43xx.inc`:
SGPIO base 0x40101000, REG_SS offset 0x100; IRQ2 — LPC43xx_M4/lpc43xx_m4.h.
Oracle реально исполняет IRQ2, но перемещение DMA и W1C являются моделью;
перезапись источника моделируется на границе post-copy проверки.


## SGPIO pre-r6

`platform/lpc4320/sgpio_m4.cpp` адаптирован из Mayhem той же ревизии:
`common/baseband_sgpio.cpp` (non-PRALINE slices A/H, RX OEN, DISABLE),
`common/gpio.hpp` и `chibios-portapack/boards/PORTAPACK_APPLICATION/board.cpp`
(pinmux 0..11), `application/portapack.cpp` (BASE_PERIPH от IDIVC),
`chibios-portapack/os/hal/platforms/LPC43xx/{lpc43xx.inc,lpc43xx.c}`
(CCU 0x718, reset 57, SGPIO offsets). Notice Jared Boone/GPL сохранён.
Собственные timeout/ownership проверки PortaOS и порядок arm/start/stop не
добавляют TX, ChibiOS, CPLD programming или проверку совместимости bitstream.


## Si5351C sample clocks

`boards/h4m/sample_clock.cpp`: локальные Mayhem `application/clock_manager.cpp`
(non-PRALINE, non-r9 set_sampling_frequency / clock_control_common),
`application/hw/si5351.hpp` (P1/P2/P3 encoding, MS_Group, R divider) и
`common/hackrf_hal.hpp` (CLK0 codec, CLK1 CPLD, CLK2 SGPIO). Сохранён notice
Jared Boone/GPL. Делитель 162+73/96 точный; новые настройки PLL не заимствуются,
используется уже установленная PortaOS PLLA 800 MHz. I2C transport повторяет
bounded START/STOP существующего PortaOS audio adapter.

CPLD: `hackrf/firmware/hackrf_usb/hackrf_usb.c` вызывает при старте
`cpld_jtag_sram_load`, а `hackrf/firmware/common/cpld_jtag.c` выполняет SRAM
write+verify. Это описание локального reference, не проверка версии firmware
владельца. PortaOS этих функций не вызывает. Mayhem `common/cpld_xilinx.cpp`
показывает отдельный SRAM-read/verify lifecycle; LCD сам по себе CPLD RF не проверяет.

### Pre-r6 RF power/SSP1 и IF clocks

`boards/h4m/rf_bus.{cpp,hpp}`: последовательность MCPWM VAA и pinout по
Mayhem `firmware/common/gpio.{cpp,hpp}`, RF path initial Receive/Mid/bypass
по `firmware/application/rf_path.cpp`, SSP1/MAX2837/MAX5864 по
`firmware/application/radio.cpp`, `firmware/application/hw/max2837.cpp`,
`max5864.cpp` и LPC43xx `spi_lld.c`. Reference revision прежняя
`fd78b3b159f108d866931038dfdb2c6832ea447f`, GPL-2.0-or-later,
Copyright Jared Boone (2014), Pezsma (2026); notices сохранены в исходнике.
При 200 MHz период PWM 512 ticks вместо 256 при ~96 MHz; начальный duty
4/512 вместо 2/256, паузы 200 us. Электрический soft-start пока не измерен.
IF CLK4/5 routing/phase/drive взяты из clock_manager.cpp/hackrf_hal.hpp;
MS4/MS5 /20 по Si5351 encoding. Подсистемы Mayhem целиком не импортированы.

### MAX2837 RX

`boards/h4m/max2837.{cpp,hpp}` — сокращённая RX-служба по локальному Mayhem
`firmware/application/hw/max2837.{cpp,hpp}` и `max283x.hpp`, revision
`fd78b3b159f108d866931038dfdb2c6832ea447f`, Copyright (C) 2014 Jared Boone,
ShareBrained Technology, Inc., GPL-2.0-or-later. Полное исходное уведомление
сохранено в .cpp; текст лицензии — `licenses/GPL-2.0.txt`.
32 константы получены из initial_register_values с изменениями MAX2837::init(),
поля упакованы явно вместо C++ bitfields. Сохранены LNA lookup, VGA encoding,
LPF latch и PLL /30 MHz с commit младшей дробной части последним. Нет TX API,
температурного датчика, калибровок, class hierarchy или mutable register map.
Диапазон LO сознательно ограничен 2,3–2,7 GHz (Mayhem допускает расширенные
2,17–2,74 GHz); для текущей DMR low-band схемы этого достаточно.

### RFFC5072 / pre-r6 low-band RX tuning

`boards/h4m/rffc5072.{cpp,hpp}` и mixer GPIO в `rf_bus.cpp` адаптированы из
Mayhem `firmware/application/hw/rffc507x.{cpp,hpp}`, `rffc507x_spi.cpp`,
`firmware/common/gpio.hpp`, revision `fd78b3b159f108d866931038dfdb2c6832ea447f`.
Copyright (C) 2014 Jared Boone, ShareBrained Technology, Inc.; GPL-2.0-or-later,
полное уведомление сохранено в rffc5072.cpp. 31 константа явно упакована из
`default_hackrf_one`, без изменяемой копии карты. Reset 1/5 us и формат serial
сохранены; добавлены паузы 1 us, readback и отказ вместо фиктивного успеха.

Расчёт low-band LO и routing — `application/tuning.cpp`, `rf_path.cpp`,
`radio.cpp`; RF−Fs/4 — `receiver_model.cpp`; Q_INVERT — `common/baseband_cpld.cpp`.
Используется именно pre-r6, не PRALINE/r9. Ограничение RF 100–1000 MHz выбрано
для первой DMR RX-службы; нет широкополосного SDK, TX и управления ANT_BIAS.

### HOST_SYNC_EN

`platform/lpc4320/sgpio_m4.cpp`: P4_8/GPIO5[12] input/pull-down по pre-r6
`firmware/chibios-portapack/boards/PORTAPACK_APPLICATION/board.cpp` (GPIO5 boot
и pin_setup_og), `firmware/common/gpio.hpp`. Поведение gating проверено по
`hackrf/firmware/cpld/sgpio_if/top.vhd`: HOST_CAPTURE требует enable и
(sync_latched или !HOST_SYNC_EN). Revision и GPL attribution прежние.

### RX PendSV consumer

`platform/lpc4320/rx_worker_m4.{cpp,hpp}` — собственная минимальная обвязка
Cortex-M4 PendSV для приоритетного RX-потребителя. Разделение DMA accounting,
RX producer и foreground vocoder соответствует локальному Mayhem
`firmware/baseband/dmr/rx_thread.cpp` (RX thread NORMALPRIO+20), но ChibiOS,
thread stack/scheduler и semaphore не переносились. Заимствований кода
планировщика нет; прежние notices RX DMA/SGPIO сохранены.

### Live IQ → PCM

`apps/dmr_voice/live_rx.{cpp,hpp}` — собственная связка существующих Pipeline,
resident RX и audio stream. Размеры ring/snapshot и разделение RX producer / speech
consumer сверены с Mayhem `firmware/baseband/dmr/{rx_thread.cpp,voice_output.cpp}`.
Новый код не импортирует ChibiOS, heap или вторую копию Pipeline.
Эталон stereo в oracle получен из первых трёх кадров исходного Mayhem
`tools/dmr_oracle/reference.pcm` (gain x2, interpolation 8→24 kHz).

### Включение live RX из GUI

`rf_bus::enable_rx()` соединяет ранее перенесённые RX-only controls:
MAX2837 ENABLE/RXENABLE при TXENABLE=0, затем MAX5864 command 0x02.
Порядок сверён с `firmware/application/radio.cpp::set_direction`, значения —
с `firmware/application/hw/{max2837.cpp,max5864.hpp,max5864.cpp}` того же Mayhem.
Notices/GPL attribution в rf_bus.cpp сохранены. GUI и mode/stop glue —
собственный код; используются существующие Lacon Spinbox/Slider/Button,
изменений Lacon или заимствования Mayhem GUI нет.

MAX2837 readback: исключение регистра 1 из init/tuning проверки взято из
`hackrf/firmware/common/max2837.c::max2837_regs_skip_verify` локального Mayhem.
Остальные исключённые там регистры (25,27,30,31) и ранее не входили в проверяемый
набор PortaOS. Записи регистра 1 сохранены; полное совпадение readback не требуется.

## Resident SGPIO: локальный набор исходников HackRF

По указанию владельца M4 resident использует непосредственно
[sgpio.c](../../third_party/hackrf_rx/common/sgpio.c) и
[gpio_lpc.c](../../third_party/hackrf_rx/common/gpio_lpc.c) из HackRF
`b80cddb56bbfd01c9a951dc5000826b53f463767`, без изменения исходников.
Copyright Great Scott Gadgets, Jared Boone, Benjamin Vernoux, Schuyler St. Leger;
GPL-2.0-or-later, исходные notices сохранены в локальных файлах.
Четыре заголовка libopencm3 взяты из прежнего вложенного submodule `cfc2f3451486f6f05cc5e05ff6b5308269980fe3`,
с собственными notices и [COPYING.LGPL3](../../third_party/hackrf_rx/libopencm3/COPYING.LGPL3).
Общая лицензия нового кода PortaOS этим не устанавливается.
Используются RX single-slice и GPIO Q inversion; pinmux и clocks остаются
адаптерами PortaOS по Mayhem pre-r6. Внешняя функция detected_platform задаёт
фиксированный профиль платы, не выполняет autodetect. USB, TX service,
CPLD programming и upstream startup не подключены.


## 2026-12-02 — mono PCM ring и удаление встроенного Test

platform/lpc4320/pcm_ring.hpp адаптирован из локального
../portapack-mayhem.strijar/firmware/baseband/dmr/voice_pcm.hpp,
Mayhem fd78b3b159f108d866931038dfdb2c6832ea447f; Copyright (C) 2026
Belousov Oleg aka R1CBU, GPL-2.0-or-later. Сохранены формула линейной интерполяции,
640-sample prebuffer/rebuffer и переход к нулю. ChibiOS заменён протоколом
foreground/IRQ с короткой защищённой публикацией целого 160-sample кадра.

Встроенный Test, iq_test.cpp, iq_fixture.S и iq_fixture.iq16 удалены по указанию
владельца. Описания этой fixture выше исторические. frames.hpp/speech.hpp и
reference PCM остаются входами программных oracle-проверок, не частью .app.


## 2026-12-02 — перенос управления pipeline из Mayhem

Reference: `fd78b3b159f108d866931038dfdb2c6832ea447f`, соседний
`../portapack-mayhem.strijar/firmware/baseband/`:

- `dmr/call_info.{cpp,hpp}` → `call_info.{cpp,hpp}` (имена/namespace/includes).
- `dmr/voice_output.cpp` → правила очереди/эпох/FEC/timeout/фазы в `pipeline.cpp`,
  сброс PCM без остановки DMA в `platform/lpc4320/audio_m4.cpp`.
- `proc_dmr_voice.cpp` → порядок block/FIR/settling/age/CC в `pipeline.cpp`.
- `dmr/rx_thread.cpp` → один RX owner, drain/retry в `live_rx.cpp` (PendSV).
- `dmr/receiver.c` → `portaos_dmr_color_code`; `dmr/voice_gain.hpp` → gain ×4.

Copyright (C) 2026 Belousov Oleg aka R1CBU, GPL-2.0-or-later; исходные notices
в перенесённых модулях сохранены. Прежнее упоминание gain ×2 выше историческое.
CallInfo проверяется против исходного класса Mayhem, скомпилированного вместе
с портом. Raw PCM reference не перегенерировался; новый stereo hash gain ×4:
`86f514f5`. ChibiOS/EventDispatcher/heap и аппаратные подсистемы целиком не импортировались.


## 2026-12-02 — удалена внешняя зависимость HackRF

Подмодуль hackrf удалён по указанию владельца. Его реально используемые два
C-файла и 11 заголовков перенесены без изменения байтов в third_party/hackrf_rx.
[Описание и лицензии](../../third_party/hackrf_rx/README.md),
[исходные пути и SHA256](../../third_party/hackrf_rx/manifest.json).
Упоминания подмодуля в предыдущей истории описывают прежнюю сборку.
После чистой сборки без checkout все загружаемые секции и BIN совпадают
с подтверждённой рабочей версией; build ID не изменён. Lacon не менялся.
