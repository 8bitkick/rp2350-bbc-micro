/* Host-only bridge: the real API sequencer drives the real BBC keyboard. */
#include "api.h"
static int s_touch_keys, s_web_keys;
static const char* s_touch_commands;
static unsigned s_touch_at;
void api_reply(api_req_t* r, int code, const char* fmt, ...) { r->code=code; }
void machine_break(void) { assert(!"BREAK is outside this host scene test"); }
void machine_key(int code, bool down) {
  struct keyboard_struct* keyboard=bbc_get_keyboard(s_p_bbc);
  for(unsigned key=1;key<256;key++) {
    int32_t row,col;keyboard_bbc_key_to_rowcol(key,&row,&col);
    if(row>=0 && col>=0 && ((row<<4)|col)==code) {
      if(down) keyboard_system_key_pressed(keyboard,key);
      else keyboard_system_key_released(keyboard,key);
      return;
    }
  }
  assert(!"unmapped BBC matrix key");
}
void machine_touch_key_begin(int code) {keyboard_touch_scan_begin(bbc_get_keyboard(s_p_bbc),code);}
bool machine_touch_key_scanned(void) {return keyboard_touch_scan_seen(bbc_get_keyboard(s_p_bbc));}
#include "queue_under_test.inc"
static void touch_test_key(uint8_t key) {
  int32_t row,col;char commands[32];
  keyboard_bbc_key_to_rowcol(key,&row,&col);assert(row>=0&&col>=0);
  unsigned code=(row<<4)|col;
  snprintf(commands,sizeof commands,"d%x u%x",code,code);
  if(s_touch_keys) api_touch_keys(commands);
  else {api_req_t r={.args=commands,.json=true};cmd_keys(&r);}
}
