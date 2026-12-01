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
Приложение вызывает `Context::dsp_start(dsp_cookie)` после первого
успешного `gui.pump`; загрузчик сам DSP до GUI entry не запускает.
Start задаёт ненулевое generation, entry и PSP; M4 выставляет running и ACK,
затем вызывает payload. DSP публикует checksum перед frames, один раз после
всего набора; статус завершённого набора неизменен до Stop. Это ещё не
универсальный snapshot потоковой статистики.
M0 после возврата GUI app пишет stop_generation. M4 проверяет его между
кадрами и в ожидании WFI: M0 публикует Stop, затем DSB/SEV,
LPC4320 фиксирует TXEV в IRQ1 M4. IRQ1 enabled, PRIMASK=1; WFI пробуждается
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
без app ISR/descriptors. M4 SysTick временно будит masked WFI каждые 10 мс,
чтобы Stop/error/timeout не зависели от работоспособности I2S. PRIMASK остаётся
1; NVIC IRQ1 сохраняется для M0 TXEV, обработчики не исполняются.
Timeout передачи 300 мс, остановки активного DMA 10 мс. По завершении/отмене
очищаются channel pointers/LLI/status, выключается SysTick, восстанавливается
DMAMUX. Если DMA остаётся active, resident не публикует park.

После каждого короткого воспроизведения DSP возвращается и паркуется; GUI
остаётся открыт. Replay вызывает новый Start/generation после park и сброса
decoder. Loader при Exit выполняет codec mute → Stop/park → codec reset и
выключение audio PLL. DSP callbacks остаются в resident Flash. M0/M4 сборки
и apps должны обновляться вместе; номер ABI по-прежнему 2.


`DspContext::audio_stream(buffers, fill, cookie, service)` добавлен в ABI 2 (размер
DspContext на ARM 28 B). `buffers` — выровненные 4332 words SRAM1 ниже PSP;
три блока по 1440 words, stride 1444. `fill` — noexcept M4 producer:
возвращает ровно capacity words, 0=end, отрицательное=ошибка. Последний
блок дополняется нулями: укороченные блоки не допускаются, чтобы polling
успевал наблюдать переход между слотами. Не хранит переданный
буфер после возврата; должен укладываться в 60 ms и проверять Stop между кадрами.
Три блока заполняются до запуска DMA. Во время вывода заменяется только
освободившийся блок, до того как DMA перейдёт к хвосту очереди. Неподготовленный
хвост ведёт на resident zero-word (SI=0, 1440 передач, LLI=0).

Сервис возвращает 0=end, 1=cancel, -1=invalid, -2=DMA error, -3=stall timeout,
-4=не удалось остановить DMA, -5=underrun/late publication, -6=producer error,
-7=service error; 2=flush завершён.
Timeout потока 300 ms без продвижения SRCADDR; SysTick 10 ms при service=nullptr,
1 ms с callback. Callback/producer должны быть bounded: это не RT deadline.
Сервис не считает sticky TC одного блока завершением всего потока. End-of-stream
успешен только после последнего опубликованного PCM блока и нулевого хвоста.
Fill/service/cookie очищаются до возврата при quiescent DMA; resident LLI не лежат на PSP.
При -4 kernel отказывается park/unload. ISR/RTOS не добавлены, GUI остаётся M0.


Текущий M4 payload включает bounded Pipeline и self-test короткого IQ16.
Размер DspContext остаётся 28 B, ABI 2; однако audio_stream получил четвёртый
аргумент AudioService. Новые firmware и apps должны загружаться вместе:
M4 build-id изменился, старые бинарники несовместимы. IQ self-test выполняется до speech DMA,
кооперативно проверяет Stop и сбрасывает Pipeline перед возвратом.
Ошибки: -17 audio service, -21 PHY storage/init, -22 frontend self-test,
-23 IQ→PCM self-test, -24 silent DMA/flush self-test.
Отмена возвращает DSP success 0; GUI Exit остаётся 42. Publish сохраняет
счётчик/hash непрерывной речи: 178 / 808b18a7 после успешного IQ self-test.


AudioService — `int32_t (*)(void*) noexcept`, тот же cookie, что у fill.
Вызывается до/после prefill, перед poll и после refill до публикации LLI.
0 продолжает поток, AudioFlush (2) требует остановки; другое значение даёт -7.
Stop проверяется до/после callback и имеет приоритет над его действием.
Callback не должен блокироваться, вызывать audio_stream повторно или писать
в уже опубликованные DMA buffers. Он может обслужить ограниченную порцию RX
и запросить flush, но сам live RX producer пока не подключён.

При flush активный вывод mute, затем общий DMA halt/disable и FIFO reset.
Только после подтверждённого quiesce очищаются все 4332 words, включая gaps.
Если запрос пришёл при prefill, DMA не запускается. При stuck DMA возвращается
-4, ownership сохраняется и RAM не очищается/не переиспользуется.
Результат 2 не означает end-of-stream: приложение сбрасывает producer state и
по необходимости запускает новый stream. Тихий DMR self-test проверяет 2 и
очистку buffers, затем запускает обычную речь с service=nullptr.
