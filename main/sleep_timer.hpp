// SPDX-License-Identifier: BSL-1.0
#pragma once

#include <cstdint>

namespace stackchan::app {

class SharedState;

// Inactivity timer -> deep sleep, for battery use inside a toy (AtomS3R +
// Atomic Voice Base only).
//
// Wake: an external push button between GPIO1 (Grove white wire) and GND. The
// AtomS3R screen button is GPIO41, which is not an RTC GPIO on the ESP32-S3
// (only 0..21 are), so it can NOT wake the chip. Waking is a full reboot.
namespace sleep_timer {

// Call once at boot, after the default event loop exists. minutes == 0
// disables the timer.
void init(SharedState& state, std::uint16_t minutes);

// Call from the demo loop right after M5.update(). Does not return when it
// decides to sleep.
void poll();

} // namespace sleep_timer
} // namespace stackchan::app
