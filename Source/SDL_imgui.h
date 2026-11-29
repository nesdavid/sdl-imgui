#pragma once

/* Copyright David Roguin
* 
*  An attempt to make an instant mode GUI with SDL as backend.
*/

#include <stdbool.h>

struct SDL_Renderer;

bool IUI_Init(SDL_Window* window);

/* Run before the game tick or any other Imgui call on this frame. */
void IUI_PreTick();

/* Run after the game tick. */
void IUI_PostTick();

void IUI_Text(const char* str);
bool IUI_TextEdit(const char* name, char* text, Uint32 size);
bool IUI_PushButton(const char* str);
bool IUI_ToogleButton(const char* name, bool* bool_option);
