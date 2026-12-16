#pragma once
#include <stdint.h>
struct Song { uint32_t name, artist, album, folder, file, seconds; };
struct Group { uint32_t name, sub, start, count, serverId; };
extern const char pool[];
extern const Song songs[];
extern const Group artists[], albums[], lists[], discography[];
extern const uint16_t members[];
extern const int nsongs,nartists,nalbums,nlists;
