#ifndef NETWORKLEVEL_MISC_H
#define NETWORKLEVEL_MISC_H

#include <stdint.h>

#include <plibsys.h>

void setbufi(uint8_t* buffer, size_t* offset, int32_t num);
void setbufiu(uint8_t* buffer, size_t* offset, uint32_t num);

int32_t getbufi(const uint8_t* buffer, size_t offset);
uint32_t getbufiu(const uint8_t* buffer, size_t offset);

bool send_all_by_TCP(PSocket* tcp, const uint8_t* buffer, size_t len);

bool receive_all_by_TCP(PSocket* tcp, uint8_t* buffer, size_t len);

#endif/*NETWORKLEVEL_MISC_H*/
