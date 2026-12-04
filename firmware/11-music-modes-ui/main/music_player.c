// SD文件、MP3解码器与I2S全部由同一后台任务拥有；UI仅发短命令/取快照。
#include "music_player.h"
#include "driver/gpio.h"
#include "driver/i2s_std.h"
#include "driver/sdmmc_host.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_vfs_fat.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "mp3dec.h"
#include "music_logic.h"
#include "nvs.h"
#include "sdmmc_cmd.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#define MAX_TRACKS 256
#define PATH_CAP 384
#define INPUT_CAP 8192
static const char *TAG = "MUSIC";
static portMUX_TYPE guard = portMUX_INITIALIZER_UNLOCKED;
static music_view_t published;
static QueueHandle_t requests;
typedef struct {
  music_command_t command;
  int value;
} request_t;
static char (*tracks)[PATH_CAP];
static sdmmc_card_t *card;
static music_view_t state = {.index = -1, .volume = 25};
static i2s_chan_handle_t audio;
static FILE *file;
static HMP3Decoder decoder;
static uint8_t *input;
static int16_t *pcm, *stereo;
static int remaining;
static bool eof, running, paused;
static uint64_t played_us;
static uint32_t track_frames;
static int history[64], history_size, history_position = -1, failed_tracks;
static void publish(void) {
  portENTER_CRITICAL(&guard);
  published = state;
  portEXIT_CRITICAL(&guard);
}
void music_player_snapshot(music_view_t *out) {
  portENTER_CRITICAL(&guard);
  *out = published;
  portEXIT_CRITICAL(&guard);
}
static void close_file(void) {
  if (file) {
    fclose(file);
    file = NULL;
  }
  if (decoder) {
    MP3FreeDecoder(decoder);
    decoder = NULL;
  }
  remaining = 0;
  eof = false;
  running = false;
  paused = false;
  state.playing = false;
  state.paused = false;
}
static esp_err_t audio_init(void) {
  i2s_chan_config_t channel =
      I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_1, I2S_ROLE_MASTER);
  channel.auto_clear = true;
  esp_err_t e = i2s_new_channel(&channel, &audio, NULL);
  if (e != ESP_OK)
    return e;
  i2s_std_config_t c = {.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(44100),
                        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(
                            I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
                        .gpio_cfg = {.mclk = I2S_GPIO_UNUSED,
                                     .bclk = 48,
                                     .ws = 38,
                                     .dout = 47,
                                     .din = I2S_GPIO_UNUSED}};
  e = i2s_channel_init_std_mode(audio, &c);
  if (e != ESP_OK)
    return e;
  return i2s_channel_enable(audio);
}
static void walk(const char *path, int depth) {
  DIR *dir = opendir(path);
  if (!dir)
    return;
  struct dirent *entry;
  while ((entry = readdir(dir))) {
    if (entry->d_name[0] == '.')
      continue;
    if (state.count >= MAX_TRACKS) {
      state.limited = true;
      break;
    }
    char full[PATH_CAP];
    int n = snprintf(full, sizeof full, "%s/%s", path, entry->d_name);
    if (n < 0 || (size_t)n >= sizeof full) {
      state.limited = true;
      continue;
    }
    struct stat st;
    if (stat(full, &st) != 0)
      continue;
    if (S_ISDIR(st.st_mode)) {
      if (depth < 4)
        walk(full, depth + 1);
      else
        state.limited = true;
    } else if (S_ISREG(st.st_mode) && music_is_mp3(entry->d_name)) {
      snprintf(tracks[state.count++], PATH_CAP, "%s", full);
    }
  }
  closedir(dir);
}
static int compare_tracks(const void *a, const void *b) {
  return strcasecmp((const char *)a, (const char *)b);
}
static void scan(void) {
  close_file();
  state.scanning = true;
  state.count = 0;
  state.index = -1;
  state.title[0] = 0;
  state.limited = false;
  state.error = 0;
  history_size = 0;
  history_position = -1;
  publish();
  if (card) {
    esp_vfs_fat_sdcard_unmount("/sdcard", card);
    card = NULL;
  }
  state.sd_ready = false;
  // SDMMC 1bit，D3保持高；绝不格式化/修复/覆盖用户卡中文件。
  gpio_config_t d3 = {.pin_bit_mask = 1ULL << 21, .mode = GPIO_MODE_OUTPUT};
  gpio_config(&d3);
  gpio_set_level(21, 1);
  esp_vfs_fat_sdmmc_mount_config_t mount = {.format_if_mount_failed = false,
                                            .max_files = 5,
                                            .allocation_unit_size = 16384};
  sdmmc_host_t host = SDMMC_HOST_DEFAULT();
  host.max_freq_khz = 10000;
  sdmmc_slot_config_t slot = SDMMC_SLOT_CONFIG_DEFAULT();
  slot.width = 1;
  slot.clk = 14;
  slot.cmd = 17;
  slot.d0 = 16;
  slot.d1 = GPIO_NUM_NC;
  slot.d2 = GPIO_NUM_NC;
  slot.d3 = GPIO_NUM_NC;
  slot.flags |= SDMMC_SLOT_FLAG_INTERNAL_PULLUP;
  esp_err_t e = esp_vfs_fat_sdmmc_mount("/sdcard", &host, &slot, &mount, &card);
  if (e == ESP_OK) {
    state.sd_ready = true;
    walk("/sdcard", 0);
    qsort(tracks, state.count, PATH_CAP, compare_tracks);
  } else {
    state.error = e;
    ESP_LOGW(TAG, "SD mount failed %s; card untouched", esp_err_to_name(e));
  }
  state.scanning = false;
  failed_tracks = 0;
  publish();
}
static void append_history(int index) {
  if (history_position + 1 < history_size)
    history_size = history_position + 1;
  if (history_size == 64) {
    memmove(history, history + 1, 63 * sizeof(int));
    history_size = 63;
  }
  history[history_size++] = index;
  history_position = history_size - 1;
}
static bool start_track(int index, bool remember) {
  close_file();
  played_us = 0;
  track_frames = 0;
  state.elapsed_ms = 0;
  state.sample_rate = 0;
  if (index < 0 || index >= state.count || !state.audio_ready)
    return false;
  file = fopen(tracks[index], "rb");
  if (!file) {
    state.error = ESP_ERR_NOT_FOUND;
    publish();
    return false;
  }
  decoder = MP3InitDecoder();
  if (!decoder) {
    close_file();
    state.error = ESP_ERR_NO_MEM;
    publish();
    return false;
  }
  // Skip ID3v2 without buffering potentially megabytes of artwork into RAM.
  uint8_t tag[10];
  size_t n = fread(tag, 1, sizeof tag, file);
  if (n == 10 && memcmp(tag, "ID3", 3) == 0) {
    uint32_t size = ((tag[6] & 127) << 21) | ((tag[7] & 127) << 14) |
                    ((tag[8] & 127) << 7) | (tag[9] & 127);
    if (fseek(file, (long)size + 10 + ((tag[5] & 16) ? 10 : 0), SEEK_SET) !=
        0) {
      close_file();
      state.error = ESP_FAIL;
      publish();
      return false;
    }
  } else
    rewind(file);
  state.index = index;
  const char *name = strrchr(tracks[index], '/');
  name = name ? name + 1 : tracks[index];
  size_t len = strlen(name);
  if (len > 4)
    len -= 4;
  if (len >= sizeof state.title)
    len = sizeof state.title - 1;
  while (len > 0 && ((unsigned char)name[len] & 0xc0) == 0x80)
    len--;
  memcpy(state.title, name, len);
  state.title[len] = 0;
  if (remember)
    append_history(index);
  running = true;
  paused = false;
  state.playing = true;
  state.paused = false;
  state.error = 0;
  state.track_starts++;
  remaining = 0;
  eof = false;
  publish();
  return true;
}
static void next_track(void) {
  if(state.count==0)return;
  if(state.mode==MUSIC_MODE_RANDOM&&history_position+1<history_size) {
    start_track(history[++history_position],false);
  } else {
    int next=music_choose_track(state.count,state.index,state.mode,1,false,esp_random());
    start_track(next,true);
  }
}
static void finish_track(void) {
  bool good=track_frames>0;
  int old=state.index;
  if(good){failed_tracks=0;state.natural_ends++;}else failed_tracks++;
  close_file();
  if(state.count&&failed_tracks<state.count) {
    int next=music_choose_track(state.count,old,state.mode,1,good,esp_random());
    // 坏文件不执行单曲重播；依序跳过避免反复卡住损坏曲。
    if(!good)next=(old+1)%state.count;
    start_track(next,good&&next!=old);
  }else{state.error=ESP_ERR_NOT_SUPPORTED;publish();}
}
static void save_mode(void) {
  nvs_handle_t n;esp_err_t e=nvs_open("musicprefs",NVS_READWRITE,&n);
  if(e==ESP_OK){e=nvs_set_u8(n,"mode",state.mode);if(e==ESP_OK)e=nvs_commit(n);
    uint8_t v=255;if(e==ESP_OK)e=nvs_get_u8(n,"mode",&v);if(e==ESP_OK&&v!=state.mode)e=ESP_FAIL;nvs_close(n);}
  state.mode_save_error=e;
}
static void handle(request_t r) {
  switch (r.command) {
  case MUSIC_SET_MODE:
  case MUSIC_CYCLE_MODE: {
    int mode=r.command==MUSIC_CYCLE_MODE?(state.mode+1)%3:r.value;
    if(mode>=MUSIC_MODE_RANDOM&&mode<=MUSIC_MODE_REPEAT_ONE&&mode!=(int)state.mode){
      state.mode=mode;history_size=0;history_position=-1;
      if(state.index>=0)append_history(state.index);
      save_mode();publish();
    }
    break;
  }
  case MUSIC_RESCAN:
    scan();
    break;
  case MUSIC_SET_VOLUME:
    state.volume = r.value < 0 ? 0 : r.value > 100 ? 100 : r.value;
    publish();
    break;
  case MUSIC_STOP:
    close_file();
    publish();
    break;
  case MUSIC_PLAY_PAUSE:
    if (!state.sd_ready || !state.count || !state.audio_ready) {
      state.error = state.sd_ready ? ESP_ERR_NOT_FOUND : ESP_ERR_INVALID_STATE;
      publish();
      break;
    }
    if (running) {
      paused = !paused;
      state.paused = paused;
      state.playing = !paused;
      publish();
    } else {
      failed_tracks = 0;
      start_track(music_choose_track(state.count,state.index,state.mode,1,false,esp_random()),true);
    }
    break;
  case MUSIC_NEXT:
    failed_tracks = 0;
    next_track();
    break;
  case MUSIC_PREVIOUS:
    failed_tracks = 0;
    if(state.mode!=MUSIC_MODE_RANDOM){
      start_track(music_choose_track(state.count,state.index,state.mode,-1,false,esp_random()),true);
    } else if (history_position > 0) {
      start_track(history[--history_position], false);
    } else if (state.index >= 0)
      start_track(state.index, false);
    else
      next_track();
    break;
  default:
    break;
  }
}
static bool output_frame(const MP3FrameInfo *f) {
  if (f->bitsPerSample != 16 || f->samprate < 8000 || f->samprate > 48000 ||
      (f->nChans != 1 && f->nChans != 2) || f->outputSamps <= 0 ||
      f->outputSamps > 2304)
    return false;
  if (state.sample_rate != (uint32_t)f->samprate) {
    i2s_channel_disable(audio);
    i2s_std_clk_config_t clk = I2S_STD_CLK_DEFAULT_CONFIG(f->samprate);
    esp_err_t e = i2s_channel_reconfig_std_clock(audio, &clk);
    if (e == ESP_OK)
      e = i2s_channel_enable(audio);
    if (e != ESP_OK)
      return false;
    state.sample_rate = f->samprate;
  }
  int frames = f->outputSamps / f->nChans;
  for (int i = 0; i < frames; i++) {
    stereo[2 * i] = (int32_t)pcm[i * f->nChans] * state.volume / 100;
    stereo[2 * i + 1] =
        (int32_t)pcm[i * f->nChans + (f->nChans == 2)] * state.volume / 100;
  }
  size_t total = frames * 4, offset = 0;
  while (offset < total) {
    size_t written = 0;
    esp_err_t e = i2s_channel_write(audio, (uint8_t *)stereo + offset,
                                    total - offset, &written, 300);
    if (e != ESP_OK || written == 0)
      return false;
    offset += written;
  }
  played_us += (uint64_t)frames * 1000000 / f->samprate;
  state.elapsed_ms = played_us / 1000;
  state.decoded_frames++;
  track_frames++;
  state.bytes_output += total;
  failed_tracks = 0;
  publish();
  return true;
}
static void decode_step(void) {
  if (remaining < 2048 && !eof) {
    size_t n = fread(input + remaining, 1, INPUT_CAP - remaining, file);
    remaining += n;
    if (!n)
      eof = true;
    if (ferror(file)) {
      state.error = ESP_FAIL;
      close_file();
      publish();
      return;
    }
  }
  if (remaining < 4 && eof) {finish_track();return;}
  int sync = MP3FindSyncWord(input, remaining);
  if (sync < 0) {
    if (eof) {
      finish_track();
    } else {
      int keep = remaining < 3 ? remaining : 3;
      memmove(input, input + remaining - keep, keep);
      remaining = keep;
    }
    return;
  }
  if (sync) {
    memmove(input, input + sync, remaining - sync);
    remaining -= sync;
  }
  unsigned char *read = input;
  int before = remaining, left = remaining;
  int e = MP3Decode(decoder, &read, &left, pcm, 0);
  int consumed = before - left;
  if (consumed > 0 && consumed <= before) {
    memmove(input, read, left);
    remaining = left;
  } else if (e != ERR_MP3_INDATA_UNDERFLOW) {
    memmove(input, input + 1, --remaining);
  }
  if (e == ERR_MP3_NONE) {
    MP3FrameInfo info;
    MP3GetLastFrameInfo(decoder, &info);
    if (!output_frame(&info)) {
      state.error = ESP_FAIL;
      close_file();
      publish();
    }
  } else if (e == ERR_MP3_INDATA_UNDERFLOW) {
    if (eof) {
      finish_track();
    } else if (remaining < INPUT_CAP) {
      size_t n = fread(input + remaining, 1, INPUT_CAP - remaining, file);
      remaining += n;
      if (!n)
        eof = true;
    } else {
      memmove(input, input + 1, --remaining);
    }
  }
}
static void task(void *arg) {
  (void)arg;
  tracks = heap_caps_calloc(MAX_TRACKS, PATH_CAP,
                            MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  input = heap_caps_malloc(INPUT_CAP, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  pcm = heap_caps_malloc(2304 * 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  stereo = heap_caps_malloc(2304 * 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!tracks || !input || !pcm || !stereo) {
    state.error = ESP_ERR_NO_MEM;
    publish();
    vTaskDelete(NULL);
    return;
  }
  nvs_handle_t prefs;
  if(nvs_open("musicprefs",NVS_READONLY,&prefs)==ESP_OK){uint8_t m=0;if(nvs_get_u8(prefs,"mode",&m)==ESP_OK&&m<=MUSIC_MODE_REPEAT_ONE)state.mode=m;nvs_close(prefs);}
  state.audio_ready = audio_init() == ESP_OK;
  scan();
  TickType_t retry = xTaskGetTickCount();
  while (1) {
    request_t r;
    if (xQueueReceive(requests, &r,
                      running && !paused ? 0 : pdMS_TO_TICKS(40)) == pdTRUE)
      handle(r);
    if (running && !paused) {
      decode_step();
      vTaskDelay(1); // 损坏MP3也必须让出CPU，避免扫描垃圾数据触发idle看门狗。
    } else if (!state.sd_ready &&
               xTaskGetTickCount() - retry > pdMS_TO_TICKS(10000)) {
      scan();
      retry = xTaskGetTickCount();
    }
  }
}
void music_player_init(void) {
  published = state;
  requests = xQueueCreate(12, sizeof(request_t));
  assert(requests);
  ESP_ERROR_CHECK(
      xTaskCreatePinnedToCore(task, "sd_mp3", 14336, NULL, 4, NULL, 0) == pdPASS
          ? ESP_OK
          : ESP_ERR_NO_MEM);
}
esp_err_t music_player_command(music_command_t c, int value) {
  if (!requests || c < MUSIC_PLAY_PAUSE || c > MUSIC_CYCLE_MODE)
    return ESP_ERR_INVALID_ARG;
  request_t r = {c, value};
  return xQueueSend(requests, &r, 0) == pdTRUE ? ESP_OK : ESP_ERR_TIMEOUT;
}
