# Контейнер и lifecycle первого M4 payload

ABI остаётся 2. Формат `.app` — v2, без совместимости с v1. Все числа uint32 LE.

| Смещение | Поле |
|---|---|
| 0 | magic `PORTAPP\0` (8 B) |
| 8 | version = 2 |
| 12 | CRC карты/ABI/build-id |
| 16 / 20 | file size / segment count (1..8) |
| 24 / 28 / 32 | M0 Thumb entry / PSP begin / PSP end |
| 36 | CRC32 всего файла с обнулённым этим полем |
| 40 / 44 / 48 | M4 Thumb entry / PSP begin / PSP end; все 0 без DSP |
| 52 | segment table: по 20 B offset/address/file_size/memory_size/flags |

Flags: bit 0 code, bit 1 M4; остальных битов нет. Payload следует таблице без
дыр, BSS — memory_size минус file_size. M0 использует AHB1 и low ETB,
M4 — SRAM0/SRAM1; M4 entry только SRAM0, PSP только SRAM1. Каждый диапазон
проверяется до mapping, не пересекает банки, kernel или любой из двух стеков.
При `PORTAOS_APP_VERIFY=ON` CRC проверяется до загрузки и во втором проходе,
затем readback и zero BSS. Временно по запросу владельца default OFF: только
metadata validation, затем один проход payload без CRC/readback и zero BSS.

Layout CRC включает 11 слов из `tools/app_pack.py`/`storage/app_image.cpp`
и SHA1 build-id M0. M0 содержит ожидаемый SHA1 build-id M4 и проверяет его при
старте: app тем самым привязано к обоим ядрам. Любая пересборка ядра требует
пересборки apps. У M4 нет вызовов M0 C++ exports; Сервисные DSP callback pointers ведут
в resident M4 Flash; producer callback audio_stream живёт в M4 app и
заимствуется только на время синхронного вызова сервиса.

M0 загружает сегменты только при `running == 0 && request == response`.
Приложение вызывает `Context::dsp_start(dsp_cookie, mode)` после первого
успешного `gui.pump`; загрузчик сам DSP до GUI entry не запускает.
Start задаёт ненулевое generation, entry и PSP; M4 выставляет running и ACK,
затем вызывает payload. DSP публикует checksum перед frames, один раз после
всего набора; статус завершённого набора неизменен до Stop. Это ещё не
универсальный snapshot потоковой статистики.
M0 после возврата GUI app пишет stop_generation. M4 проверяет его между
кадрами и в ожидании WFI: M0 публикует Stop, затем DSB/SEV,
LPC4320 фиксирует TXEV в IRQ1 M4. В idle IRQ1 enabled, PRIMASK=1; WFI пробуждается
без вызова обработчика. Resident очищает Start latch/pending до ACK; после возврата PSP bridge очищает app entry/stack,
проверяет неизменность IRQ/VTOR и лишь затем публикует running=0 (park).
Start timeout 100 ms / Stop timeout 500 ms фатальны: память работающего или
неопределённого payload повторно не используется. Привилегированный app fault
тоже фатален; изоляции и принудительного восстановления нет.

Владение: bootstrap M4 задаёт общие clocks; M0 владеет LCD/input/SD,
GPIO/control latch и GUI heap. M4 payload не устанавливает app IRQ handlers и
не меняет clocks; I2S/DMA обслуживает resident M4 service по контракту ниже.
RF по-прежнему отсутствует.
GUI callbacks не передаются M4; app `GuiScope` уничтожает только M0-объекты,
после Stop уничтожается kernel `AppGui` и возобновляется браузер.

## Аудио: текущее расширение ABI 2

`Context::audio_prepare()` на M0 освобождает codec reset, проверяет WM8731
(ACK reset-write) или AK4951 (ACK и readback interface register), настраивает
PLL0AUDIO/I2S master 24 kHz и выход кодека. Возвращает 1/2 или отрицательную
ошибку. `audio_volume(0..10)` управляет codec volume, 0 — mute. M0 владеет
кодеком/I2C, PLL0AUDIO, pinmux и общим control latch. M4 принимает I2S output
во владение только после подготовки M0 и Start; M0 не меняет I2S до park.

`DspContext::audio_play(stereo_words, count)` — resident M4 service, count 1..4095,
буфер только SRAM1 ниже PSP. Однократный DMA channel 2 → I2S0 DMAREQ2,
без app ISR/descriptors. M4 SysTick временно будит WFI каждые 10 мс,
чтобы Stop/error/timeout не зависели от работоспособности I2S. В DSP PRIMASK=0,
resident IRQ1 подтверждает M0 TXEV, SysTick возвращается в polling loop.
Только проверка Stop и сам WFI кратко выполняются с PRIMASK=1, чтобы IRQ1
не был обработан между проверкой mailbox и засыпанием.
Timeout передачи 300 мс, остановки активного DMA 10 мс. По завершении/отмене
очищаются channel pointers/LLI/status, выключается SysTick, восстанавливается
только поле I2S0 DMAREQ2 в DMAMUX. Если любой DMA-канал остаётся enabled/active,
resident не публикует park.

После каждого короткого воспроизведения DSP возвращается и паркуется; GUI
остаётся открыт. Replay вызывает новый Start/generation после park и сброса
decoder. Loader при Exit выполняет codec mute → Stop/park → codec reset и
выключение audio PLL. DSP callbacks остаются в resident Flash. M0/M4 сборки
и apps должны обновляться вместе; номер ABI по-прежнему 2.


`DspContext::audio_stream(buffers, fill, cookie, service)` добавлен в ABI 2 (размер
DspContext тогда на ARM 28 B, теперь 40 B с RX DMA). `buffers` — выровненные 732 words SRAM1 ниже PSP;
три блока по 240 words, stride 244. `fill` — noexcept M4 producer:
возвращает ровно capacity words, 0=end, отрицательное=ошибка. Последний
блок дополняется нулями: укороченные блоки не допускаются, чтобы polling
успевал наблюдать переход между слотами. Не хранит переданный
буфер после возврата; должен завершиться до следующего перехода DMA (остаток меньше 10 ms)
и проверять Stop между кадрами.
Три блока заполняются до запуска DMA. Во время вывода заменяется только
освободившийся блок, до того как DMA перейдёт к хвосту очереди. Неподготовленный
хвост ведёт на resident zero-word (SI=0, 240 передач, LLI=0).

Сервис возвращает 0=end, 1=cancel, -1=invalid, -2=DMA error, -3=stall timeout,
-4=не удалось остановить DMA, -5=underrun/late publication, -6=producer error,
-7=service error; 2=flush завершён.
Timeout потока 300 ms без продвижения SRCADDR; SysTick 1 ms
с callback и без него. Callback/producer должны быть bounded: это не RT deadline.
Сервис не считает sticky TC одного блока завершением всего потока. End-of-stream
успешен только после последнего опубликованного PCM блока и нулевого хвоста.
Fill/service/cookie очищаются до возврата при quiescent DMA; resident LLI не лежат на PSP.
При -4 kernel отказывается park/unload. ISR/RTOS не добавлены, GUI остаётся M0.


Текущий M4 payload включает bounded Pipeline и self-test короткого IQ16.
На этапе AudioService размер DspContext был 28 B, ABI 2; однако audio_stream получил четвёртый
аргумент AudioService. Новые firmware и apps должны загружаться вместе:
M4 build-id изменился, старые бинарники несовместимы. IQ self-test выполняется до speech DMA,
кооперативно проверяет Stop и сбрасывает Pipeline перед возвратом.
Ошибки: -17 audio service, -21 PHY storage/init, -22 frontend self-test,
-23 IQ→PCM self-test, -24 silent DMA/flush self-test.
Отмена возвращает DSP success 0; GUI Exit возвращает 0 (штатный выход). Publish сохраняет
счётчик/hash непрерывной речи: 178 / 808b18a7 после успешного IQ self-test.


AudioService — `int32_t (*)(void*) noexcept`, тот же cookie, что у fill.
Вызывается до/после prefill, перед poll и после refill до публикации LLI.
0 продолжает поток, AudioFlush (2) требует остановки; другое значение даёт -7.
Stop проверяется до/после callback и имеет приоритет над его действием.
Callback не должен блокироваться, вызывать audio_stream повторно или писать
в уже опубликованные DMA buffers. Он может обслужить ограниченную порцию RX
и запросить flush, но сам live RX producer пока не подключён.

При flush активный вывод mute, затем halt/disable только канала 2 и FIFO reset.
Только после подтверждённого quiesce очищаются все 732 words, включая gaps.
Если запрос пришёл при prefill, DMA не запускается. При stuck DMA возвращается
-4, ownership сохраняется и RAM не очищается/не переиспользуется.
Результат 2 не означает end-of-stream: приложение сбрасывает producer state и
по необходимости запускает новый stream. Тихий DMR self-test проверяет 2 и
очистку buffers, затем запускает обычную речь с service=nullptr.

## Общий GPDMA перед интеграцией RX

Resident M4 один раз включает clock/reset GPDMA после запуска TIMER0 и до
старта M0. Наследованный enabled/active канал или timeout reset дают boot
error `e204`; такой контроллер не сбрасывается поверх активной передачи.
Контроллер остаётся включённым до перезагрузки. Audio Start/Stop/Flush
управляют только каналом 2, его TC/error flags и полем DMAMUX peripheral 10.
Изменения других полей DMAMUX во время AudioService сохраняются при возврате.
M0 не управляет GPDMA. IRQ2 включается только при явном rx_start.

Перед park проверяются ENABLE/ACTIVE всех восьми каналов, а также прежние
audio ownership/IRQ/VTOR условия; нарушение остаётся фатальным `e031`.
RX DMA transport и cleanup описаны ниже; SGPIO, физический захват IQ и
приоритетная доставка в Pipeline ещё предстоят. ABI остаётся 2, DspContext
расширен до 40 B; новый build-id требует firmware и оба apps вместе.


## Компактные буферы

Текущий stream использует 2928 B вместо прежних 17328 B. Каждый слот —
10 ms уже интерполированного stereo PCM, три слота и прежние 4-word gaps.
При prefill готовится 30 ms звука; producer получает один свободный слот.
Tone и speech используют один набор slots. Вокодер выдаёт 160 mono samples
на 20 ms; Speech хранит этот кадр на PSP и отдаёт по 80 samples за fill,
не декодируя повторно вторую половину. Финальный 3-word ramp выдаётся один раз,
в том числе когда последняя речевая sample заполнила слот точно до границы.

Изменение размера — несовместимый контракт buffers при сохранении ABI 2;
build-id требует обновления firmware/обоих apps вместе. Audio пока polling,
DMA ISR/RTOS нет. Mayhem использует PCM ring 640 samples и два DMA-слота
по 32 words с IRQ: перенос такой схемы связан с этапом приоритетного RX/audio
обслуживания. Текущие 10 ms slots — рабочий кооперативный этап, не обещание
RX deadline 0,833 ms. Владелец подтвердил текущую 10 ms сборку:
«Проверил — работает»; отдельные сценарии не перечислены.

## RX producer и foreground decoder

Pipeline хранит девять AMBE channel frames по 9 B вместо общего PCM[480].
Единственный RX producer может вытеснять единственный foreground consumer,
но не должен входить повторно; foreground init/reset требует остановленного RX.
Вызовы FEC и глобального вокодера принадлежат только consumer. Копирование
очереди и публикация счётчиков защищены коротким InterruptGuard, decode
сохраняет исходный PRIMASK вызывающего кода. Resident IRQ1/SysTick/IRQ2 подключены; RX producer пока не вызывает Pipeline.

`decode(pcm[160], generation)` выдаёт один кадр в память consumer. Reset,
privacy, gap, timeout и overflow очищают очередь и меняют generation, не
трогая in-flight decoder/PCM. Consumer сбрасывает decoder при новом поколении;
устаревший результат обнуляется. Перед публикацией в audio нужно ещё раз
проверить generation и выполнить flush при смене; эта связь с live audio
остаётся частью интеграции RX. Ошибка FEC старого поколения не очищает новый
вызов. ABI 2, resident imports и контейнер v2 не менялись.


## Resident IRQ lifecycle

`dsp_call` вызывается на MSP с PRIMASK=1, разрешает IRQ, вызывает прежний
PSP bridge и после возврата снова запрещает IRQ до park checks. Idle resident
сохраняет прежний masked WFI. IRQ1 и SysTick находятся во Flash и не содержат
app pointers; IRQ1 очищает только CREG.M0APPTXEVENT, Stop остаётся в mailbox.
По завершении audio SysTick выключен и pending очищен. Контейнер/ABI 2 прежние,
но resident build-id изменился: firmware и оба apps обновляются вместе.
IRQ2 DMA обслуживает только resident RX state; app callbacks ещё не подключены.


## RX DMA transport (без SGPIO/RF)

DspContext 40 B, ABI 2: `rx_start(ring)`, `rx_copy(snapshot, status)`, `rx_stop()`.
Ring — 4096 words = 8192 IQ8 pairs; snapshot — 1024 words = 2048 pairs.
Оба массива выровнены на 4 B, внутри SRAM1 до PSP, не пересекаются; status
не пересекается с ними. Ring borrowed до успешного Stop, snapshot только на
время copy. Один сериализованный caller, без одновременных start/copy/stop.
DspContext Start теперь подготавливает SGPIO pre-r6 перед DMA и разрешает
requests после arm; Stop отключает requests перед DMA halt. Caller обязан
заранее подготовить совместимый CPLD, sample clock и RF. Возврат 0 не
доказывает наличие IQ; RF/CPLD сервис не программирует.
Текущий self-test функций RX не вызывает и массивов пока не выделяет.

Start 0 означает armed DMA, не наличие IQ. IRQ2 (priority 0x40) обновляет
только resident счётчики; M0 TXEV/SysTick имеют 0xc0/0xe0. LLI читается без
разыменования непроверенного адреса. Copy возвращает 1 только для валидного
snapshot, 0 при отсутствии/отбрасывании, отрицательное при ошибке. Любой
результат кроме 1 запрещает обработку содержимого snapshot. `completed` и
`missed` — накопительные счётчики; при потере будущий consumer должен сбросить
Pipeline/audio generation. Эта связь ещё не подключена.

Между наблюдениями нельзя допускать три block periods: при неизвестной фазе
DMA это уже может скрыть полный оборот. Для фиксированных 200 MHz/2,4576 MHz
порог 499998 TIMER0 ticks (~2,5 ms); превышение, stalled source или неоднозначный
TC/LLI дают -3 и требуют stop/start. DMA error -2, invalid LLI -4.
Проверки active/sequence/time до/после copy не позволяют публиковать порванный
блок. Полные пропуски при -3 точно не считаются: это fault, а не ложный missed=0.

Stop маскирует IRQ2 и channel interrupts, выставляет HALT, ждёт ACTIVE не
дольше 10 ms с сохранением остальных IRQ, выключает канал, очищает только его
TC/error/pointers и восстанавливает своё поле DMAMUX/priority. При -5 ring и
ownership остаются заняты; park запрещён даже если ENABLE успел погаснуть.
Чужие channel 2 flags/mux/config не меняются. DspContext Stop останавливает SGPIO
перед низкоуровневым rx_dma_stop.


## SGPIO pre-r6

M4 настраивает BASE_PERIPH от того же IDIVC 200 MHz, что M4, CCU SGPIO и
reset 57. Clock/reset ожидания ограничены 10 ms; до ACK нет SGPIO/pinmux
доступа. Чужой активный BASE_PERIPH source или работающие inherited slices
не перенастраиваются. После Stop clocks остаются включены, pins — RX/disabled.
Срез A собирает по четыре байта, срез H формирует DMA request; выходами
служат только SGPIO10 DISABLE и SGPIO11 DIRECTION=0. SGPIO0..9 — входы,
SGPIO12/13 inversion/sync остаются задачей RF/CPLD adapter. PRALINE/r9 не поддержаны.
Stop проверяет чтением DISABLE/counters и сохраняет ownership при ошибке -6,
даже если DMA уже остановлен. Park проверяет и DMA, и SGPIO ownership.
API/размер DspContext прежние (40 B/ABI 2), build-id новый. Физический RX пока
не проверен, текущий app self-test SGPIO не вызывает.


## M0 RF preparation

Context M0 остаётся 48 B при ABI 2; последний callback теперь
`rf_prepare(uint32_t frequency, uint32_t lna_db, uint32_t vga_db)`.
Требует parked M4 и остановленных audio/RX DMA. Допустим RF 100–1000 MHz,
LNA 0..40/8 dB, VGA 0..62/2 dB; фиксированные Fs 2,4576 MHz и LPF 1,75 MHz.
Ошибочные аргументы (-8) отвергаются до I/O. Self-test callback пока не вызывает.

Prepare включает VAA/clock/SSP1, инициализирует MAX2837 и RFFC5072 с readback,
рассчитывает analog=RF−614400, LO2=2650000000−analog/7, LO1=analog+LO2.
RFFC5072 банк 2 выключается до записи PLL и включается после; GPO1 обоих
банков высокий, ANT_BIAS off. RX low-pass тракт включает первый смеситель,
Q_INVERT=1 исправляет low-band inversion перед DSP e^(-j*pi*n/2).
Это управление GPIO, не запись CPLD gateware. Совместимый CPLD — обязательное
предусловие; readback регистров не доказывает PLL lock или физический RX.

Успех оставляет MAX2837 standby и MAX5864 shutdown. RX/SGPIO/DMA ещё не
запускаются. Ошибки: -1 busy/precondition, -2 VAA, -3 clocks, -4 SSP,
-5 ADC command, -6 MAX init, -7 RFFC init, -8 arguments, -9 tuning.
Ошибки после начала prepare вызывают stop; если stop не удался, ownership
сохраняется, повторный prepare запрещён, launcher повторяет stop и при неудаче
останавливается с e034. Нельзя переиспользовать app memory до park M4.

CLK0 2,4576 MHz, CLK1/2 4,9152 MHz (CLK1 inverted), CLK4/5 40 MHz
(CLK4 inverted 6 mA, CLK5 normal 4 mA). PLLA/CLK7 проверяются без записи.
VAA включается до clock outputs. Для MCPWM APB1 временно получает 200 MHz
при выключенном I2C и маскированных IRQ; затем восстанавливается 12 MHz.
RFFC bus использует 9 address bits, два turnaround clocks на read, 16 data bits,
два idle clocks; паузы не менее 1 us на полупериод. INIT reset 1 us + settling 5 us.

Stop после M4 park/audio shutdown удерживает RFFC reset, выключает MAX2837,
ADC, clocks/SSP1 и VAA. Нет RF TX/антенного питания/записи Flash/SD/CPLD.
M4 DspContext остаётся 40 B, контейнер v2; firmware и оба apps обновляются вместе.

Перед запуском SGPIO M4 задаёт pre-r6 HOST_SYNC_EN: P4_8/FUNC7,
GPIO5[12] input, pull-down включён, pull-up выключен (SCU 0x1f).
Внешняя синхронизация не используется. Q_INVERT/P1_18 остаётся под управлением
M0; соседние направления GPIO5 не изменяются. Это настройка MCU, не запись CPLD.

## Приоритетный RX consumer

Текущий DspContext расширен с 40 до 44 B: последний callback
`rx_set_worker(RxWorker worker, void *cookie)` регистрирует единственного
RX-потребителя перед rx_start. ABI 2 и M0 Context 48 B прежние; sizeof/build-id
требуют пересборки firmware/apps вместе. Пока app этот callback не вызывает.

Регистрация только из Thread при остановленных SGPIO/DMA, без существующего
worker/pending PendSV. DMA IRQ2 (priority 0x40) обновляет accounting и ставит
PendSV (0x80); IRQ1=0xc0, SysTick=0xe0. PendSV вызывает worker(cookie) на M4 MSP.
Worker может прервать FEC/вокодер на PSP, но не себя; IRQ2 может прервать worker
и поставить следующий проход. Только worker вызывает rx_copy при регистрации.
Каждый проход должен быть ограничен; нельзя ждать, декодировать речь, вызывать
GUI, RX Start/Stop или повторно регистрировать worker из обработчика.

Failed Start при незапущенном RX удаляет зарегистрированный worker. Повторный
Start уже работающего RX не отменяет действующего consumer. Stop из Thread
сначала удаляет callback/cookie и pending PendSV, восстанавливает его priority,
затем останавливает SGPIO/DMA. Если DMA не остановилась, её ownership/ring остаются
занятыми, хотя app callback уже снят. Worker, оставленный при возврате payload,
или pending PendSV запрещают park (e031). M4 MSP остаётся 4096 B; пиковый стек
реального PHY в PendSV и его время выполнения ещё предстоит проверить.

## M4 live IQ/audio

Текущий DspContext — 48 B, добавлен uint32_t mode: 0=self-test, 1=DMR live.
Resident передаёт mode из Start mailbox, M0 GUI выбирает Test=0/RX=1.
Неизвестный mode отвергается на обоих ядрах. Self-test и live используют один Pipeline,
реконструируемый только при quiescent RX/decoder. M0 Context теперь 52 B.

live_rx регистрирует PendSV consumer, запускает RX и audio stream. Consumer
копирует до трёх complete blocks по 2048 IQ8 за вызов, вызывает frontend/PHY,
но не FEC/vocoder. Изменение missed сбрасывает Pipeline даже при copy=0;
ошибка RX запоминается и завершает audio с последующим RX stop.
Во время audio SysTick будит worker раз в 1 ms, чтобы отсутствие DMA IRQ
не скрывало остановку IQ; rx_copy обнаруживает service-gap/stall.

Foreground декодирует по 160 PCM samples; при пустой очереди выдаёт тишину.
Gain x2/saturation, линейная интерполяция 8→24 kHz, packed stereo. Проверка
поколения до публикации и audio service требуют flush при смене epoch.
Flush останавливает/очищает audio DMA, сбрасывает локальные PCM position/ramp
и перезапускает output; RX продолжает работать. Это программная реакция в
service loop, а не мгновенное аппаратное mute в момент RX IRQ.

publish в live передаёт обработанные IQ blocks и missed blocks. Ошибки:
-30 Pipeline init; -31 context; -32 worker registration; -40+RX error;
-50+audio error; -60 RX stop failed. Отмена возвращает 0 после успешного stop.
При failed stop Pipeline/ring не сбрасываются; resident запрещает park.
RF/ADC и audio clocks должны быть готовы до входа в live mode.


## M0 live controls

Context M0 52 B: dsp_start(cookie, mode) и добавленный dsp_stop(). ABI 2,
контейнер v2; sizeof/build-id отвергают старые apps. mode передаётся отдельным
полем в конце CoreLink, прежние смещения audio diagnostics сохранены.
mode=1 требует успешного rf_prepare; launcher включает MAX RX/ADC до M4 Start.
mode=0 выключает RF. dsp_stop ждёт DMA/IRQ quiescence и park, затем выключает
RF, сохраняя подготовленный codec для следующего режима. Fatal e033/e034
не допускает повторного использования RAM при неподтверждённой остановке.
Частота применяется только кнопкой RX; Test/Stop/Exit проходят тот же stop path.
RX status frames/checksum отображаются как IQ blocks/Lost, а отрицательный
результат — RX stopped: N. Все аппаратные ограничения сохраняются.


## Fatal M4 snapshot

Размеры ABI не изменены. `DspStatus::result == DspFatal (-1000)` означает
терминальную ошибку M4, а не park: running остаётся 1, RAM нельзя освобождать.
Для exception audio[0..3] содержат CFSR, stacked PC, stacked LR,
(interrupted IPSR << 16) | handler IPSR. При resident halt это status,
RX control, RX channel config, RX destination. Snapshot публикуется
перед sentinel через DMB; M0 читает результат с acquire barrier.
GUI показывает C/P/L/X и требует reset, продолжая pump без Stop/Exit/reload.
Ранний boot fault сохраняет только LED indication; mailbox до RAM probe не трогается.


При RX DMA ошибке -42/-43/-44 после успешного park diagnostic audio[4]
содержит control/destination/LLI/config до очистки RX channel. GUI показывает
код в строке кодека и C/P/L/X под ним. Размеры ABI не изменены.
HALT timeout больше не пропускает очистку ENABLE. После abort проверяются
ACTIVE/ENABLE/ENBLDCHNS; при timeout ресурсы остаются заняты, park запрещён.


## Уточнение порядка SGPIO/DMA

Текущий Start: подготовить SGPIO → включить slices при HOST_DISABLE=1 →
вооружить DMA → HOST_DISABLE=0. Текущий Stop: снять worker → HALT/disable DMA
с проверкой quiescence → HOST_DISABLE=1 и остановка slices → park.
При failed DMA Stop SGPIO не останавливается и ownership не снимается.
Это заменяет прежний порядок pause SGPIO до DMA Stop; ABI/карта памяти прежние.


## 2026-12-02 — текущий mono RX API

Встроенный Test удалён; DMR принимает mode=1 (RX), mode=0 больше не является
DMR self-test. DspContext (ABI 2) дополнен audio_pcm_rx(int16_t*, AudioPcmFill,
void*, AudioService). Storage: 640 mono PCM16 на 8 кГц. Fill получает capacity=160,
возвращает 160 для готового кадра, 0 при отсутствии кадра, отрицательное при ошибке.
0 не означает EOS; вывод непрерывен до Stop/error. IRQ интерполирует ×3 в
stereo 24 кГц; prebuffer/rebuffer 640 samples. После fill повторно проверяется
service/generation до публикации под одним InterruptGuard. AudioFlush теперь
очищает PCM/interpolation и два stereo DMA буфера на месте, не освобождая storage
и не перезапуская DMA. Stop/error освобождают storage только после остановки
DMA/IRQ; failed quiesce сохраняет владение. Firmware и приложения
обновляются вместе; build-ID binding сохранён. Исторические описания Test выше
не являются текущим контрактом. Подробный статус: ../../TODO_DMR.md.

Добавлен DspContext::audio_pcm_reset() noexcept, resident callback для RX owner.
Это немедленная очистка PCM при смене поколения, как reset_audio в Mayhem;
вне активного audio_pcm_rx callback ничего не делает. DspContext на M4 — 60 B.
RX-copy/PHY вызывается только из PendSV; AudioService проверяет error/epoch,
не выполняет IQ work и должен быть безопасен при маскированных IRQ.
Описания перезапуска DMA при Flush выше исторические; для legacy audio_stream
прежний quiesce-контракт сохранён. ABI остаётся 2, контейнер v2; приложения и
firmware согласуются через sizeof и build ID.


## 2026-12-02 — автозапуск и live retune

GUI запускает mode=1 после первого pump и успешной подготовки codec.
Context M0 дополнен rf_retune(frequency, lna_db, vga_db), размер ARM 56 B.
DspContext M4 дополнен rx_configuration()/rx_configured(sequence), размер 68 B.
CoreLink содержит отдельные request/ACK sequence для retune, размер 180 B;
оба значения обнуляются только при новом Start. ABI 2 и .app v2 сохранены,
same-build binding требует совместного обновления firmware/apps.

На изменение частоты GUI делает codec mute → rf_retune → восстановление volume.
Resident перенастраивает существующие RFFC5072/MAX2837, не останавливая ADC,
sample clocks, SGPIO или audio/RX DMA; MAX временно в standby при записи PLL.
После RF настройки M0 публикует sequence и ждёт ACK до 100 ms. RX owner на M4
сбрасывает PHY/AMBE/PCM/CC/IDs, сохраняет FIR, задаёт settling 20 ms, публикует
пустой signalling и ACK. Декодируемый старый кадр отменяется через PCM epoch.
ACK означает выполненный reset, а не захват DMR или подтверждение PLL lock.

rf_retune: -8 неверные параметры, -10 RX ещё не готов, -9 ошибка RF настройки,
-11 нет ACK reset. При любой ошибке GUI оставляет mute и вызывает штатный Stop;
RF clocks выключаются только после park. При раннем вводе частоты после Start
GUI ждёт первого обработанного IQ block. Последнее значение применяется после
готовности. Кнопок RX/Stop нет: приём начинается при входе, Exit сохраняет
штатную остановку/park через launcher. После ошибки повторный запуск — через
выход и вход в приложение. Моментальный бесшовный переход аудио не обещается: новую
частоту требуется синхронизировать и наполнить PCM prebuffer.


## 2026-12-02 — история вызовов без изменения ABI

RxSignalling::flags bit 4 = RxCallActive: выбрана фаза и ещё не истёк
существующий voice timeout 0.5 s. Header/voice устанавливают признак,
терминатор/reset/retune/gap/timeout сбрасывают вместе с очисткой PCM.
Это активность выбранного вызова, а не наличие PCM в данный момент.
M4 публикует изменения активности/валидности/CC/ID сразу после IQ block;
периодические счётчики остаются с периодом 600 блоков. Размеры IPC/ABI прежние,
resident BIN побайтно прежний: изменить нужно только dual-core dmr_voice.app.

GUI держит пять завершённых записей и текущего кандидата в RAM. При первом
полном CC/ID обновляет только верхнюю из пяти отдельных Label высотой 18 px.
Остальные строки заморожены во время вызова. Последние валидные уточнения
сохраняются в RAM до окончания. По окончании кандидат вставляется сверху,
только если отличается от последней завершённой записи по CC/source/destination;
самая старая из пяти вытесняется. При retune сохраняется завершённый кандидат.
Без полных CC/ID запись не добавляется; при Exit история не сохраняется на SD.
Перед каждым set_text сравнивается текст, поскольку Lacon инвалидирует даже
неизменившуюся строку. Отрисовка первой строки при позднем embedded LC может
попасть уже на речь; отсутствие слышимого эффекта требует проверки владельцем.
