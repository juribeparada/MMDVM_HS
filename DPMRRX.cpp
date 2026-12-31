/*
 *   Copyright (C) 2009-2018,2024 by Jonathan Naylor G4KLX
 *   Copyright (C) 2016,2017,2018 by Andy Uribe CA6JAU
 *   Copyright (C) 2026 by Andy Taylor MW0MWZ
 *
 *   This program is free software; you can redistribute it and/or modify
 *   it under the terms of the GNU General Public License as published by
 *   the Free Software Foundation; either version 2 of the License, or
 *   (at your option) any later version.
 *
 *   This program is distributed in the hope that it will be useful,
 *   but WITHOUT ANY WARRANTY; without even the implied warranty of
 *   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *   GNU General Public License for more details.
 *
 *   You should have received a copy of the GNU General Public License
 *   along with this program; if not, write to the Free Software
 *   Foundation, Inc., 675 Mass Ave, Cambridge, MA 02139, USA.
 */

#include "Config.h"
#include "Globals.h"
#include "DPMRRX.h"
#include "Utils.h"

const uint8_t MAX_FS1_BIT_ERRS       = 2U;
const uint8_t MAX_FS2_BIT_START_ERRS = 0U;
const uint8_t MAX_FS2_BIT_RUN_ERRS   = 3U;
const uint8_t MAX_FS3_BIT_ERRS       = 2U;

// FS2 is in every other frame
const uint8_t MAX_FS_FRAMES = 7U;

// A header followed by neither a payload frame, an end frame nor another header
const uint16_t POST_HEADER_BITS = DPMR_PREAMBLE_LENGTH_BYTES * 8U + DPMR_FS1_LENGTH_BITS + 8U;

const uint8_t NOSYNC     = 0xFFU;
const uint8_t WINDOWDONE = 0xFEU;

const uint8_t BIT_MASK_TABLE[] = {0x80U, 0x40U, 0x20U, 0x10U, 0x08U, 0x04U, 0x02U, 0x01U};

#define WRITE_BIT1(p,i,b) p[(i)>>3] = (b) ? (p[(i)>>3] | BIT_MASK_TABLE[(i)&7]) : (p[(i)>>3] & ~BIT_MASK_TABLE[(i)&7])

CDPMRRX::CDPMRRX() :
m_state(DPMRRXS_NONE),
m_bitBuffer(0x00U),
m_outBuffer(),
m_buffer(NULL),
m_bufferPtr(0U),
m_lostCount(0U),
m_fs2Slot(false),
m_synced(false),
m_postHeader(false),
m_bestErrs(NOSYNC),
m_bestPtr(0U),
m_bestEnd(false)
{
  m_buffer = m_outBuffer + 1U;
}

void CDPMRRX::reset()
{
  m_state     = DPMRRXS_NONE;
  m_bitBuffer = 0x00U;
  m_bufferPtr = 0U;
  m_lostCount = 0U;
}

void CDPMRRX::databit(bool bit)
{
  m_bitBuffer <<= 1;
  if (bit)
    m_bitBuffer |= 0x01U;

  // A header may start a call or come again within one
  if (m_state != DPMRRXS_HEADER && countBits64((m_bitBuffer & DPMR_FS1_BITS_MASK) ^ DPMR_FS1_BITS) <= MAX_FS1_BIT_ERRS) {
    DEBUG1("DPMRRX: header sync found");
    start(DPMRRXS_HEADER, DPMR_FS1_BYTES, DPMR_FS1_LENGTH_BITS);
    return;
  }

  uint32_t fs = uint32_t(m_bitBuffer) & DPMR_FS2_BITS_MASK;

  if (m_state == DPMRRXS_NONE) {
    // Exact match only, Channel Code 3 is two bits from FS2
    if (countBits32(fs ^ DPMR_FS2_BITS) <= MAX_FS2_BIT_START_ERRS) {
      DEBUG1("DPMRRX: payload sync found in None");
      start(DPMRRXS_DATA, DPMR_FS2_BYTES, DPMR_FS2_LENGTH_BITS);
    }
    return;
  }

  WRITE_BIT1(m_buffer, m_bufferPtr, bit);
  m_bufferPtr++;

  switch (m_state) {
    case DPMRRXS_HEADER:
      if (m_bufferPtr == DPMR_HEADER_FRAME_LENGTH_BITS) {
        m_outBuffer[0U] = 0x01U;
        writeRSSIData(DPMR_TYPE_HEADER, DPMR_HEADER_FRAME_LENGTH_BYTES);

        ::memset(m_outBuffer, 0x00U, DPMR_DATA_FRAME_LENGTH_BYTES + 3U);
        m_state      = DPMRRXS_DATA;
        m_bufferPtr  = 0U;
        m_fs2Slot    = true;
        m_synced     = false;
        m_postHeader = true;
        m_bestErrs   = NOSYNC;
      }
      break;

    case DPMRRXS_DATA:
      // Only search for FS2 or FS3 in frames 1 and 3, in the right place +-2 bits,
      // as Channel Code 28 is one bit from FS3. The best match counts, as FS2 and
      // FS3 are two bits apart when two bits out of place.
      if (m_fs2Slot && m_bestErrs != WINDOWDONE && m_bufferPtr >= (DPMR_FS2_LENGTH_BITS - 2U) && m_bufferPtr <= (DPMR_FS2_LENGTH_BITS + 2U)) {
        uint8_t errs = countBits32(fs ^ DPMR_FS3_BITS);
        bool end = errs <= MAX_FS3_BIT_ERRS;
        if (!end) {
          errs = countBits32(fs ^ DPMR_FS2_BITS);
          if (errs > MAX_FS2_BIT_RUN_ERRS)
            errs = NOSYNC;
        }

        if (errs < m_bestErrs || (errs == m_bestErrs && m_bufferPtr == DPMR_FS2_LENGTH_BITS)) {
          m_bestErrs = errs;
          m_bestPtr  = m_bufferPtr;
          m_bestEnd  = end;
        }

        if (m_bufferPtr == (DPMR_FS2_LENGTH_BITS + 2U) && m_bestErrs != NOSYNC) {
          uint8_t after = m_bufferPtr - m_bestPtr;

          if (m_bestEnd) {
            DEBUG1("DPMRRX: end sync found");
            start(DPMRRXS_END, DPMR_FS3_BYTES, DPMR_FS3_LENGTH_BITS);
          } else {
            if (after != 2U) {
              DEBUG2("DPMRRX: payload sync moved", 2 - int16_t(after));
            }
            for (uint8_t i = 0U; i < 3U; i++)
              m_buffer[i] = DPMR_FS2_BYTES[i];
            m_bufferPtr  = DPMR_FS2_LENGTH_BITS;
            m_lostCount  = MAX_FS_FRAMES;
            m_synced     = true;
            m_postHeader = false;
          }

          // Put back the bits received since the sync
          for (uint8_t i = 0U; i < after; i++, m_bufferPtr++)
            WRITE_BIT1(m_buffer, m_bufferPtr, (m_bitBuffer >> (after - 1U - i)) & 0x01U);

          m_bestErrs = WINDOWDONE;

          if (m_bestEnd)
            break;
        }
      }

      if (m_postHeader && m_bufferPtr == POST_HEADER_BITS) {
        DEBUG1("DPMRRX: header alone");
        lost();
        break;
      }

      // Send a data frame to the host if the required number of bits have been received
      if (m_bufferPtr == DPMR_DATA_FRAME_LENGTH_BITS) {
        m_lostCount--;
        if (m_lostCount == 0U) {
          DEBUG1("DPMRRX: sync timed out, lost lock");
          lost();
          break;
        }

        m_outBuffer[0U] = m_synced ? 0x01U : 0x00U;
        writeRSSIData(DPMR_TYPE_DATA, DPMR_DATA_FRAME_LENGTH_BYTES);

        // Start the next frame
        ::memset(m_outBuffer, 0x00U, DPMR_DATA_FRAME_LENGTH_BYTES + 3U);
        m_bufferPtr = 0U;
        m_fs2Slot   = !m_fs2Slot;
        m_synced    = false;
        m_bestErrs  = NOSYNC;
      }
      break;

    case DPMRRXS_END:
      if (m_bufferPtr == DPMR_END_FRAME_LENGTH_BITS) {
        m_outBuffer[0U] = 0x01U;
        writeRSSIData(DPMR_TYPE_EOT, DPMR_END_FRAME_LENGTH_BYTES);
        io.setDecode(false);
        reset();
      }
      break;

    default:
      break;
  }
}

void CDPMRRX::start(DPMRRX_STATE state, const uint8_t* sync, uint8_t bits)
{
  ::memset(m_outBuffer, 0x00U, DPMR_DATA_FRAME_LENGTH_BYTES + 3U);
  for (uint8_t i = 0U; i < (bits / 8U); i++)
    m_buffer[i] = sync[i];

  m_state      = state;
  m_bufferPtr  = bits;
  m_lostCount  = MAX_FS_FRAMES;
  m_fs2Slot    = true;
  m_synced     = true;
  m_postHeader = false;
  m_bestErrs   = 0U;
  m_bestPtr    = bits;
  m_bestEnd    = false;

  io.setDecode(true);
}

void CDPMRRX::lost()
{
  io.setDecode(false);
  serial.writeDPMR(DPMR_TYPE_LOST, NULL, 0U);
  reset();
}

void CDPMRRX::writeRSSIData(uint8_t type, uint8_t length)
{
#if defined(SEND_RSSI_DATA)
  uint16_t rssi = io.readRSSI();

  m_outBuffer[length + 1U] = (rssi >> 8) & 0xFFU;
  m_outBuffer[length + 2U] = (rssi >> 0) & 0xFFU;

  serial.writeDPMR(type, m_outBuffer, length + 3U);
#else
  serial.writeDPMR(type, m_outBuffer, length + 1U);
#endif
}
