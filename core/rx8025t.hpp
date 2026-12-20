// ARMOR-NODE-HMI - the battery-backed clock of the board (RX8025T / R8025, on the I2C bus at address 0x32): its registers, turned into the layout the clock rules of core/pcf85063a.hpp
// work with (what a date is, when the node takes the chip's time and when it writes the chip), so that those rules stay in one place. Pure: tested on a computer. Not tried on a board.
//
// Registers (datasheet): 0x00 seconds, 0x01 minutes, 0x02 hours (24 hour), 0x03 weekday (one bit per day, bit 0 Sunday), 0x04 day, 0x05 month, 0x06 year, all BCD; 0x0E flags, bit 1 VLF
// (the supply was lost: the time is not to be trusted).
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#pragma once
#include <array>
#include <cstdint>

#include "pcf85063a.hpp"

namespace armor::rtc::rx8025t {

constexpr std::uint8_t kAddress = 0x32;
constexpr std::uint8_t kFirstTimeRegister = 0x00;
constexpr std::uint8_t kFlagRegister = 0x0E;
constexpr std::uint8_t kFlagVoltageLow = 0x02;

using Registers = std::array<std::uint8_t, kTimeRegisters>;

// The chip's seven time registers and its flag register as a moment: kOscillatorStopped when the chip says it lost its supply.
inline Reading decode_registers(const Registers& regs, std::uint8_t flags, DateTime& out) {
  const Registers common = {static_cast<std::uint8_t>((regs[0] & 0x7F) | ((flags & kFlagVoltageLow) != 0 ? 0x80 : 0)), regs[1], regs[2], regs[4], 0, regs[5], regs[6]};
  return decode(common, out);
}

// The seven time registers for a moment.
inline Registers encode_registers(const DateTime& t) {
  const Registers common = encode(t);
  const std::uint8_t weekday = static_cast<std::uint8_t>(1u << (common[4] & 0x07));
  return {common[0], common[1], common[2], weekday, common[3], common[5], common[6]};
}

// The flag register once the time has been written again.
constexpr std::uint8_t flags_after_write(std::uint8_t flags) { return static_cast<std::uint8_t>(flags & ~kFlagVoltageLow); }

}  // namespace armor::rtc::rx8025t
