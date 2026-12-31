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

#if !defined(DPMRRX_H)
#define  DPMRRX_H

#include "DPMRDefines.h"

enum DPMRRX_STATE {
  DPMRRXS_NONE,
  DPMRRXS_HEADER,
  DPMRRXS_DATA,
  DPMRRXS_END
};

class CDPMRRX {
public:
  CDPMRRX();

  void databit(bool bit);

  void reset();

private:
  DPMRRX_STATE m_state;
  uint64_t     m_bitBuffer;
  uint8_t      m_outBuffer[DPMR_DATA_FRAME_LENGTH_BYTES + 3U];
  uint8_t*     m_buffer;
  uint16_t     m_bufferPtr;
  uint8_t      m_lostCount;
  bool         m_fs2Slot;
  bool         m_synced;
  bool         m_postHeader;
  uint8_t      m_bestErrs;
  uint16_t     m_bestPtr;
  bool         m_bestEnd;

  void start(DPMRRX_STATE state, const uint8_t* sync, uint8_t bits);
  void lost();
  void writeRSSIData(uint8_t type, uint8_t length);
};

#endif
