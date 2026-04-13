/*
 *-----------------------------------------------------------------------------
 * The confidential and proprietary information contained in this file may
 * only be used by a person authorised under and to the extent permitted
 * by a subsisting licensing agreement from ARM Limited or its affiliates.
 *
 *            (C) COPYRIGHT 2010-2013 ARM Limited or its affiliates.
 *                ALL RIGHTS RESERVED
 *
 * This entire notice must be reproduced on all copies of this file
 * and copies of this file may only be made by a person if such person is
 * permitted to do so under the terms of a subsisting license agreement
 * from ARM Limited or its affiliates.
 *
 *      SVN Information
 *
 *      Checked In          : $Date: 2017-07-25 15:10:13 +0100 (Tue, 25 Jul 2017) $
 *
 *      Revision            : $Revision: 368444 $
 *
 *      Release Information : Cortex-M0 DesignStart-r2p0-00rel0
 *-----------------------------------------------------------------------------
 */

 /*

 UART functions for retargetting

 */
#include "CMSDK_CM0.h"

#define SIMPLEUART_BASE              (CMSDK_APB_BASE + 0xC000UL)
#define SIMPLEUART_REG_DIV           (*(volatile uint32_t *)(SIMPLEUART_BASE + 0x0UL))
#define SIMPLEUART_REG_DATA          (*(volatile uint32_t *)(SIMPLEUART_BASE + 0x4UL))
#define SIMPLEUART_DIV_50MHZ_115200  434u
#define SIMPLEUART_RX_EMPTY          0xFFFFFFFFu

void UartStdOutInit(void)
{
  /* Mirror the PicoSoC simpleuart setup used in the RISC-V design. */
  SIMPLEUART_REG_DIV = SIMPLEUART_DIV_50MHZ_115200;
  return;
}
// Output a character
unsigned char UartPutc(unsigned char my_ch)
{
  SIMPLEUART_REG_DATA = (uint32_t)my_ch;
  return (my_ch);
}
// Get a character
unsigned char UartGetc(void)
{
  uint32_t value;

  do {
    value = SIMPLEUART_REG_DATA;
  } while (value == SIMPLEUART_RX_EMPTY);

  return (unsigned char)(value & 0xFFu);
}

void UartEndSimulation(void)
{
  UartPutc((char) 0x4); // End of simulation
  while(1);
}
