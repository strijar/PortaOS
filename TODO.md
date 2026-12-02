# PortaOS — актуальный план

**Аппаратно подтверждено владельцем:** M0 GUI с профилем 200 MHz,
работающий ввод, запуск hello с `M4 link OK`, выход `APP returned 42`
и повторный запуск. Чёрный экран и отсутствие ввода устранены:
исправлены порядок I2C START и источник input IRQ (RITIMER вместо SysTick).
Диагностическая история сохранена в BRINGUP.md.

Текущий разрешённый этап по последним указаниям владельца — DMR Voice
по TODO_DMR.md: после проверки PHY/DMR на записи IQ и audio flush self-test
текущий шаг — этап 4, аппаратная проверка подключённого live RX → DSP → audio.
AGENTS.md синхронизирован с этой архитектурой и текущим этапом. ABI остаётся 2;
совместимость старых бинарников не нужна.

- [x] Разделены M4 boot/resident и M0 GUI, сборка/ISA/linker/стеки.
- [x] Реализован профиль Si5351 CLK7 40 MHz → PLL1 100/200 MHz,
  SPIFI 100 MHz; переход в SRAM, запуск M0 после RAM probe.
- [x] Lacon, SD/FAT, LCD/input, loader и hello собраны для M0 soft-float.
- [x] Реальный M0→M4 ping с sequence/таймаутом; CPUID/handshake до GUI.
- [x] ABI 2, новая карта app (AHB1 + нижние 8 KiB ETB), same-build imports.
- [x] Сборка, 18 host-тестов, ELF/векторы/PSP/импорты/ошибочные карты проверены.
- [x] Владелец подтвердил ввод, hello, M4 link OK, Exit 42 и повторный запуск.
  Отдельного подтверждения Rescan в новой сборке не сообщено.
- [x] Первый DMR app: M0 GUI, M4 decoder/FEC, единый контейнер v2 при ABI 2.
- [x] Start/Stop/park с generation, таймаутом и привязкой к M4 build-id.
- [x] 19 host-тестов: двухъядерный контейнер/loader и повреждённые FEC frames;
  QEMU: 960 samples совпадают с исходным Mayhem, reset и PSP возврат проходят.
- [x] Удалены LED stage-пробы нормального boot, сохранены фатальные LED-коды.
- [x] Владелец подтвердил DMR PCM OK / Exit 42 / повторный вход / hello.
  До окна DMR проходит около 15 секунд.
- [x] По запросу владельца временно отключены CRC payload и readback RAM:
  `PORTAOS_APP_VERIFY=OFF`, загрузка одним проходом. FAT переиспользует секторный буфер.
- [x] Владелец подтвердил сокращение загрузки до 2 секунд; отрисовка DMR
  заметно медленнее hello.
- [x] По запросу владельца DSP запускается приложением после первой успешной
  отрисовки. Первое ожидание WFE вызвало регрессию Exit на устройстве.
- [x] Исправлено ожидание на WFI для enabled/masked IRQ1; Start latch
  очищается до ACK. QEMU проверяет Stop с pending IRQ и повторный вход.
- [x] Владелец подтвердил исправленный Exit и повторный запуск после WFI:
  всё работает, зависаний нет. Прежняя WFE-регрессия устранена.
- [x] Первый аудиопуть: M0 WM8731/AK4951 probe, codec volume/mute/reset и
  PLL0AUDIO; M4 I2S/GPDMA one-shot, timeout/cancel/quiesce; Replay в DMR GUI.
- [x] 20 host-тестов и QEMU: PCM/interpolation, Replay, отсутствие кодека,
  DMA completion/error/timeout/cancel и запрет park при stuck active.
- [x] Первый аппаратный тест аудио: владелец сообщил `Audio DMA error`,
  зависание при Exit без мигания RX, кодек «WM8732» (название со слов владельца).
- [x] Исправлена гонка: I2S STOP снимается с DSB до включения DMA.
  CCU audio отключается до base/PLL; при раннем PLL failure не трогаем CCU.
  Для audio/DMA ветвей используются отдельные AUTO/RUN writes.
- [x] QEMU-регрессии до исправлений падали с кодами 10 (FIFO STOP) и 51
  (CCU без base clock), после исправлений проходят, включая codec restart.
  20 host-тестов и сборка/ELF проверки проходят; аппаратное исправление не подтверждено.
- [x] Владелец подтвердил: DMA error сохранилась, Exit больше не виснет,
  браузер показывает `APP DSP failed`. Причина DMA error ещё не установлена.
- [x] Добавлен временный снимок source/control/config/I2S state до очистки
  DMA; GUI показывает S/C/F/I после park. 20 host-тестов проходят (проверены
  значения текста и высота), QEMU проверяет сохранение снимка после cleanup.
- [x] Получен снимок S=10080034 C=864a495b F=00000a94 I=00000007:
  остаток 2395 из 2403, восемь записей, канал disabled. Burst был 32 слова.
- [x] Burst уменьшен до четырёх слов (код 1) при TX depth 4 и FIFO 8.
  Модель переполнения падает со старой настройкой, проходит с новой;
  20 host-тестов, QEMU PCM и сборка проходят. Это кандидат на исправление,
  аппаратно причина/результат пока не подтверждены.
- [x] Владелец подтвердил Playback complete после burst 4, но встроенный
  динамик молчит, в том числе Volume 10 + Replay. DMA-сбой больше не наблюдается.
- [x] Найдена ошибка SCU: адреса P6_0/1/2 вместо P3_0/1/2 (stride 0x80).
  Исправлены три pinmux адреса; регрессия до исправления падает (exit 53),
  после проходит и проверяет сохранность P6. Сборка, 20 host-тестов, QEMU проходят.
- [x] Владелец подтвердил тон и шумоподобный короткий PCM после исправления SCU.
  Это подтверждение аудиовыхода, не разборчивой речи или её темпа.
- [x] Непрерывный fixture: 178 codec frames из локального mbelib-testing/sample.amb,
  3,56 s, PCM сравнен побитно с исходным Mayhem (FNV 808b18a7).
- [x] M4 audio_stream: три app PCM-буфера по 60 ms, resident LLI-очередь с
  конечным нулевым блоком. Запоздалый producer даёт тишину/явный underrun;
  не повторяется старый PCM. Noexcept fill callback, без ISR/RTOS.
- [x] Сборка и 20 host-тестов проходят; QEMU проверяет PCM/interpolation,
  нормальный/короткий поток, underrun, гонку tail LLI, DMA error, timeout,
  producer error, Stop во время речи, повторный запуск и очистку DMA.
- [x] Владелец подтвердил непрерывный звук, правильный темп, повторный запуск
  и Exit во время речи без зависания; приложение возвращало `-5`.
- [x] Обычная отмена воспроизведения теперь возвращает `42`, реальные ошибки
  сохраняются. Сборка и 20 host-тестов проходят, включая ранний Exit и Exit
  при работающем DSP. BIN и hello побитно прежние; обновить только DMR app.
- [x] Владелец подтвердил исправленный Exit `42` на устройстве.
- [ ] Отдельная проверка mute, Replay и hello после потокового DMR пока
  не подтверждена владельцем.
- [x] Первый участок этапа 3: PHY 19,2 kHz (discriminator/RRC/sync/burst)
  перенесён из Mayhem с caller-owned storage вместо ChibiOS allocation.
- [x] Две реальные IQ-записи: все 132 dibit и позиции bursts совпадают с
  исходным Mayhem/JSON; шесть channel frames совпадают с FEC/PCM fixtures.
  Host проверяет chunk/reset/NaN/Inf/silence; Cortex-M4 QEMU — оба bursts,
  reset/restart и сброс посреди burst. PHY state: M4 3608 B, host 3640 B.
- [x] Фиксированный frontend Fs/4 down + /8 + /8 + /2: 352 B state, без heap.
  Host scalar и M4 SIMD побитно совпадают с исходными Mayhem decimator-ами
  на шуме/предельных значениях/импульсе/Fs4 и двух пересчитанных IQ-записях.
  После frontend → PHY оба bursts совпадают с исходными 132 dibit.
- [x] Перенесены Full LC/embedded LC и CallInfo (176 B state на M4).
  Host/M4: group/private, CC/SRC/DST, чужой slot, terminator, timeout,
  reset, разрыв/дубликат/дрейф времени, неверный LC и EMB privacy проходят.
  Невалидные ID обнуляются; decoder C проверен также из исходного Mayhem.
- [x] Frontend/PHY/call info/AMBE/audio объединены в одном M4 payload.
  Перед речью проверяется frontend PRNG и короткий IQ16 → 3 AMBE → PCM;
  на M4 QEMU полный IQ8 двух записей даёт тот же PCM, что прямой decoder.
- [x] Pipeline: один pending PCM burst; privacy/FEC/timeout/retune/gap/data
  очищают PCM и vocoder. Непрочитанный burst даёт явный overflow и тишину.
  QEMU проверяет Stop во время IQ, повтор и PSP 8192 B с нижним guard.
- [x] Сборка/контейнер и 20 host-тестов проходят. Firmware BIN и hello
  побитно прежние; на SD заменить только `build/apps/dmr_voice.app`.
- [x] Владелец подтвердил: обновлённый app работает на устройстве.
  Отдельного подтверждения отмены именно во время IQ self-test не сообщено.
  Live RX → DMA пока не реализован.
- [x] AudioService в resident: bounded callback между DMA polls и вокруг fill;
  wake 1 ms при callback, прежние 10 ms без него. AudioFlush=2: mute → halt →
  проверка quiesce → очистка всех PCM slots; callback error -7, Stop имеет приоритет.
- [x] DMR после IQ self-test запускает тихий DMA/flush self-test, затем речь.
  20 host-тестов и QEMU проходят; проверены flush/prefill/refill/restart,
  Stop/error/slow service и отсутствие старого PCM после нового старта.
- [x] Владелец подтвердил новую resident-сборку: «работает без изменений».
  Firmware и оба app обновляются вместе, ABI остаётся 2.
  Live RX callback ещё не подключён.
- [x] Перед live RX вынесен общий GPDMA clock/reset в resident bootstrap.
  Audio Start/Flush/Stop меняют только канал 2 и его DMAMUX field; park
  проверяет все восемь каналов. Подтверждение текущей сборки записано ниже.
  Следующее ограничение RX — размещение ring/snapshot вместе с audio buffers.
- [x] Сборка/ELF, 20 host-тестов и QEMU 6.2 Cortex-M4 прошли. Проверены
  18 stream-сценариев и one-shot с активным моделируемым каналом 0,
  сохранность чужих TC/error/mux, отказ при занятом канале 2, reset timeout
  и запрет park при ENABLE/ACTIVE любого канала. Реальный RX этим не проверен.
- [x] Сверены буферы Mayhem и карта банков: его PCM 1280 B и IQ scratch
  1024 B лежат в shared SRAM0, вне SRAM1. RX ring 16384 B и snapshot 4096 B
  сохраняем как reference; общего дефицита RAM у PortaOS нет.
- [x] Audio DMA сокращён с 17328 до 2928 B (три блока по 10 ms), stream poll
  1 ms. Тон генерируется потоково; speech хранит 160 PCM samples на PSP между
  fill. Data+BSS M4 теперь 10080 B: после будущих RX ring/snapshot остаётся
  2208 B SRAM1, плюс 13276 B SRAM0; PSP 8192 B не уменьшался.
- [x] ARM-сборка и QEMU прошли: PCM/FEC/PHY/LC oracle, границы fill,
  окончание кадра/потока, отмена тона и половины кадра, повторный вход,
  PSP guard и прежние DMA/flush/error тесты.
- [x] Владелец подтвердил текущую сборку с общим GPDMA и компактным 10 ms
  аудио: «Проверил — работает». Отдельные сценарии, число повторов и
  fault/underrun проверки не перечислены; live RF RX этим не подтверждён.
- [x] RX producer отделён от FEC/вокодера: очередь девяти AMBE frames,
  foreground decode по одному кадру, generation для сброса устаревшего PCM.
  Pipeline 4272 B вместо 5128 B; decoder state меняется только consumer.
- [x] Проверены порядок/wrap/overflow, privacy/reset/timeout/gap, ошибочный FEC
  и новый вызов во время decode; 12 PendSV с PSP и сохранение PRIMASK.
  ARM-сборка, 20 host-тестов и полный QEMU oracle прошли.
- [x] Владелец подтвердил версию с очередью AMBE: «Работает, продолжай».
  Отдельные сценарии не перечислены; live RF этим не подтверждён.
- [x] Resident M4 разрешает IRQ на время DSP/PSP и маскирует перед park.
  IRQ1 подтверждает M0 TXEV, SysTick будит audio polling; Stop повторно
  проверяется в короткой masked-секции перед WFI. App ISR pointers не хранятся.
- [x] ELF проверяет оба resident vectors; QEMU проверяет IRQ1/SysTick, PSP,
  повторный dispatch и masked return, PCM и audio cancel/flush/error.
- [x] Владелец подтвердил IRQ-сборку: «Работает, продолжай»; отдельные
  аппаратные сценарии не перечислены.
- [x] Resident RX DMA channel 0: четыре LLI, ring 16384 B / snapshot 4096 B,
  IRQ2, coalesced completions, backlog/missed, проверка источника до/после copy.
  Неоднозначный service gap >= 499998 ticks (~2,5 ms) даёт явную ошибку;
  stuck ACTIVE сохраняет ownership и запрещает park. Audio channel 2 не меняется.
- [x] QEMU с настоящим IRQ2 проверяет ordering/wrap/backlog, torn snapshot,
  DMA error, невалидный LLI, таймаут, timer wrap, Stop/restart и изоляцию audio.
  ARM-сборка, 20 host-тестов и полный DMR QEMU oracle прошли.
- [ ] Аппаратная интеграция RX: сервис DMA доступен в DspContext (40 B),
  текущий self-test его не запускает. SGPIO/RF и приоритетный producer впереди.
- [x] Владелец подтвердил сборку с RX DMA: «Работает, продолжай».
  Это подтверждение отсутствия регрессии self-test, который RX ещё не включал.
- [x] Добавлен SGPIO pre-r6: clocks/reset с timeout, pinmux 0..11, slices A/H,
  RX-only outputs, Start после arm DMA, DISABLE/counters-off до DMA Stop.
  Неудачный Stop сохраняет SGPIO ownership и запрещает park.
- [x] QEMU: clock/reset failure, pins/slices, безопасный порядок start/stop,
  bad buffer, stuck DMA/slices, restart и прежние DMA/DMR проверки; 20 host-тестов.
- [x] Владелец подтвердил SGPIO-сборку: «Работает, продолжай». Self-test RX
  не запускал; электрический SGPIO этим не подтверждён.
- [x] M0 Si5351C sample-clock service: CLK0 2,4576 MHz, CLK1/2 4,9152 MHz,
  pre-r6 group/phase, проверка PLLA/CLK7 и readback; PLL/CLK7 не изменяются.
  Prepare/stop ownership и cleanup после park; ошибки I2C не скрываются.
- [x] 21 host-тест: точная рациональная частота, сохранность других выходов,
  отказ на каждом I/O, readback mismatch и retry cleanup. Сборка и QEMU прошли.
- [x] Владелец уточнил запуск: reset после DFU + HackRF firmware.
  Локальный HackRF USB при старте загружает/проверяет CPLD SRAM; версия
  фактического образа и соответствие gateware ещё не установлены.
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
GUI: 100–1000 MHz, LNA/VGA 24/32 dB, RF amp/TX/bias off. CC/SRC/DST и
регулировка RF gain ещё не выведены. Cold boot/CPLD отдельно не подтверждены.

Артефакты: BIN 138352 B, ELF M0/M4 200612/26368 B, hello.app 1524 B,
dmr_voice.app 91328 B. M4 payload code 86632 B, data 520 B, BSS 30464 B, PSP 8192 B.
Диагностика памяти выключена; замеров на устройстве не проводили.
Команды, секции банков, изменённые файлы и reference:
[новая итерация](BRINGUP.md#dmr-open-without-self-test).
Ниже — история ранее выполненных этапов, старые ABI/карты относятся к ним.

## M0 — подготовка: выполнено по исходникам и программным проверкам

- [x] Изучены локальные Mayhem/HackRF/Lacon, аппаратура H4M pre-r6 и лицензии.
- [x] Проверены SRAM banks, ROM DFU, startup, clock, LCD bus и power control.
- [x] Выбраны C++17, RGB565 partial rendering, bitmap font без FreeType/PNG.
- [x] Проверены linker ASSERT, векторы, data/bss/constructors, bounded heap/stack.

## M1 — RAM bring-up: выполнено, аппаратно подтверждено владельцем

- [x] Собраны ELF/BIN/MAP/DFU для portaos_lcd_test и portaos_ram.
- [x] Реализованы LCD init, питание H4M, backlight, цветовые полосы и Lacon GUI.
- [x] Владелец подтвердил запуск и изображение обоих образов M1.
- [x] M0 core удерживается в reset; RF TX, запись SPI Flash и CPLD не включены.

## M2 — управление: выполнено, аппаратно подтверждено владельцем

- [x] Отдельный portaos_input_test: 1 kHz polling, debounce, Gray decoder,
  очередь с контролем переполнения, безопасное разделение LCD/input bus.
- [x] Адаптер KeyboardInput/Group/Button, пять кнопок и счётчики энкодера/Select.
- [x] Владелец подтвердил корректную реакцию входов.
- [x] Сокращены dirty regions: обычный шаг энкодера 4176 вместо 15552 пикселей.
- [x] Оптимизирована передача LCD; input переведён на 96 MHz по boot clock Mayhem.
- [x] DWT-профиль S/O/F и D/L/P, P в us, прочие показания в ms.
- [x] Проверенные оптимизации Lacon: `77e4378` (RGB565/RGB888 fill), `dbb54c8`
  (A8 и glyph clipping), `2aea2b8` (нулевая рамка и отключённые scrollbars).
  Gitlink PortaOS закреплён на `2aea2b8`, Lacon чистый.
- [x] Точечный -O2 bitmap_font, draw_blend_rgb565, style и object_style;
  остальные исходники ARM собираются с -Os.
- [x] Семь host-регрессий, три DFU-теста, сборки ARM и DFU CRC прошли.
- [x] Аппаратная история: R49/F10 → S26/O10/F10 → S18/O10/F10 → S17/O10/F10
  → S11/O10/F10; затем отдельные O9 и D7/L2/P7 → D7/L2/P6 ms.
- [x] A/B scrollbars: build P6829–6835 us, контрольный P6954–6960 us;
  выигрыш около 125 us (1,8% P), диапазон каждой серии 6 us.
  Исходные отдельные значения и число повторов не сообщены; медиана неизвестна.
- [x] Документация приведена к текущим исходникам, размерам и результатам.
- [x] Добавлен режим PORTAOS_MEMORY_DIAGNOSTICS: максимум `_sbrk` и оценка
  затёртой области MSP с startup, две строки на LCD вместо времени.
  Восемь host-тестов (включая границы heap/stack), три DFU-теста прошли.
  ARM-сборка и CRC проверены; владелец подтвердил показания на устройстве.
- [x] Получен первый аппаратный замер: Heap 4867 B, Stack 3676 B.
  Сценарий нагрузки не уточнён; это не подтверждение максимума для всех входов.
- [x] Проверен xPack GCC 15.2.1: все ARM targets ON/OFF, CRC, startup,
  восемь host- и три DFU-теста. Исходники и Lacon для нового GCC не менялись.
- [x] Повторный аппаратный замер на GCC 15.2.1: Heap 4876 B, Stack 3516 B.
- [x] Владелец подтвердил: удержание Select работает, быстрые вращения без проблем.
- [x] Энкодер переведён с Right/Left на Next/Previous: +1 → Next, −1 → Previous.
  Проверены переходы фокуса вперёд/назад и по кругу на трёх кнопках,
  сохранение удержанного Select; 8 host-тестов и ARM ON/OFF прошли, CRC верна.
- [x] Владелец подтвердил работу нового назначения Next/Previous на устройстве.
- [x] Владелец измерил: одно событие на два физических щелчка при пороге
  четыре перехода. Порог изменён на два перехода для одного события на щелчок.
  Проверены оба направления, все начальные фазы, дребезг, разворот,
  недопустимые переходы и overflow; 8 host-тестов и ARM ON/OFF прошли.
- [x] Владелец подтвердил новый порог: один Next/Previous на один щелчок
  в обоих направлениях, при медленном и быстром вращении.
- [ ] При дальнейшей оптимизации снять новую полную S/O/F на одной сборке,
  отдельно для press/release; не объединять показатели разных образов.

Текущая проверка M2 завершена: входы, удержание Select, быстрые вращения,
Next/Previous на каждый щелчок и показания памяти подтверждены владельцем.
По следующему запросу владельца начат M2/XIP.
Диагностический input GCC 15.2.1 ELF/BIN/DFU: 105088/67688/68128 байт;
SRAM1 с резервами 28720 байт. Обычный input: 104692/67600/68128 байт,
SRAM1 с резервами 28712 байт; render buffer 3840 байт.
Тип панели, ревизия CPLD и точность часов относительно внешнего эталона
отдельно не подтверждены.

## M2/XIP — запуск, скорость и показания памяти подтверждены

- [x] Изучены ROM SPIFI boot, Mayhem boot clocks и локальный HackRF reference
  внутри ../portapack-mayhem.strijar/hackrf (отдельного ../hackrf здесь нет).
- [x] Опциональный portaos_input_xip: cached Flash 0x14000000, 1 MiB;
  headerless BIN, отдельный linker с ASSERT, data/bss/heap/stack в SRAM1.
- [x] Проверяется исходный ROM clock tree 96/32 MHz (e009 при несоответствии).
  Владелец подтвердил запуск XIP, но сообщил о сильном замедлении и
  переполнении строки P; полные численные S/O/F не получены.
- [x] PORTAOS_XIP_FAST_SPIFI=ON: настройки Mayhem (prefetch/feedback, SPIFI
  96 MHz) применяются из 100 B SRAM0; PLL1/M4 остаются прежними.
  OFF сохраняет ROM 32 MHz. В XIP P теперь в ms, в RAM по-прежнему us.
- [x] Сборки GCC 15.2.1, memory ON/OFF; RAM BIN побитно прежние.
  8 host-тестов, 3 DFU- и 3 XIP-теста; ELF/startup/CRC и linker overflow проверены.
- [x] Бюджет fast XIP ELF/BIN 109192/67776 B; SRAM0 100, SRAM1 28712 B.
  Memory ON: 109552/67864 B, SRAM1 28720 B. AHB/ETB не используются.
  Проверены 9 host-тестов (включая длинное P), SRAM VMA/LMA и отсутствие
  Flash-вызовов/литералов внутри функции перенастройки.
- [x] Команды ручной записи, backup/readback и восстановления — в BRINGUP.md.
- [x] Владелец подтвердил ROM boot и запуск первого XIP-образа.
- [x] После подготовки fast SPIFI владелец сообщил S104/O141/F16, D73/L67/P73 ms.
  Измеряемый refresh около 261 ms; press/release не уточнён. Это не FPS.
- [x] ELF проверен: GUI, шрифт и векторы в cached 0x14000000, не 0x80000000.
- [x] Добавлен PORTAOS_XIP_CACHE_DIAGNOSTICS: CLIMIT/CTRL/MCMD и одинаковый
  SRAM-цикл чтения cached/uncached, без IRQ и без записи CLIMIT.
  Статический экран, варианты fast и ROM собраны; ширина строк проверена.
- [x] Владелец сообщил probe: L=10000000, T=2009FFFF, M=EB130000,
  C=426 us, U=426 us, Data: same. CLIMIT не ограничивает нашу 1 MiB Flash.
- [x] Выяснен размер записанного BIN: 63544 B, соответствует ROM probe;
  readback совпал до EOF этого файла. После смены образа владелец подтвердил
  T=6001FFFF; остальные значения прежние (L=10000000, M=EB130000,
  C=U=426 us, Data: same). Fast CTRL подтверждён, причина медленного GUI
  пока не установлена; равенство C/U не доказывает отсутствие кэша.
- [x] Подготовлен PORTAOS_XIP_RAM_HOT_CODE (теперь по умолчанию ON):
  bitmap_font, draw_blend_rgb565, style, object_style, object_layout из SRAM0.
  Шрифт и остальной код остаются во Flash; Lacon не менялся.
  Проверены FAST ON/OFF, копирование при startup, адреса ELF и векторы;
  9 host-, 3 DFU-, 3 XIP-теста прошли. RAM input BIN побитно прежний.
- [x] Владелец подтвердил ускорение после переноса горячего кода: D5/L3/P13 ms.
  Затем получены S15/O16/F11 ms: измеренный refresh 42 ms.
  Разделение press/release пока не сообщено.
- [x] По просьбе владельца оставлен один build/ и только target текущего этапа.
  XIP и RAM_HOT_CODE включены по умолчанию; RAM/LCD образы не собираются.
  Старые каталоги с readback сохранены в /tmp/portaos-build-archive-xl2anh3g.
  После уборки BIN побитно совпадал с проверенным timing-образом.
- [x] В том же build/ включён MEMORY_DIAGNOSTICS=ON, cache probe OFF.
  Собран единственный XIP BIN для проверки Heap/Stack: 68264 B,
  ELF 114204 B. Проверены векторы, секции, startup stack paint и два
  относящихся к диагностике host-теста.
- [x] Владелец сообщил XIP Heap 4876 B, Stack 3580 B. Относительно
  сообщённых RAM 4876/3516 B: heap без изменения, stack +64 B.
  Остаток до резервов: heap 11508 B, stack 4612 B. Сценарий замера
  отдельно не уточнён; stack watermark не является гарантией от overflow.
- [x] В том же build/ возвращён MEMORY_DIAGNOSTICS=OFF; timing BIN
  побитно совпадает с ранее проверенным владельцем образом S15/O16/F11.
- [ ] Снять S/O/F на RAM и XIP одной версии, отдельно press/release;
  одинаковый сценарий нагрузки ещё не подтверждён. Показания Heap/Stack
  обоих вариантов получены отдельно и сопоставлены выше.

- [x] Readback 63672 B дал Pipe error; чтение 65536 B целыми страницами
  прошло. Причина отказа короткого последнего блока не установлена.
  Для следующих образов длина readback округляется вверх до 256 B,
  сравниваются только байты BIN.

Основная аппаратная проверка M2/XIP с Montserrat 28 пройдена в измеренном
объёме. Текущий шаг — проверка новых 12/16 px, описанная ниже; новые
подсистемы не начаты. Исторический timing-вариант с Montserrat 28 показывал время. ELF/BIN 113844/68168 B;
Flash vectors/text/exidx 320/59376/8 B, SRAM0 8368 B, SRAM1
data/bss/heap/stack 96/4040/16384/8192 B (28712 B). Flash агентом не записывалась.

## Набор шрифтов — выбор владельца в текущем этапе

- [x] Из переданных LVGL exports выбраны 16 px (основной интерфейс) и 12 px
  (служебные подписи); метрики и назначение — fonts/README.md.
  Исходники 10/14/18 сохранены вне проекта в /tmp/portaos-font-candidates.
- [x] Таблицы преобразованы в native BitmapFontData без изменения Lacon;
  исходные .c сохранены. 16 px — основной экран, 12 px — диагностика.
  Bitmap и метрики сохранены, continuous packing отражён через stride=0.
  Все 192 глифа проверены по пикселям; 10 host-, 3 DFU-, 3 XIP-теста прошли.
- [x] Единственный build/portaos_input_xip.bin пересобран: ELF/BIN
  101380/54536 B, на 13632 B меньше Montserrat-варианта. SRAM0 8368 B,
  SRAM1 с резервами 28712 B; шрифты во Flash, framebuffer не добавлен.
- [x] Владелец подтвердил читаемость 12/16 px: «Смотрится хорошо».
  Получены S8/O16/F11 ms: измеренный refresh 35 ms (ранее 42 ms).
  S уменьшилось на 7 ms, O/F прежние; press/release не уточнён.
- [x] В том же build/ включён MEMORY_DIAGNOSTICS=ON: ELF/BIN
  101740/54640 B. Flash vectors/text/exidx 320/45844/8 B, SRAM0 8368 B,
  SRAM1 data/bss/heap/stack 96/4048/16384/8192 B (28720 B).
  Сборка, XIP-векторы и host-тесты memory/fonts/refresh_xip прошли.
- [x] Владелец сообщил Heap 4040 B, Stack 3548 B с двумя новыми шрифтами.
  Относительно Montserrat 28: heap −836 B, stack −32 B. Остаток до
  резервов: 12344 B heap / 4644 B stack; резервы не уменьшены.
- [x] В том же build/ возвращён экран времени, MEMORY_DIAGNOSTICS=OFF.
  ELF/BIN 101380/54536 B; Flash vectors/text/exidx 320/45740/8 B,
  SRAM0 8368 B, SRAM1 data/bss/heap/stack 96/4040/16384/8192 B.
  Проверка шрифтов в сообщённом объёме завершена: читаемость, скорость,
  показатели памяти подтверждены владельцем. Следующий шаг — фиксация
  изменений по запросу; новые размеры и подсистемы не добавляются.
  Исходный TTF/license notices не представлены; происхождение
  модификации Awesome не установлено.

## M3 — SD/FAT, launcher и общий GUI: работа ABI 3 подтверждена

- [x] Изучены Mayhem board.cpp/gpio.hpp, LPC43xx sdc_lld.c/lpc43xx.inc,
  ChibiOS SD init/CSD и FatFs BPB/цепочки; NXP UM10503 глава 21.
- [x] SDHC/SDXC: native 1-bit, IRC 12 MHz /30 = 400 kHz; PIO CMD17,
  только чтение 512 B. Ограничены ожидания команд/данных, проверяются
  CRC/error/status и размер карты. Сброс SD сохраняет остальные reset bits.
- [x] Минимальный FAT16/FAT32 reader каталогов: MBR primary либо superfloppy,
  BPB/границы/active FAT, ASCII LFN и 8.3 aliases; один секторный буфер 512 B.
  Цепочки ограничены; после 4096 просмотренных записей — явная ошибка.
- [x] Экран SD card: текущий путь, девять переиспользуемых строк, только Rescan.
  Энкодер меняет виджет (список/Rescan), Up/Down выбирают строки и прокручивают,
  Select/Right входят в папку, Left или `..` возвращают с восстановлением позиции.
  Rescan переопределяет карту и возвращает в корень. Файлы пока не открываются.
  Ошибки выводятся в области списка; глубина ограничена 16 папками.
- [x] Общие static Style в system/theme.cpp; настройка один раз,
  widgets add_style по ссылке. Шрифты наследуются через стили;
  per-widget set_font/set_local_style для оформления нового экрана нет.
- [x] Один build/, только portaos_sd_xip.bin. M2 artifacts сохранены
  в /tmp/portaos-m2-artifacts-m8qunng6. M3 включён по умолчанию;
  M2 memory/cache diagnostics при этом не допускаются конфигурацией.
- [x] Сборка без предупреждений; 13 host-, 3 DFU-, 3 XIP-теста.
  FAT: FAT16/32, MBR, paging, active FAT, цикл/bad cluster, неверные
  границы и I/O failure. Тема: наследование/фокус/pressed/ширины строк.
  ELF/startup: init_array read-only, конструкторы до GUI, RX/RW segments,
  linker ASSERT, копирование SRAM0, Thumb vectors. Lacon не менялся.
- [x] Владелец подтвердил предыдущий экран: корректно без карты, с картой
  показывает актуальную информацию. Тип карты/объём/FAT отдельно не сообщены.
- [x] Host: FAT16/32 подкаталоги через цепочки кластеров и проверка границ.
  GUI: энкодер только между виджетами, Up/Down только внутри списка,
  прокрутка за девять строк и границы, Select/Right/Left/`..`, восстановление
  позиции, Rescan, ошибка без карты, длинный путь и ограничение глубины.
  Host-отрисовка нового списка просмотрена. Lacon не менялся.
- [x] Владелец подтвердил новую навигацию: «всё работает».
  Отдельные сценарии замены карты и предельной глубины не перечислены.
- [x] ASCII LFN до 255 символов: порядок частей, checksum SFN, type/cluster,
  завершение и padding; повреждённые/не-ASCII имена дают fallback на 8.3.
  Части LFN сохраняются между секторами и кластерами FAT16/32.
- [x] GUI: сокращение длинной строки через `...`, полный путь до 1023 байт,
  явная ошибка при превышении. Девять записей и путь размещены статически
  в SRAM1, чтобы не увеличивать постоянное потребление стека на 3,7 KiB.
- [x] 13 host-тестов, 3 DFU-, 3 XIP-теста; FAT дополнительно ASan/UBSan.
  Проверены 1/13/26/255 символов, отказ для 256, повреждения LFN,
  границы секторов/кластеров, paging, длинные папки и предел пути.
- [ ] Проверить LFN на устройстве: длинные имена с пробелами и смешанным
  регистром, вход в такую папку, текущий путь и возврат.
- [x] Уточнена граница ядра: загрузчик остаётся минимальным. Просмотрщик
  и редактор текста при необходимости будут отдельными приложениями.
- [x] Добавлено последовательное чтение файлов FAT16/32: open/read/close,
  один cursor и прежний секторный буфер, без heap. При open проверяется
  точная длина цепочки и EOC; циклы/короткие/избыточные цепочки отвергаются.
  EOF возвращает успех и 0 байт; ошибка закрывает cursor с числом скопированных
  байтов. Проверены фрагментация, MBR/superfloppy, 1/2 сектора на кластер,
  границы FAT/данных, пустые файлы, invalid cluster, I/O и remount.
- [x] 13 host-тестов проходят; FAT также проверен ASan/UBSan (без leak scan).
  ARM сборка и ELF/XIP проверены. API ещё не вызывается браузером и исключён
  linker GC; аппаратное чтение файлов пока не проверено. Lacon не менялся.
- [ ] Согласовать минимальный формат hello.app, размещение в RAM, API,
  вход и возврат; затем проверить чтение и запуск на устройстве через hello.app.
- [x] Изучена причина специальной загрузки DMR Voice в локальном Mayhem:
  external_app_layout.hpp ограничивает стандартный UI+M4 payload 40 KiB;
  extended v4 размещает M4 в 88 KiB SRAM0, данные в 32 KiB SRAM1,
  UI/snapshot в оставшихся 8 KiB SRAM1. Источники:
  ../portapack-mayhem.strijar/firmware/common/external_app_layout.hpp,
  firmware/baseband/vocoder/dmr_voice.ld и
  firmware/application/ui_external_items_menu_loader.cpp (в том же reference).
- [x] Владелец согласовал единый сегментный .app вместо standard/extended:
  file offset, load address, file size, memory size; прямая загрузка сегментов,
  обнуление BSS без второй копии образа. Согласованы освобождение браузера
  и минимальный постоянный резерв ядра; точные поля формата/ABI пока не утверждены.
- [ ] Перед фиксацией layout измерить постоянный резерв ядра и освобождаемое
  состояние браузера; проверить AHB/ETB SRAM, возможность переноса горячего
  GUI-кода и цену этого переноса по скорости. Цель — оставить локальные
  96+40 KiB максимально доступными приложению, не обещая пока весь объём.
  Карта reference: 200 KiB суммарно, включая 16 KiB ETB в SRAM-режиме;
  на момент исходного предложения секции/резервы ядра занимали 41000 B,
  вне них было 163800 B (~160 KiB); уточнённая карта ниже.
  Это расчёт по linker/reference, не измерение доступного app heap;
  Чтение/запись AHB/ETB теперь подтверждены владельцем (см. ниже).
  Выполнение горячего кода в AHB также проверено, но медленнее (см. ниже). Код, данные, heap и stack приложения
  делят свободные банки, а не получают каждый этот объём отдельно.
- [ ] Для первой версии рассмотреть статическую линковку под общую карту
  firmware/SDK с проверкой версии layout/ABI; отсутствие релокаций означает
  пересборку приложения при несовместимой смене карты. Данные API/IRQ,
  отдельный стек приложения, cleanup/возврат и владение heap уточнить до кода.
  Фиксированный резерв под будущий M0/DSP сейчас не вводить; будущие образы
  должны учитывать их память в общем бюджете. Реализация M0 остаётся M4.

История завершённого эксперимента (диагностический экран и опции уже удалены):

- [x] Подготовлен PORTAOS_RAM_LAYOUT_PROBE: до constructors и копирования
  ramfunc проверяет свободные AHB0/AHB1/ETB двумя взаимно обратными
  адресными шаблонами по всему диапазону 0x20000000..0x2000ffff.
  Проверяет M0 reset и ETBCFG=SRAM; стек и данные остаются в SRAM1.
- [x] Диагностический экран показывает результат, Hot address, средние S/O/F
  и полное время в us по 16 одинаковым перерисовкам панели, Heap/Stack.
  Select повторяет замер; показания диагностики исключены из замера.
  Это показатели тестового экрана, не SD-браузера и не будущего приложения.
- [x] PORTAOS_XIP_AHB_HOT_CODE выбирает SRAM0 либо AHB0, только с probe.
  Обе сборки прошли ELF-проверку банка/VMA/LMA, SRAM1/heap/stack,
  вызовов из Flash до инициализации RAM и порядка startup; отказ при
  ошибке probe до выполнения AHB-кода. Linker ASSERT сохранены/дополнены.
- [x] Обычный SD-образ тоже пересобран: прежние размеры секций/BIN.
  13 host-, 3 DFU-, 3 XIP-теста прошли; неверный банк ELF отвергнут.
- [x] Владелец подтвердил baseline: Hot 10000000; AHB0 32K, AHB1 16K,
  ETB 16K — OK. S/O/F 29986/15172/10804 us, Mean 55963 us;
  Heap 3336 B, Stack 3676 B. Одна сообщённая серия; повторения не уточнены.
  Разница суммы S/O/F и Mean в 1 us объясняется отдельным округлением.
- [x] После переключения на AHB0 владелец сообщил S/O/F
  36700/16308/10840 us, Mean 63849 us, Heap 3336 B, Stack 3700 B.
  Hot address повторно не указан; измерение сообщено в ответ на AHB0-образ.
  По одной серии каждого варианта: Mean +7886 us (+14,1%),
  S +6714 us (+22,4%), O +1136 us, F +36 us; heap прежний, stack +24 B.
  Это результаты тестовой панели, не оценка всех GUI-нагрузок.
- [x] Рабочее решение: горячий GUI-код остаётся в SRAM0. Принцип
  сегментного .app сохраняется: приложение использует свободные области
  разных банков; не обещаем полностью свободные 96 KiB SRAM0.
- [x] В том же build/ возвращён обычный SD-браузер, PROBE/AHB_HOT OFF;
  сборка и проверка XIP-векторов прошли. Новые BIN-пути не создавались.
- [x] Подготовлен PORTAOS_XIP_AHB_DATA для диагностического экрана:
  data/bss/heap/stack в AHB0 32 KiB, горячий код остаётся в SRAM0.
  Начальный MSP по-прежнему 1008a000; ранний тест с временным стеком
  SRAM1 предшествует инициализации AHB data/bss и переключению MSP
  на 20008000. Результат теста сохраняется через очистку bss.
  Ранние ошибки не обращаются к ещё непроверенным глобальным данным.
- [x] Проверены все варианты: SRAM0 code/SRAM1 data, AHB0 code/SRAM1 data,
  SRAM0 code/AHB0 data и обычный SD. Проверены ELF/VMA/LMA, порядок
  startup, два MSP, границы heap/stack, отказ при неверном data bank;
  13 host-, 3 DFU-, 3 XIP-теста прошли. Lacon не менялся.
- [x] После переключения данных в AHB0 владелец сообщил S/O/F
  30314/15292/10843 us, Mean 56450 us, Heap 3336 B, Stack 3812 B.
  Адреса Hot/Data повторно не указаны. Относительно baseline Mean +487 us
  (+0,87%), S +328, O +120, F +39 us; heap прежний, stack +136 B.
  Получена одна серия, разброс повторений неизвестен. Рабочий кандидат:
  горячий код SRAM0, данные/heap/stack AHB0; общий объём памяти не увеличился.
- [x] Эта раскладка перенесена в обычный SD-образ: PROBE OFF, AHB_DATA ON.
  Ранний тест AHB до data/bss и стеков сохранён; ELF/startup/XIP проверены.
- [x] Владелец подтвердил работу SD-браузера с AHB_DATA ON («все работает»).
  Подробности отдельных сценариев не уточнялись.
- [x] Состояние браузера перенесено из static bss в heap; деструктор удаляет
  его виджеты, Lacon снимает их с группы и клавиатуры. Rescan освобождает
  старый браузер после dispatch и создаёт новый с фокусом на Rescan.
  Общие стили переиспользуются; Lacon не менялся.
- [x] 13 host-тестов, ELF/startup/XIP-проверки проходят. Добавлены 128 циклов
  закрытия/открытия, проверка пустого дерева и фокуса, удаление при удержании
  Select и отпускание после создания нового браузера.
- [x] Владелец подтвердил работу после изменения Rescan («все работает»).
  Отдельные сценарии не перечислены.
- [x] Удалены завершённые эксперименты: экран ram_layout_test, опции
  RAM_LAYOUT_PROBE/AHB_HOT_CODE, альтернативный банк горячего кода и ветки
  startup/ELF checker. Ранний тест AHB и проверки рабочего размещения сохранены.
- [x] Сверены ELF и владельцы памяти после удаления браузера. Текущая карта
  кандидата .app: SRAM0 100020d8..10018000, SRAM1 целиком, AHB1 и ETB;
  всего 163624 B для кода/данных/heap/stack. Ядру оставлены 41176 B
  (горячий код и AHB0 целиком); это резерв, не измеренный пик.
- [x] В BRINGUP.md записан проект контракта: отдельный heap/PSP, MSP/IRQ ядра,
  проверка всех сегментов до загрузки, совместимость карты, нормальный возврат
  с cleanup. Формат/ABI и переключение стека ещё не реализованы.
- [x] Реализован экспериментальный .app v1: LE header 40 B, до 8 сегментов
  по 20 B, flags code/data, stack, Thumb entry, layout CRC и CRC32 файла.
  Потоковый C++ validator не пишет в app RAM, очищает output при ошибке.
  Python packer берёт hot_end из firmware ELF и проверяет результат через
  тот же host validator до записи output. API/SDK остаётся draft 0.
- [x] 15 host-тестов проходят, включая Python/C++ roundtrip и короткое I/O;
  parser скомпилирован ARM GCC15.2.1, собственный кадр validate 400 B
  (не полный стек вызовов). Smoke CLI использует текущий ELF. Прошивка
  пересобрана, ELF/XIP проверены, BIN/банки прежние. Lacon не менялся.
- [x] Реализована связка FAT → validate → повторное чтение → сегменты/BSS,
  без исполнения. Таблица/заголовок второго прохода должны совпасть;
  адреса берутся из первого плана, CRC проверяется повторно, BSS обнуляется
  после успеха. На ошибке Image пуст, файл закрыт, возможные частичные
  данные не допускаются к исполнению. Полной копии файла и heap нет.
- [x] 16 host-тестов проходят; сквозной packer/FAT16/FAT32/load, ошибки двух
  проходов и mapping, CRC/metadata mutation, границы и BSS проверены.
  ASan/UBSan загрузчика прошли; ARM-компиляция без предупреждений.
  Кадры load/read 480/48 B, не полный стек. Физическая RAM ещё не подключена.
- [x] Выбор .app (без учёта регистра) через Select/Right подключён к загрузке
  в физическую RAM при AHB_DATA=ON. После dispatch браузер удаляется, адреса
  проверяются по __ramfunc_end, копирование и BSS проверяются volatile readback.
  Entry не вызывается. Браузер создаётся заново с результатом и Rescan.
  Очередь переходного ввода/overflow сбрасываются, удержания требуют отпускания.
- [x] Добавлен apps/load_test/build.py; отдельные приложения живут в apps/<name>.
  build/apps/load_test.app (4294 B) покрывает все четыре разрешённые области
  сегментами и BSS, оставляет 4 KiB под неиспользуемый app stack.
- [x] 16 host-тестов, ASan/UBSan загрузчика, 3 DFU и 3 XIP теста прошли;
  новая ARM firmware собрана и ELF/startup проверены. Дополнены проверки
  активации .APP/.app, сброса удержания/очереди/overflow и возврата без старого click.
- [x] Владелец сообщил Loaded; not run: аппаратно подтверждён успешный
  путь загрузки, обе проверки CRC и readback данных/BSS. Entry не вызывался.
- [ ] Дополнительная аппаратная проверка: отказ для повреждённого файла.
  Rescan и повторный запуск ABI 1 подтверждены ниже.
- [x] Подготовлен ABI 1: entry(Context*) → int32, отдельный PSP, MSP/IRQ ядра,
  ASM bridge с сохранением core/FPU registers, FPCCR и interrupt masks.
  После возврата сверяются CONTROL/PSP/MSP/PRIMASK и восстанавливается браузер.
  Минимум app stack 2 KiB; ABI 0 отвергается до записи. Recovery при порче RAM нет.
- [x] apps/hello содержит freestanding C++ startup с init/fini, локальным
  destructor, проверкой data/BSS/PSP/MSP/FPU и возвратом 42. ELF/.app 5368/404 B,
  code/data/bss 320/4/12 B, stack 4096 B. Полный libc/atexit/GUI API не добавлен.
  Завершённый load_test убран из активных исходников/артефактов в /tmp.
- [x] 16 host-тестов, ARM firmware/app build, ELF/startup/XIP и структурная
  проверка bridge прошли. MSP save frame 144 B. 3 DFU и 3 XIP теста прошли.
  Проверка дизассемблера не заменяет выполнение Cortex-M4/FPU.
- [x] Владелец сообщил APP returned 42: первый вход/возврат hello на PSP,
  проверки data/BSS, init/fini, локального destructor и FPU прошли.
  Ядро подтвердило восстановление CONTROL/PSP/MSP/PRIMASK и показало результат.
- [x] Владелец подтвердил Rescan, повторный запуск hello и работу входов
  после возврата («проверил — работает»).
- [x] Выходные файлы текущей M3 сборки переименованы в portaos.elf/.bin/.map,
  генерируемый linker script — portaos.ld. Обновлены сборщик hello и команды.
  Старые артефакты убраны из build/; внутреннее имя CMake target сохранено.
  Firmware/hello пересобраны; ELF/XIP/ASM проверки прошли. Новый portaos.bin
  побайтно совпадает с прежним образом; размеры и размещение банков прежние. Размер постоянного резерва можно уменьшать
  лишь после измерения GUI и определения реального API.

- [x] ABI 2: Label/Button, копируемый текст, числовые handles и GUI события.
  Общие Screen/Title/Small/Button/Focus/Pressed/Row подключаются по ссылке;
  стили и шрифты создаются ядром один раз. Lacon не изменён.
- [x] GUI hello: счётчик Up/Down, энкодер только переключает фокус, Select на
  Exit возвращает 42. Все виджеты/тексты/группа удаляются при нормальном return;
  callbacks в app RAM нет. ABI 0/1 отвергаются до загрузки.
- [x] 17 host-тестов, 100 циклов GUI, ASan/UBSan/проверка утечек прошли.
  ARM firmware/app собраны; ELF/XIP/startup/bridge проверены. Hello ELF/.app
  5384/876 B, code/data/bss 792/4/12 B, PSP 8 KiB. Kernel RAM прежняя.
  Кадры service/app_entry/app_next/create 1336/104/24/40 B, не полный стек.
- [x] Владелец подтвердил работу GUI ABI 2 («проверил — работает»).
- [x] ABI 3: реальные Object/Group и именованные const Style pointers;
  enum/handle/factory API удалён. App использует new/delete и callbacks Lacon,
  GuiScope удаляет дерево до уничтожения заимствованного app state.
- [x] Общий экспорт архивов ядра, 582 typed absolute symbols, все 12 виджетов
  включая Lacon extra. Приложение не содержит копии Lacon/allocator.
  GNU build-id включён в layout CRC; другая сборка отвергается до mapping.
- [x] Обычная сборка ядра теперь пересобирает hello.app. ARM-аудит импортов,
  17 host-тестов, 100 GUI циклов, ASan/UBSan и проверка утечек GUI прошли.
  Hello ELF/.app 37572/1392 B, code/data/bss 1308/4/12 B, PSP 8 KiB.
- [x] Для будущих DSP-классов согласован тот же механизм экспорта библиотек;
  большие буферы должны принадлежать app RAM. DSP/IPC/заглушки не добавлены.
- [x] Владелец подтвердил работу GUI ABI 3 на устройстве
  («Отлично — работает»). Численные показатели памяти не сообщены.
- [x] Подготовлена диагностика M3 через MEMORY_DIAGNOSTICS=ON: heap peak
  по `_sbrk`, MSP watermark с startup и PSP watermark последнего возврата.
  PSP заполняется только после проверки образа, до entry; результат показан
  в существующих строках браузера. Резервы, Lacon и ABI не менялись.
- [x] Сборки ON/OFF, 17 host-тестов, 3 DFU/3 XIP, ELF/startup/bridge и
  экспорт hello проверены. Дополнены memory и SD GUI тесты. В build/ оставлен
  диагностический образ и соответствующий hello.app; сценарий — BRINGUP.md.
  clang-format-18 отсутствует: применён доступный clang-format 17 с конфигом
  semantic-c-cpp-spacing, затем проверены смысловые пустые строки.
- [x] Владелец подтвердил первый аппаратный замер диагностики M3:
  Heap peak 7408 B, MSP used 3612 B, PSP 2824/8192 B. Сценарий нагрузки
  и число повторений не уточнены. После команды hackrf_spiflash с -i
  владелец сообщил об успешной записи/запуске; readback отдельно не подтверждён.
- [x] После предложенной повторной проверки hello/Slider/Exit/Rescan
  владелец сообщил: показания не меняются — Heap peak 7408 B, MSP 3612 B,
  PSP 2824/8192 B. Точное число циклов не сообщено. Резервы пока прежние.
  Watermark не гарантирует максимальную глубину; `_sbrk` peak не измеряет
  живые аллокации и сам по себе не доказывает отсутствие утечек.

История диагностических образов: baseline SRAM0 ELF/BIN 95584/53000 B,
AHB0 hot 95600/53000 B. Flash vectors/text/exidx/init 320/44164/8/4 B,
ramfunc 8408 B в выбранном банке; SRAM1 data/bss/heap/stack
96/4152/16384/8192 B (28824 B). Проверка чтения/записи AHB/ETB пройдена,
сравнение исполнения выполнено в сообщённом владельцем объёме.

История AHB data: RAM layout probe, SRAM0 code/AHB0 data,
portaos_sd_xip.bin. ELF/BIN 95740/53048 B; Flash vectors/text/exidx/init
320/44208/8/4 B (+4 B выравнивания перед ramfunc); SRAM0 8408 B;
AHB0 data/bss/heap/stack 96/4152/16384/8192 B (28824 B), стек
20006000..20008000. SRAM1 после старта не используется; временный
boot stack использует верх SRAM1 (обозначено окно 1 KiB, текущий ранний
путь по дизассемблеру занимает 48 B без exception frame). Результат владельца приведён выше; watermark не учитывает отдельный boot stack.

Текущий build/: SD-браузер и ABI-3 C++ GUI launcher с AHB_DATA ON,
MEMORY_DIAGNOSTICS ON, единственный portaos.bin. ELF/BIN 182384/102456 B;
Flash vectors/text/exidx/init 320/92572/8/4 B, build-id 36 B (+4 B padding);
SRAM0 ramfunc 9416 B; AHB0 data/bss/heap/stack 96/4184/16384/8192 B
(28856 B), промежуток heap–stack 3912 B. Heap 16 KiB и stack 8 KiB не уменьшены. SRAM1 после
startup свободна. SD в этой раскладке и новый Rescan подтверждены
владельцем. Bss уменьшена
на 3768 B; живой браузер теперь занимает heap, его память возвращается
аллокатору при закрытии. Это не уменьшение общего живого состояния GUI.

Обычный SD-браузер (все probe/AHB опции OFF): ELF/BIN 108220/59320 B. Flash vectors/text/exidx/init_array
320/50480/8/4 B; SRAM0 8408 B; SRAM1 data/bss/heap/stack
96/7920/16384/8192 B (32592 B). AHB/ETB не используются.
Ограничения: SD v1/SDSC, FAT12/exFAT/GPT, длинные Unicode-имена,
просмотр обычных файлов и запись пока не поддерживаются; первый запуск ABI-1
hello и повторный запуск после Rescan подтверждены владельцем. Глубина — до 16 папок, путь — до 1023 байт. Чтение синхронное;
быстрый ввод во время длительного сканирования может переполнить очередь
(тогда e006, а не незаметная потеря событий). S/O/F и watermark нового SD-браузера не измерены; результаты
отдельного RAM layout test приведены выше. Flash и SD агентом не записывались.

## DMR Voice — текущая прикладная цель

Актуальные шаги/ограничения и аппаратная приёмка — в начале этого файла и
[TODO_DMR.md](TODO_DMR.md). Исторические ABI/карты выше не действуют.
Принято: M0 GUI, M4 DSP, 200 MHz, ABI 2 без совместимости.
Первый decoder/FEC payload реализован и проверен программно; следующий
аппаратный шаг — DMR PCM/Exit/restart. Затем звук, PHY, live RX.

RTOS, лицензия нового проекта и desktop backend остаются открытыми решениями.
Не добавлять заготовки или зависимости заранее; RF TX не включать.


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


## 2026-12-02 — HackRF USB как однонаправленное приложение

По запросу владельца создан apps/hackrf адаптер оригинальной RAM-прошивки
HackRF One. Использован уже добавленный владельцем submodule apps/hackrf/hackrf
3088846ec851347982610c6255da45f237a17b83. Инициализирован его закреплённый
libopencm3 cfc2f3451486f6f05cc5e05ff6b5308269980fe3; tracked исходники/ревизии
обоих подмодулей не изменены. Все дополнительные исходники находятся снаружи.

Обычный .app v2 содержит M0 launcher и цельный upstream HackRF RAM image.
Передача управления по Mayhem: повторный park M4/RF off, закрытие GUI,
RAM-only переключение SPIFI/core/PERIPH/APB/SDIO/SSP на IRC, M4MEMMAP SRAM0,
PERIPH_RST и M0APP_RST. IRC обязателен: HackRF выключает Si5351, от которого
до перехода тактируется PortaOS. Оригинальный startup восстанавливает .data,
.bss и SGPIO M0, затем запускает USB. После перехода RAM/IRQ/ядра принадлежат
HackRF; возврат только аппаратным Reset, снова загружающим PortaOS из Flash.

Ядро, ABI/контейнер/loader, DMR и Lacon не менялись. Изменены/созданы:
apps/hackrf/{CMakeLists.txt,build.py,main.cpp,handoff.S,ram_assert.ld,README.md},
tools/{test_hackrf_gui.cpp,test_hackrf_app.py}, tools/host-tests/CMakeLists.txt,
README.md, TODO.md. .gitmodules/gitlink добавлены владельцем раньше этой работы.
Подготовленные удаления DMR_PIPELINE.md/speech.hpp оставлены как были.
C++: clang-format и проверка semantic-c-cpp-spacing. GPL notices сохранены в
handoff.S; лицензии upstream остаются в submodules, лицензия PortaOS не выбрана.

Проверено:
- Сборка оригинального hackrf_usb_ram.elf для HACKRF_ONE, RAM_MODE.
- Linker ASSERT: image не пересекается с bulk buffer, .data/.bss со стеком,
  M0 image и USB/shared области находятся по ожидаемым адресам.
- Упаковка/полный validator, imports/build ID, отсутствие unresolved symbols.
- Содержимое packed .text/exidx/.data load/M0 соответствует upstream ELF.
- Узкий интерпретатор скомпилированного M0 handoff сверяет clock/remap/reset
  MMIO writes, разрешает только RAM literal reads и запрещает stack/call.
  Он не эмулирует реальную электронику/USB и не заменяет аппаратную проверку.
- Host launcher: 9 сценариев ABI/vectors/park/status/GUI failure и handoff;
  handoff невозможен до успешного park и закрытия GUI.

Сборка и проверки:
```sh
git -C apps/hackrf/hackrf submodule update --init firmware/libopencm3
python3.11 apps/hackrf/build.py
cmake -S tools/host-tests -B build/host
cmake --build build/host --target test_hackrf_gui -j4
ctest --test-dir build/host -R '^hackrf_gui_start$' --output-on-failure
```
Установка: вручную скопировать build/apps/hackrf.app на SD и открыть его.
Не загружать внутренние hackrf-ram.bin/ELF отдельно; firmware PortaOS остаётся
прежней. При другой установленной версии ядра пересобрать .app против неё.

Размеры: hackrf.app 56288 B; launcher ELF 37060 B; launcher .code 484 B,
.data/.bss 0; upstream RAM image 55712 B; upstream RAM ELF с debug 1109180 B.

| Банк после takeover | Использование |
|---|---|
| SRAM0 0x10000000–0x1000ffff | image 55712 B: text 53020, exidx 8, data load 1808, M0 image 876 |
| SRAM0 0x10010000–0x10017fff | USB bulk buffer 32768 B |
| SRAM1 0x10080000 | .data 1808 B; .bss 6564 B, конец 0x100821a4 |
| SRAM1 0x10086000–0x10087fff | stack reserve 8192 B; SP 0x10087fe0, 32 B IAP reserve |
| AHB0 0x20000000–0x20006fff | M0 SGPIO image 876 B |
| AHB0 0x20007000–0x20007fff | original m0_state |
| AHB1/ETB 0x20008000–0x2000ffff | USB sample buffer 32768 B |

До takeover прежний loader использует AHB1 launcher и ETB app stack 8192 B.
Resident без изменений: portaos.bin 139928 B, M0/M4 ELF 205280/28516 B.
SPI Flash .text и банки ядра прежние (таблица выше), DMR/hello не пересобирались.

На железе ничего не загружалось: USB enumeration, IQ RX, LCD и H4M power ещё
не подтверждены. Следующий минимальный шаг владельцем: открыть hackrf.app,
выполнить hackrf_info, затем короткий RX (команды в apps/hackrf/README.md),
Reset и проверить возврат браузера. RF TX не включался; утилиты записи
SPI Flash/CPLD/SD не запускались. Оригинальный startup HackRF при ручном запуске
приложения загружает временный SRAM-битстрим CPLD; EEPROM/Flash не обновляет.
Оригинальные USB команды управления сохранены, агент их не отправлял.

Reference: [Mayhem core control](../portapack-mayhem.strijar/firmware/application/core_control.cpp),
[Mayhem shutdown/IRC](../portapack-mayhem.strijar/firmware/application/portapack.cpp),
[HackRF startup](apps/hackrf/hackrf/firmware/hackrf_usb/hackrf_usb.c),
[HackRF clocks](apps/hackrf/hackrf/firmware/common/cpu_clock.c),
[libopencm3 layout](apps/hackrf/hackrf/firmware/libopencm3/lib/lpc43xx/m4/libopencm3_lpc43xx.ld).
Commit/push не выполнялись.


## 2026-12-02 — HackRF app: аппаратное подтверждение владельца

Владелец сообщил «работает» и запросил коммит. Работа HackRF-приложения
на устройстве подтверждена в целом; отдельные результаты USB/RX/Reset
и TX не перечислены и не отмечаются как самостоятельные выполненные тесты.
Обновлены README.md и apps/hackrf/README.md. Повторная сборка и аппаратные
проверки для фиксации подтверждения не требуются. Код и размеры прежние.
