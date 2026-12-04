#include "music_logic.h"
#include <string.h>
int music_choose_random(int count, int current, uint32_t random) {
  if (count <= 0)
    return -1;
  if (count == 1)
    return 0;
  if (current < 0 || current >= count)
    return random % (uint32_t)count;
  int chosen = random % (uint32_t)(count - 1);
  return chosen >= current ? chosen + 1 : chosen;
}
bool music_is_mp3(const char *name) {
  if (!name)
    return false;
  size_t n = strlen(name);
  if (n < 5)
    return false;
  return name[n - 4] == '.' && (name[n - 3] == 'm' || name[n - 3] == 'M') &&
         (name[n - 2] == 'p' || name[n - 2] == 'P') && name[n - 1] == '3';
}
