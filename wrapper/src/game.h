#pragma once
#include <windows.h>
/* game.c: Boss Rally (BRD3D.dll) patches: install folder, CD check, saves, CD audio */
void game_init(HMODULE game, const char *dir, const char *ini);
