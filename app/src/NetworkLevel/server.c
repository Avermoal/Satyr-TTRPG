#include "NetworkLevel/server.h"

#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>

#include "NetworkLevel/misc.h"
#include "GameState/game_state.h"
#include "Map/map_data.h"

/*Only for gtk-main thread section*/
struct masterserver* getserver()
{
  struct masterserver* ms = (struct masterserver*)calloc(1, sizeof(struct masterserver));
  if(!ms){
    return nullptr;
  }
  ms->plids = -1;
  /*Address local host on any port*/
  ms->addr = p_socket_address_new("127.0.0.1", 34534);
  if(!ms->addr){
    free(ms);
    return nullptr;
  }
  /*TCP socket create*/
  ms->tcp_socket = p_socket_new(P_SOCKET_FAMILY_INET, P_SOCKET_TYPE_STREAM, P_SOCKET_PROTOCOL_TCP, nullptr);
  if(!ms->tcp_socket){
    p_socket_address_free(ms->addr);
    free(ms);
    return nullptr;
  }
  /*TCP socket set non blocking*/
  p_socket_set_blocking(ms->tcp_socket, TRUE);
  /*Bind socket to local host address*/
  if(p_socket_bind(ms->tcp_socket, ms->addr, true, nullptr) == false){
    p_socket_free(ms->tcp_socket);
    p_socket_address_free(ms->addr);
    free(ms);
    return nullptr;
  }
  /*Mutex init*/
  g_rec_mutex_init(&ms->mutex);
  return ms;
}

void destroyserver(struct masterserver* ms)
{
  if(!ms){
    return;
  }
  if(ms->tcp_socket){
    p_socket_free(ms->tcp_socket);
    ms->tcp_socket = nullptr;
  }
  if(ms->udp_socket){
    p_socket_free(ms->udp_socket);
    ms->udp_socket = nullptr;
  }
  if(ms->clients){
    p_socket_free(ms->clients);
    ms->clients = nullptr;
  }
  if(ms->addr){
    p_socket_address_free(ms->addr);
    ms->addr = nullptr;
  }
  g_rec_mutex_clear(&ms->mutex);
  ms->plids = -1;
  free(ms);
}

/*Multy thread section*/
void server_send_game_state(PSocket* client, struct gamestate* gstate)
{
  /*Calc size of data to serialize*/
  uint32_t payloadsize = sizeof(int32_t) + sizeof(char) * strlen(gstate->gamename) + sizeof(gstate->snum) +
                         sizeof(gstate->current_scene_id) + sizeof(gstate->tnum) + sizeof(gstate->mnum);
  for(int32_t i = 0; i < gstate->snum; ++i){
    payloadsize += sizeof(gstate->gscns[i].lrnum);
    for(int32_t j = 0; j < gstate->gscns[i].lrnum; ++j){
      payloadsize += sizeof(gstate->gscns[i].ls[j].rnum);
      payloadsize += sizeof(gstate->gscns[i].ls[j].type);
      payloadsize += sizeof(gstate->gscns[i].ls[j].gridstep);
      payloadsize += sizeof(gstate->gscns[i].ls[j].gridopacity);
      /*Rectangles*/
      payloadsize += gstate->gscns[i].ls[j].rnum * sizeof(*gstate->gscns[i].ls[j].rects);
      /*Tokens id*/
      payloadsize += gstate->gscns[i].ls[j].rnum * sizeof(*gstate->gscns[i].ls[j].tokid);
      payloadsize += sizeof(gstate->gscns[i].ls[j].toktype);
    }
  }
  for(int32_t i = 0; i < gstate->tnum; ++i){
    payloadsize += sizeof(gstate->tokens[i].type);
    payloadsize += sizeof(gstate->tokens[i].id);
    payloadsize += sizeof(gstate->tokens[i].u0);
    payloadsize += sizeof(gstate->tokens[i].v0);
    payloadsize += sizeof(gstate->tokens[i].u1);
    payloadsize += sizeof(gstate->tokens[i].v1);
  }
  for(int32_t i = 0; i < gstate->mnum; ++i){
    payloadsize += sizeof(gstate->maps[i].type);
    payloadsize += sizeof(gstate->maps[i].id);
    payloadsize += sizeof(gstate->maps[i].u0);
    payloadsize += sizeof(gstate->maps[i].v0);
    payloadsize += sizeof(gstate->maps[i].u1);
    payloadsize += sizeof(gstate->maps[i].v1);
  }
  uint32_t totalsize = sizeof(uint32_t) + payloadsize;
  /*Allocate buffer*/
  uint8_t* buffer = (uint8_t*)calloc(1, totalsize);
  size_t offset = 0;
  /*Write header*/
  setbufiu(buffer, &offset, payloadsize);
  /*Write body*/
    /*Write gamename length*/
  setbufi(buffer, &offset, strlen(gstate->gamename));
    /*Write gamename*/
  memcpy(buffer + offset, gstate->gamename, sizeof(char) * strlen(gstate->gamename));
  offset += sizeof(char) * strlen(gstate->gamename);
    /*Wriet snum*/
  setbufi(buffer, &offset, gstate->snum);
    /*Write current scene id*/
  setbufi(buffer, &offset, gstate->current_scene_id);
    /*Write tnum*/
  setbufi(buffer, &offset, gstate->tnum);
    /*Write mnum*/
  setbufi(buffer, &offset, gstate->mnum);
    /*Write scenes*/
  for(int32_t i = 0; i < gstate->snum; ++i){
      /*Write lrnum*/
    setbufi(buffer, &offset, gstate->gscns[i].lrnum);
    for(int32_t j = 0; j < gstate->gscns[i].lrnum; ++j){
      /*Write layers*/
        /*Write rnum*/
      setbufi(buffer, &offset, gstate->gscns[i].ls[j].rnum);
        /*Write type*/
      setbufiu(buffer, &offset, gstate->gscns[i].ls[j].type);
        /*Write gridstep*/
      setbufi(buffer, &offset, gstate->gscns[i].ls[j].gridstep);
        /*Write gridopacity*/
      uint32_t tmpgo = 0;
      memcpy(&tmpgo, &gstate->gscns[i].ls[j].gridopacity, sizeof(tmpgo));
      setbufiu(buffer, &offset, tmpgo);
        /*Write toktype*/
      setbufi(buffer, &offset, gstate->gscns[i].ls[j].toktype);
      for(int32_t k = 0; k < gstate->gscns[i].ls[j].rnum; ++k){
          /*Write rectangle*/
        for(int32_t p = 0; p < VERTEX_PER_RECT; ++p){
          struct rectangle* R = &gstate->gscns[i].ls[j].rects[k];
          uint32_t tmpx, tmpy;
          uint32_t tmpu, tmpv;
          uint32_t tmpr, tmpg, tmpb, tmpa;
            /*From flaot to uint32_t*/
          memcpy(&tmpx, &R->vert[p].x, sizeof(tmpx));
          memcpy(&tmpy, &R->vert[p].y, sizeof(tmpy));
          memcpy(&tmpu, &R->vert[p].u, sizeof(tmpu));
          memcpy(&tmpv, &R->vert[p].v, sizeof(tmpv));
          memcpy(&tmpr, &R->vert[p].r, sizeof(tmpr));
          memcpy(&tmpg, &R->vert[p].g, sizeof(tmpg));
          memcpy(&tmpb, &R->vert[p].b, sizeof(tmpb));
          memcpy(&tmpa, &R->vert[p].a, sizeof(tmpa));
            /*Set to buffer*/
          setbufiu(buffer, &offset, tmpx);
          setbufiu(buffer, &offset, tmpy);
          setbufiu(buffer, &offset, tmpu);
          setbufiu(buffer, &offset, tmpv);
          setbufiu(buffer, &offset, tmpr);
          setbufiu(buffer, &offset, tmpg);
          setbufiu(buffer, &offset, tmpb);
          setbufiu(buffer, &offset, tmpa);
        }
          /*Write tokid*/
        setbufi(buffer, &offset, gstate->gscns[i].ls[j].tokid[k]);
      }
    }
  }
    /*Write tokens*/
  for(int32_t i = 0; i < gstate->tnum; ++i){
    uint32_t tmpuv = 0;
    setbufi(buffer, &offset, gstate->tokens[i].type);
    setbufi(buffer, &offset, gstate->tokens[i].id);
    memcpy(&tmpuv, &gstate->tokens[i].u0, sizeof(uint32_t));
    setbufiu(buffer, &offset, tmpuv);
    memcpy(&tmpuv, &gstate->tokens[i].v0, sizeof(uint32_t));
    setbufiu(buffer, &offset, tmpuv);
    memcpy(&tmpuv, &gstate->tokens[i].u1, sizeof(uint32_t));
    setbufiu(buffer, &offset, tmpuv);
    memcpy(&tmpuv, &gstate->tokens[i].v1, sizeof(uint32_t));
    setbufiu(buffer, &offset, tmpuv);
  }
    /*Write maps*/
  for(int32_t i = 0; i < gstate->tnum; ++i){
    uint32_t tmpuv = 0;
    setbufi(buffer, &offset, gstate->maps[i].type);
    setbufi(buffer, &offset, gstate->maps[i].id);
    memcpy(&tmpuv, &gstate->maps[i].u0, sizeof(uint32_t));
    setbufiu(buffer, &offset, tmpuv);
    memcpy(&tmpuv, &gstate->maps[i].v0, sizeof(uint32_t));
    setbufiu(buffer, &offset, tmpuv);
    memcpy(&tmpuv, &gstate->maps[i].u1, sizeof(uint32_t));
    setbufiu(buffer, &offset, tmpuv);
    memcpy(&tmpuv, &gstate->maps[i].v1, sizeof(uint32_t));
    setbufiu(buffer, &offset, tmpuv);
  }
  /*Send buffer to all connections*/
  if(!send_all_by_TCP(client, buffer, totalsize)){
    g_print("Can not send gamestate\n");
  }
  /*Free*/
  free(buffer);
}

void serverpolling(struct masterserver* ms, struct gamestate* gstate)
{
  g_rec_mutex_lock(&ms->mutex);
  /*Get new connections*/
  if(p_socket_io_condition_wait(ms->tcp_socket, P_SOCKET_IO_CONDITION_POLLIN, nullptr)){
    if(p_socket_listen(ms->tcp_socket, nullptr)){
      ms->clients = p_socket_accept(ms->tcp_socket, nullptr);
      ms->plids++;
      char plid[16];
      snprintf(plid, sizeof(plid), "%d", ms->plids);
      p_socket_send(ms->clients, plid, sizeof(plid) - 1, nullptr);
      server_send_game_state(ms->clients, gstate);
    }
  }
  g_rec_mutex_unlock(&ms->mutex);
}

int32_t get_server_port(struct masterserver* ms)
{
  g_rec_mutex_lock(&ms->mutex);
  int32_t ret = p_socket_address_get_port(ms->addr);
  g_rec_mutex_unlock(&ms->mutex);
  return ret;
}

char* get_server_port_in_text(struct masterserver* ms)
{
  g_rec_mutex_lock(&ms->mutex);
  int32_t port = p_socket_address_get_port(ms->addr);
  char* ret = g_strdup_printf("%d", port);
  g_rec_mutex_unlock(&ms->mutex);
  return ret;
}
