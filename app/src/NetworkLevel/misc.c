#include "NetworkLevel/misc.h"

#include <string.h>
#include <stdio.h>

void setbufi(uint8_t* buffer, size_t* offset, int32_t num)
{
  int32_t netnum = p_htonl(num);
  memcpy(buffer + (*offset), &netnum, sizeof(netnum));
  (*offset) += sizeof(netnum);
}

void setbufiu(uint8_t* buffer, size_t* offset, uint32_t num)
{
  uint32_t netnum = p_htonl(num);
  memcpy(buffer + (*offset), &netnum, sizeof(netnum));
  (*offset) += sizeof(netnum);
}

int32_t getbufi(const uint8_t* buffer, size_t offset)
{
  int32_t num = 0;
  memcpy(&num, buffer + offset, sizeof(num));
  return p_ntohl(num);
}

uint32_t getbufiu(const uint8_t* buffer, size_t offset)
{
  uint32_t num = 0;
  memcpy(&num, buffer + offset, sizeof(num));
  return p_ntohl(num);
}

bool send_all_by_TCP(PSocket* tcp, const uint8_t* buffer, size_t len)
{
  size_t totalsent = 0;
  PError* err = nullptr;
  /*Send*/
  while(totalsent < len){
    pssize sent = p_socket_send(tcp, buffer + totalsent, len - totalsent, &err);
    if(sent < 0){
      if(err){
        printf("An error occured during network transmission by code (It is socket error, depends by OS): %d\n",
               p_error_get_last_net());
        p_error_free(err);
      }
      return false;
    }
    if(sent == 0){
      return false;
    }
    totalsent += (size_t)sent;
  }
  if(err){
    p_error_free(err);
  }
  return true;
}

bool receive_all_by_TCP(PSocket* tcp, uint8_t* buffer, size_t len)
{
  size_t totalrecv = 0;
  PError* err = nullptr;
  /*Receive*/
  while(totalrecv < len){
    pssize receive = p_socket_receive(tcp, buffer + totalrecv, len - totalrecv, &err);
    if(receive < 0){
      if(err){
        printf("An error occured during network receive by code (It is socket error, depends by OS): %d\n",
               p_error_get_last_net());
        p_error_free(err);
      }
      return false;
    }
    if(receive == 0){
      return false;
    }
    totalrecv += (size_t)receive;
  }
  return true;
}
