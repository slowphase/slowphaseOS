#pragma once
#include "Arduino.h"
#define ARP_TABLE_SIZE 10
typedef struct { uint32_t addr; } ip4_addr_t;
struct eth_addr { uint8_t addr[6]; };
struct netif;
struct pbuf;
