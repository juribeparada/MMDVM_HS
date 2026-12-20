/*
 *   Copyright (C) 2016-2018 by Andy Uribe CA6JAU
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

/* Run through the C preprocessor by the Makefile, with the build's Config.h:
   a board config defining ROM_SIZE (its STM32's flash, e.g. 64K) limits the
   firmware to what follows the 8K USB bootloader in it. Without it, the size below. */
#include "Config.h"

/* Memory areas */
MEMORY
{
#if defined(ROM_SIZE)
	ROM (rx)      : ORIGIN = 0x08002000, LENGTH = ROM_SIZE - 8K   /* FLASH */
#else
	ROM (rx)      : ORIGIN = 0x08002000, LENGTH = 120K   /* FLASH */
#endif
	RAM (xrw)     : ORIGIN = 0x20000000, LENGTH = 20K    /* Main RAM */
}

INCLUDE stm32f10x_link.ld
