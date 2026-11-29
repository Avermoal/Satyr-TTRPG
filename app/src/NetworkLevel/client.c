#include "NetworkLevel/client.h"

#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include "NetworkLevel/misc.h"
#include "GameState/game_state.h"
#include "Map/map_data.h"
#include "Tokens/tokens.h"

/*Only for gtk-main thread setion*/
struct playerclient* getclient(const char* ipport, const char* plname)
{
  struct playerclient* pc = (struct playerclient*)calloc(1, sizeof(struct playerclient));
  if(!pc){
    return nullptr;
  }
  /*Parse ipport <ip.ip.ip.ip:port>*/
  char sep = ':';
  char ip[16];
  char port[16];
  const char* pos = strchr(ipport, sep);
  if(pos != nullptr){
    size_t len = (size_t)(pos - ipport);
    if(len >= sizeof(ip)){
      len = sizeof(ip) - 1;
    }
    memcpy(ip, ipport, len);
    ip[len] = '\0';
    if(*(pos + 1) != '\0'){
      snprintf(port, sizeof(port), "%s", pos + 1);
    }else{
      free(pc);
      return nullptr;
    }
  }
  /*TCP socket create*/
  int32_t portint = strtol(port, nullptr, 10);
  if(errno == ERANGE){
    free(pc);
    return nullptr;
  }
  pc->addr = p_socket_address_new(ip, portint);
  if(!pc->addr){
    free(pc);
    return nullptr;
  }
  pc->tcp_socket = p_socket_new(P_SOCKET_FAMILY_INET, P_SOCKET_TYPE_STREAM, P_SOCKET_PROTOCOL_TCP, nullptr);
  if(!pc->tcp_socket){
    p_socket_address_free(pc->addr);
    free(pc);
    return nullptr;
  }
  /*Connect to server (DM)*/
  if(!p_socket_connect(pc->tcp_socket, pc->addr, nullptr)){
    p_socket_address_free(pc->addr);
    p_socket_free(pc->tcp_socket);
    free(pc);
    return nullptr;
  }
  /*TCP socket set non blocking*/
  p_socket_set_blocking(pc->tcp_socket, TRUE);
  /*Get players id by TCP*/
  char plidbuf[16];
  pssize received = p_socket_receive(pc->tcp_socket, plidbuf, sizeof(plidbuf) - 1, nullptr);
  if(received <= 0){
    p_socket_address_free(pc->addr);
    p_socket_free(pc->tcp_socket);
    free(pc);
    return nullptr;
  }
  plidbuf[received] = '\0';
  int32_t plid = strtol(plidbuf, nullptr, 10);
  if(errno == ERANGE){
    p_socket_address_free(pc->addr);
    p_socket_free(pc->tcp_socket);
    free(pc);
    return nullptr;
  }
  pc->plid = plid;
  pc->plname = strdup(plname);
  if(!pc->plname){
    p_socket_address_free(pc->addr);
    p_socket_free(pc->tcp_socket);
    free(pc);
    return nullptr;
  }
  /*Mutex init*/
  g_rec_mutex_init(&pc->mutex);
  return pc;
}

void destroyclient(struct playerclient* pc)
{
  if(!pc){
    return;
  }
  if(pc->plname){
    free(pc->plname);
    pc->plname = nullptr;
  }
  if(pc->tcp_socket){
    p_socket_free(pc->tcp_socket);
    pc->tcp_socket = nullptr;
  }
  if(pc->udp_socket){
    p_socket_free(pc->udp_socket);
    pc->udp_socket = nullptr;
  }
  if(pc->addr){
    p_socket_address_free(pc->addr);
    pc->addr = nullptr;
  }
  g_rec_mutex_clear(&pc->mutex);
  pc->plid = -1;
  free(pc);
}

/*Multy thread section*/
struct gamestate* client_get_game_state(struct playerclient* pc)
{
  g_rec_mutex_lock(&pc->mutex);
  struct gamestate* gstate = (struct gamestate*)calloc(1, sizeof(struct gamestate));
  if(!gstate){
    return nullptr;
  }
  /*Get size of package*/
  uint8_t sizebuffer[sizeof(uint32_t)] = {0};
  if(!receive_all_by_TCP(pc->tcp_socket, sizebuffer, sizeof(uint32_t))){
    g_print("Can not receive game state size\n");
    free(gstate);
    return nullptr;
  }
  uint32_t packetsize = getbufiu(sizebuffer, 0);
  /*Get buffer of gsaate*/
  uint8_t* buffer = (uint8_t*)calloc(packetsize, sizeof(uint8_t));
  if(!buffer){
    free(gstate);
    return nullptr;
  }
  if(!receive_all_by_TCP(pc->tcp_socket, buffer, packetsize)){
    g_print("Can not receive game state\n");
    free(gstate);
    return nullptr;
  }
  /*Parse buffer of game state*/
  size_t offset = 0;
    /*Read game name length*/
  int32_t namelen = getbufi(buffer, offset);
  offset += sizeof(namelen);
    /*Read gamename*/
  char gamename[namelen + 1];
  memcpy(gamename, buffer + offset, sizeof(char) * namelen);
  gamename[namelen] = '\0';
  gstate->gamename = strdup(gamename);
  if(!gstate->gamename){
    free(gstate->gamename);
    free(gstate);
    return nullptr;
  }
  offset += sizeof(char) * namelen;
    /*Read snum*/
  gstate->snum = getbufi(buffer, offset);
  offset += sizeof(int32_t);
    /*Read current scene id*/
  gstate->current_scene_id = getbufi(buffer, offset);
  offset += sizeof(int32_t);
    /*Read tnum*/
  gstate->tnum = getbufi(buffer, offset);
  offset += sizeof(int32_t);
    /*Read mnum*/
  gstate->mnum = getbufi(buffer, offset);
  offset += sizeof(int32_t);
    /*Read scenes*/
  gstate->gscns = (struct gamescene*)calloc(gstate->snum, sizeof(struct gamescene));
  if(!gstate->gscns){
    free(gstate->gamename);
    free(gstate);
    return nullptr;
  }
  for(int32_t i = 0; i < gstate->snum; ++i){
      /*Read scenes lrnum*/
    gstate->gscns[i].lrnum = getbufi(buffer, offset);
    offset += sizeof(int32_t);
      /*Read scenes layers*/
    gstate->gscns[i].ls = (struct layer*)calloc(gstate->gscns[i].lrnum, sizeof(struct layer));
    if(!gstate->gscns[i].ls){
      for(int32_t j = i - 1; j >= 0; --j){
        free(gstate->gscns[j].ls);
      }
      free(gstate->gscns);
      free(gstate->gamename);
      free(gstate);
      return nullptr;
    }
    for(int32_t j = 0; j < gstate->gscns[i].lrnum; ++j){
        /*Set layer as dirty*/
      gstate->gscns[i].ls[j].isdirty = true;
        /*Read rnum*/
      gstate->gscns[i].ls[j].rnum = getbufi(buffer, offset);
      offset += sizeof(int32_t);
        /*Read type*/
      gstate->gscns[i].ls[j].type = getbufiu(buffer, offset);
      offset += sizeof(uint32_t);
        /*Read gridstep*/
      gstate->gscns[i].ls[j].gridstep = getbufi(buffer, offset);
      offset += sizeof(int32_t);
        /*Read gridopacity*/
      uint32_t tmpgo = getbufiu(buffer, offset);
      offset += sizeof(uint32_t);
      memcpy(&gstate->gscns[i].ls[j].gridopacity, &tmpgo, sizeof(float));
        /*Read toktype*/
      gstate->gscns[i].ls[j].toktype = getbufi(buffer, offset);
      offset += sizeof(int32_t);
        /*Read rectangle*/
      struct rectangle* rects = (struct rectangle*)calloc(gstate->gscns[i].ls[j].rnum, sizeof(struct rectangle));
      if(!rects){
        for(int32_t k = i - 1; k >= 0; --k){
          for(int32_t p = j - 1; p >= 0; --p){
            free(gstate->gscns[k].ls[p].rects);
          }
        }
        for(int32_t k = i - 1; k >= 0; --k){
          free(gstate->gscns[k].ls);
        }
        free(gstate->gscns);
        free(gstate->gamename);
        free(gstate);
        return nullptr;
      }
      for(int32_t k = 0; k < gstate->gscns[i].ls[j].rnum; ++k){
        for(int32_t p = 0; p < VERTEX_PER_RECT; ++p){
          uint32_t tmpx, tmpy;
          uint32_t tmpu, tmpv;
          uint32_t tmpr, tmpg, tmpb, tmpa;
          /*Read x*/
          tmpx = getbufiu(buffer, offset);
          offset += sizeof(uint32_t);
          memcpy(&rects[k].vert[p].x, &tmpx, sizeof(float));
          /*Read y*/
          tmpy = getbufiu(buffer, offset);
          offset += sizeof(uint32_t);
          memcpy(&rects[k].vert[p].y, &tmpy, sizeof(float));
          /*Read u*/
          tmpu = getbufiu(buffer, offset);
          offset += sizeof(uint32_t);
          memcpy(&rects[k].vert[p].u, &tmpu, sizeof(float));
          /*Read v*/
          tmpv = getbufiu(buffer, offset);
          offset += sizeof(uint32_t);
          memcpy(&rects[k].vert[p].v, &tmpv, sizeof(float));
          /*Read r*/
          tmpr = getbufiu(buffer, offset);
          offset += sizeof(uint32_t);
          memcpy(&rects[k].vert[p].r, &tmpr, sizeof(float));
          /*Read g*/
          tmpg = getbufiu(buffer, offset);
          offset += sizeof(uint32_t);
          memcpy(&rects[k].vert[p].g, &tmpg, sizeof(float));
          /*Read b*/
          tmpb = getbufiu(buffer, offset);
          offset += sizeof(uint32_t);
          memcpy(&rects[k].vert[p].b, &tmpb, sizeof(float));
          /*Read a*/
          tmpa = getbufiu(buffer, offset);
          offset += sizeof(uint32_t);
          memcpy(&rects[k].vert[p].a, &tmpa, sizeof(float));
        }
      }
      gstate->gscns[i].ls[j].rects = rects;
        /*Read tokid*/
      int32_t* tokid = (int32_t*)calloc(gstate->gscns[i].ls[j].rnum, sizeof(int32_t));
      if(!tokid){
        for(int32_t k = i; k >= 0; --k){
          for(int32_t p = j; j >= 0; --j){
            free(gstate->gscns[k].ls[p].rects);
          }
        }
        for(int32_t k = i - 1; k >= 0; --k){
          free(gstate->gscns[k].ls);
        }
        free(gstate->gscns);
        free(gstate->gamename);
        free(gstate);
        return nullptr;
      }
      for(int32_t k = 0; k < gstate->gscns[i].ls[j].rnum; ++k){
        tokid[k] = getbufi(buffer, offset);
        offset += sizeof(int32_t);
      }
      gstate->gscns[i].ls[j].tokid = tokid;
    }
  }
    /*Read tokens*/
  struct token* tokens = (struct token*)calloc(gstate->tnum, sizeof(struct token));
  if(!tokens){
    for(int32_t i = 0; i < gstate->snum; ++i){
      for(int32_t j = 0; j < gstate->gscns[i].lrnum; ++j){
        free(gstate->gscns[i].ls[j].rects);
        free(gstate->gscns[i].ls[j].tokid);
      }
      free(gstate->gscns[i].ls);
    }
    free(gstate->gscns);
    free(gstate->gamename);
    free(gstate);
    return nullptr;
  }
  for(int32_t i = 0; i < gstate->tnum; ++i){
      /*read tokens type*/
    tokens[i].type = getbufi(buffer, offset);
    offset += sizeof(int32_t);
      /*read tokens id*/
    tokens[i].id = getbufi(buffer, offset);
    offset += sizeof(int32_t);
      /*read tokens uv*/
    uint32_t tmpuv = getbufiu(buffer, offset);
    offset += sizeof(tmpuv);
    memcpy(&tokens[i].u0, &tmpuv, sizeof(float));
    tmpuv = getbufiu(buffer, offset);
    offset += sizeof(tmpuv);
    memcpy(&tokens[i].v0, &tmpuv, sizeof(float));
    tmpuv = getbufiu(buffer, offset);
    offset += sizeof(tmpuv);
    memcpy(&tokens[i].u1, &tmpuv, sizeof(float));
    tmpuv = getbufiu(buffer, offset);
    offset += sizeof(tmpuv);
    memcpy(&tokens[i].v1, &tmpuv, sizeof(float));
  }
  gstate->tokens = tokens;
    /*Read maps*/
  struct token* maps = (struct token*)calloc(gstate->mnum, sizeof(struct token));
  if(!maps){
    free(gstate->tokens);
    for(int32_t i = 0; i < gstate->snum; ++i){
      for(int32_t j = 0; j < gstate->gscns[i].lrnum; ++j){
        free(gstate->gscns[i].ls[j].rects);
        free(gstate->gscns[i].ls[j].tokid);
      }
      free(gstate->gscns[i].ls);
    }
    free(gstate->gscns);
    free(gstate->gamename);
    free(gstate);
    return nullptr;
  }
  for(int32_t i = 0; i < gstate->mnum; ++i){
      /*read tokens type*/
    maps[i].type = getbufi(buffer, offset);
    offset += sizeof(int32_t);
      /*read tokens id*/
    maps[i].id = getbufi(buffer, offset);
    offset += sizeof(int32_t);
      /*read tokens uv*/
    uint32_t tmpuv = getbufiu(buffer, offset);
    offset += sizeof(tmpuv);
    memcpy(&maps[i].u0, &tmpuv, sizeof(float));
    tmpuv = getbufiu(buffer, offset);
    offset += sizeof(tmpuv);
    memcpy(&maps[i].v0, &tmpuv, sizeof(float));
    tmpuv = getbufiu(buffer, offset);
    offset += sizeof(tmpuv);
    memcpy(&maps[i].u1, &tmpuv, sizeof(float));
    tmpuv = getbufiu(buffer, offset);
    offset += sizeof(tmpuv);
    memcpy(&maps[i].v1, &tmpuv, sizeof(float));
  }
  gstate->maps = maps;
  g_rec_mutex_unlock(&pc->mutex);
  return gstate;
}
