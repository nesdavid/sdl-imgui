/*
  Copyright (C) 1997-2026 Sam Lantinga <slouken@libsdl.org>

  This software is provided 'as-is', without any express or implied
  warranty.  In no event will the authors be held liable for any damages
  arising from the use of this software.

  Permission is granted to anyone to use this software for any purpose,
  including commercial applications, and to alter it and redistribute it
  freely.
*/
#define SDL_MAIN_USE_CALLBACKS 1  /* use the callbacks instead of main() */
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include "SDL_imgui.h"

static SDL_Window *window = NULL;
static SDL_Renderer *renderer = NULL;

/* This function runs once at startup. */
SDL_AppResult SDL_AppInit(void **appstate, int argc, char *argv[])
{
    /* Create the window */
    if (!SDL_CreateWindowAndRenderer("SDL ImGui Demo", 800, 600, 0, &window, &renderer)) {
        SDL_Log("Couldn't create window and renderer: %s", SDL_GetError());
        return SDL_APP_FAILURE;
    }

    IUI_Init(window);

    return SDL_APP_CONTINUE;
}

/* This function runs when a new event (mouse input, keypresses, etc) occurs. */
SDL_AppResult SDL_AppEvent(void *appstate, SDL_Event *event)
{
    if (event->type == SDL_EVENT_QUIT)
    {
        return SDL_APP_SUCCESS;  /* end the program, reporting success to the OS. */
    }
    return SDL_APP_CONTINUE;
}

bool bool_option = false;
char str_buff[64] = { 0 };

/* This function runs once per frame, and is the heart of the program. */
SDL_AppResult SDL_AppIterate(void *appstate)
{
    const char *message = "Hello World!";
    float x, y;

    IUI_PreTick();

    if (bool_option)
    {
        SDL_SetRenderDrawColor(renderer, 110, 110, 110, 255);
    }
    else
    {
        SDL_SetRenderDrawColor(renderer, 50, 50, 50, 255);
    }

    SDL_RenderClear(renderer);
    SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
    
    IUI_Text("Simple text");

    if (IUI_PushButton("Hello"))
    {
		SDL_Log("Hello button pressed!");
    }

    if (IUI_ToogleButton("Change background color", &bool_option))
    {
        SDL_Log("Boolean Option changed!");
    }

    IUI_TextEdit("Edit value:", str_buff, sizeof(str_buff));

    if (IUI_PushButton("Quit"))
    {
        SDL_Log("Quit button pressed!");
        return SDL_APP_SUCCESS;
    }

    IUI_PostTick();
    SDL_RenderPresent(renderer);
    return SDL_APP_CONTINUE;
}

/* This function runs once at shutdown. */
void SDL_AppQuit(void *appstate, SDL_AppResult result)
{
}

