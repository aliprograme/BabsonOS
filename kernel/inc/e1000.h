#ifndef E1000_H
#define E1000_H

#include "stdint.h"

// Expose the initialization routine to the PCI Scanner
void e1000_init(uint32_t phys_bar0, uint8_t irq_line);

// Expose the transmission routine to your future network stack
int e1000_send_packet(const void *packet_data, uint16_t length);

// Expose the polling function so your main loop can call it
void e1000_poll_monitor(void);

#endif