#pragma once

#include "system/dsp_abi.hpp"

namespace portaos {

// Register from Thread only, before RX Start. One bounded RX consumer;
// it may preempt vocoder/audio producers but must not block or decode speech.

bool rx_set_worker(RxWorker worker, void *cookie) noexcept;
void rx_worker_notify() noexcept;
void rx_worker_clear() noexcept; // Thread only, before DMA stop/park.
bool rx_worker_idle() noexcept;

}
