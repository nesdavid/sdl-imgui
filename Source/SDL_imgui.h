#pragma once

/* Copyright David Roguin
* 
*  An attempt to make an instant mode GUI with SDL as backend.
*/

#ifdef SDLIMGUI_EXPORTS
#define SDLIMGUI_DECLSPEC __declspec(dllexport)
#else
#define SDLIMGUI_DECLSPEC __declspec(dllimport)
#endif

#include <stdbool.h>
#include <SDL3/SDL_pixels.h>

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

#ifdef _cplusplus
extern "C"
{
#endif
	SDLIMGUI_DECLSPEC bool IUI_Init(struct SDL_Window* window);

	/* Run before the game tick or any other Imgui call on this frame. */
	SDLIMGUI_DECLSPEC void IUI_PreTick();

	/* Run after the game tick. */
	SDLIMGUI_DECLSPEC void IUI_PostTick();

	//Set a new theme and returns the old one
	SDLIMGUI_DECLSPEC IUITheme IUI_SetTheme(IUITheme theme);
	SDLIMGUI_DECLSPEC IUITheme IUI_GetCurrentTheme();

	SDLIMGUI_DECLSPEC void IUI_Text(const char* str);
	SDLIMGUI_DECLSPEC bool IUI_TextEdit(const char* name, char* text, Uint32 size);
	SDLIMGUI_DECLSPEC bool IUI_PushButton(const char* str);
	SDLIMGUI_DECLSPEC bool IUI_ToogleButton(const char* name, bool* bool_option);
	SDLIMGUI_DECLSPEC bool IUI_Select(const char* title, int* option_selected, const char** options, int options_count);
	SDLIMGUI_DECLSPEC bool IUI_Slider(const char* title, float* value);
	SDLIMGUI_DECLSPEC void IUI_ProgressBar(const char* title, float value);

	SDLIMGUI_DECLSPEC void IUI_BeginWindow(const char* title);
	SDLIMGUI_DECLSPEC void IUI_EndWindow();

#ifdef _cplusplus
}
#endif
