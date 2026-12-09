#pragma once

/* Copyright David Roguin
* 
*  An attempt to make an instant mode GUI with SDL as backend.
*/

#include <stdbool.h>

struct SDL_Renderer;

typedef struct
{
	SDL_Color background_color;
	SDL_Color text_color;
	SDL_Color hover_color;
	SDL_Color focus_color;
	SDL_Color button_background_color;
	SDL_Color outline_color;
} IUITheme;

bool IUI_Init(SDL_Window* window);

/* Run before the game tick or any other Imgui call on this frame. */
void IUI_PreTick();

/* Run after the game tick. */
void IUI_PostTick();

//Set a new theme and returns the old one
IUITheme IUI_SetTheme(IUITheme theme);
IUITheme IUI_GetCurrentTheme();

void IUI_Text(const char* str);
bool IUI_TextEdit(const char* name, char* text, Uint32 size);
bool IUI_PushButton(const char* str);
bool IUI_ToogleButton(const char* name, bool* bool_option);
bool IUI_Select(const char* title, int* option_selected, const char** options, int options_count);
bool IUI_Slider(const char* title, float* value);
void IUI_ProgressBar(const char* title, float value);

void IUI_BeginWindow(const char* title);
void IUI_EndWindow();

