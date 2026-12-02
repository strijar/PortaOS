# HackRF USB как приложение PortaOS

`hackrf.app` загружает оригинальную RAM-прошивку HackRF One и передаёт ей оба
ядра LPC4320. Возврата в launcher нет: **Reset возвращает PortaOS из SPI Flash**.
Это не DSP callback и не перенос USB-стека в ядро PortaOS.

## Сборка

Владелец подключил `hackrf` как submodule; использована ревизия
`3088846ec851347982610c6255da45f237a17b83` форка portapack-mayhem/hackrf.
Его libopencm3 — `cfc2f3451486f6f05cc5e05ff6b5308269980fe3`.
Исходники обоих подмодулей и их ревизии адаптером не меняются.

Из корня PortaOS, после обычной сборки `images` и `build/host/check_app`:

```sh
git -C apps/hackrf/hackrf submodule update --init firmware/libopencm3
python3.11 apps/hackrf/build.py
```

Нужны CMake, make, Python 3 с PyYAML и установленный ARM toolchain (путь по
умолчанию тот же, что у DMR; переопределение `--toolchain`). Wrapper вызывает
upstream target `hackrf_usb_ram.elf`, BOARD=HACKRF_ONE, RAM_MODE. Собираются
только библиотеки LPC43xx M4/M0. Никаких команд прошивки в build.py нет.

Результат — `build/apps/hackrf.app`, **56288 B**. Скопировать файл на SD вручную
и открыть в браузере PortaOS. Ядро, ABI 2 и контейнер v2 не менялись;
перепрошивка не нужна, если `.app` собран против установленного ядра.
При другой версии ядра нужно пересобрать `.app`, как остальные приложения.
Внутренние `hackrf-ram.bin` и ELF отдельно на устройство не загружать.

## Передача управления

1. Обычный loader проверяет контейнер и загружает M0 launcher в AHB1 и весь
   HackRF RAM image в SRAM0. M4 к этому моменту parked; файл на SD закрыт.
2. Launcher проверяет SP/reset vector, вызывает существующий dsp_stop (park
   и RF off), проверяет running=0 и показывает сообщение. GUI закрывается.
3. Весь окончательный переход исполняется из RAM: IRQ M0 выключены, SPIFI,
   M4/M0, PERIPH/APB1/APB3/SDIO/SSP0/SSP1 переключены на IRC. Это обязательно:
   PortaOS PLL1 питается от Si5351 GP_CLKIN, а HackRF выключает Si5351 до
   настройки собственной PLL1 от XTAL. Flash-вызовов и обращений к стеку
   после начала перехода нет.
4. M4MEMMAP = 0x10000000; PERIPH_RST перезапускает M4 с оригинального reset
   vector; M0APP_RST останавливает M0. Порядок соответствует Mayhem.
5. Оригинальный startup HackRF копирует .data, очищает .bss. HackRF копирует
   свой SGPIO-код в AHB0 и запускает M0. Его USB buffers переиспользуют AHB1/ETB,
   где ранее находились PortaOS app/stack/mailbox; прежнее ядро больше не работает.

`dsp_entry` контейнера — физический alias оригинального reset_handler; через
обычный `dsp_start` он **не вызывается**. Это позволяет сохранить проверяемые
границы существующего контейнера без нового ABI или снятия ограничений loader.
M4 код связан с shadow alias 0, а не перелинкован на физический SRAM адрес.

## Память

| Область | Использование |
|---|---|
| SRAM0 0x10000000–0x1000ffff | RAM image 55712 B: .text 53020, exidx 8, .data load 1808, embedded M0 876 |
| SRAM0 0x10010000–0x10017fff | upstream USB bulk buffer 32 KiB |
| SRAM1 0x10080000 | .data 1808 B; .bss 6564 B с выравниванием, конец 0x100821a4 |
| SRAM1 0x10086000–0x10087fff | зарезервированный стек; SP 0x10087fe0, верхние 32 B для IAP |
| AHB0 0x20000000–0x20006fff | оригинальный M0 SGPIO image, 876 B |
| AHB0 0x20007000–0x20007fff | original m0_state |
| AHB1/ETB 0x20008000–0x2000ffff | original USB sample buffer 32 KiB после takeover |
| До takeover: AHB1 0x20008000 | launcher .code 484 B, .data/.bss 0 |
| До takeover: ETB 0x2000c000–0x2000dfff | обычный M0 app stack 8 KiB |

Linker ASSERT дополнительно ограничивают RAM image 64 KiB, .data/.bss до
резерва стека, расположение буферов и M0 image. Пакер проверяет reset vectors,
содержимое .data load и M0 image, отсутствие unresolved symbols и kernel imports.
Размеры ELF: launcher 37060 B; upstream HackRF RAM ELF с debug info 1109180 B.

## Проверки и аппаратный запуск

Выполнены сборка, validator/export/build-ID checks, host-тест launcher (9
сценариев ошибок/передачи управления). `tools/test_hackrf_app.py` проверяет
packed image и исполняет ограниченный набор инструкций handoff, сверяя точный
порядок записей clock/remap/reset и запрещая Flash/stack/call в этом участке.
Это проверка бинарного кода, не эмуляция реального reset/USB LPC4320.

```sh
cmake --build build/host --target test_hackrf_gui -j4
ctest --test-dir build/host -R '^hackrf_gui_start$' --output-on-failure
```

**Владелец подтвердил работу на устройстве (2026-12-02).** Отдельные результаты
USB/RX/Reset не перечислены. Команды для последующих проверок после запуска
`hackrf.app` с подключённым USB к HackRF One:

```sh
hackrf_info
hackrf_transfer -r /tmp/portaos-hackrf.iq -f 433500000 -s 2457600 -n 2457600 -a 0 -l 24 -g 32
```

Ожидается обнаружение HackRF и завершение короткой RX-записи. После Reset
должен загрузиться обычный браузер PortaOS. Проверка TX не выполняется.
Оригинальная прошивка стартует с выключенным трансивером; режимы выбирает USB host.

Сохранён оригинальный startup HackRF: он загружает штатный битстрим в **SRAM
HackRF CPLD**. Это временная конфигурация; EEPROM CPLD и SPI Flash при старте
не перепрошиваются. Адаптер не добавляет автозапись на SD или постоянное хранилище.
Оригинальные USB команды управления/прошивки остаются частью HackRF; сборка
и проверки их не отправляли. Работа приложения подтверждена владельцем в целом; отдельные измерения
питания H4M, USB и RX не зафиксированы.

## Происхождение

- [Mayhem core_control.cpp](../../../portapack-mayhem.strijar/firmware/application/core_control.cpp): M4MEMMAP / PERIPH_RST / M0 halt.
- [Mayhem portapack.cpp](../../../portapack-mayhem.strijar/firmware/application/portapack.cpp): shutdown_base_12mhz / IRC clocks.
- [HackRF startup](hackrf/firmware/hackrf_usb/hackrf_usb.c), [CPU clock](hackrf/firmware/common/cpu_clock.c).
- [HackRF memory](hackrf/firmware/common/LPC4320_M4_memory.ld), [M4/M0 layout](hackrf/firmware/common/LPC43xx_M4_memory.ld).
- [libopencm3 startup](hackrf/firmware/libopencm3/lib/cm3/vector.c), [M4 linker script](hackrf/firmware/libopencm3/lib/lpc43xx/m4/libopencm3_lpc43xx.ld).

HackRF — GPL-2.0-or-later; libopencm3 — LGPL-3.0-or-later, с отдельными notices
в исходниках. У заимствованного handoff сохранены Mayhem copyright/GPL notices;
[текст GPL-2.0](../../licenses/GPL-2.0.txt). Тексты лицензий зависимостей доступны
в подмодулях (`hackrf/COPYING`, `hackrf/firmware/libopencm3/COPYING.LGPL3`).
Лицензия всего проекта PortaOS этой работой не меняется.
