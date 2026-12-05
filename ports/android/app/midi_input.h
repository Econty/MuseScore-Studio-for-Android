// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <array>
#include <cstdint>
#include <span>

namespace muse::android {
struct MidiMessage {
    uint8_t status, first, second;
};

class MidiInput
{
public:
    template<class Receive>
    void read(std::span<const uint8_t> bytes, Receive receive)
    {
        for (const uint8_t byte : bytes) {
            if (byte >= 0xf8) {
                continue; // Clock and other real-time messages may occur anywhere.
            }
            if (byte >= 0x80) {
                m_status = byte < 0xf0 ? byte : 0;
                m_received = 0;
                continue;
            }
            if (!m_status) {
                continue;
            }
            m_data[m_received++] = byte;
            const auto kind = m_status & 0xf0;
            if (m_received == (kind == 0xc0 || kind == 0xd0 ? 1 : 2)) {
                receive(MidiMessage { m_status, m_data[0], m_received == 2 ? m_data[1] : uint8_t(0) });
                m_received = 0;
            }
        }
    }

private:
    uint8_t m_status = 0;
    uint8_t m_received = 0;
    std::array<uint8_t, 2> m_data {};
};
}
