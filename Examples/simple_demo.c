
#define SDL_MAIN_USE_CALLBACKS 1  /* use the callbacks instead of main() */
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include "SDL_imgui.h"

static SDL_Window *window = NULL;
static SDL_Renderer *renderer = NULL;

IUITheme light_theme, dark_theme;

/* This function runs once at startup. */
SDL_AppResult SDL_AppInit(void **appstate, int argc, char *argv[])
{
    /* Create the window */
    if (!SDL_CreateWindowAndRenderer("SDL ImGui Demo", 800, 600, 0, &window, &renderer)) {
        SDL_Log("Couldn't create window and renderer: %s", SDL_GetError());
        return SDL_APP_FAILURE;
    }

    IUI_Init(window);

    light_theme = IUI_GetCurrentTheme();

    SDL_Color c = { 253, 246, 227, 255 };
    light_theme.background_color = c;
    light_theme.button_background_color = c;

    SDL_Color t = { 101, 123, 131, 255 };
    light_theme.text_color = t;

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

bool using_light_theme = false;
char str_buff[64] = { 0 };

bool show_quit_window = false;
int option_selected = 0;
float master_volume = 0;

/* This function runs once per frame, and is the heart of the program. */
SDL_AppResult SDL_AppIterate(void *appstate)
{
    const char *message = "Hello World!";

    IUI_PreTick();

    IUITheme ct = IUI_GetCurrentTheme();
    SDL_Color c = ct.background_color;
    SDL_SetRenderDrawColor(renderer, c.r, c.g, c.b, c.a);

    SDL_RenderClear(renderer);
    
    IUI_Text("Simple text");

    if (IUI_PushButton("Hello"))
    {
		SDL_Log("Hello button pressed!");
    }

    if (IUI_ToogleButton("Use light theme", &using_light_theme))
    {
        if (using_light_theme)
        {
            dark_theme = IUI_SetTheme(light_theme);
        }
        else
        {
            IUI_SetTheme(dark_theme);
        }
        SDL_Log("Boolean Option changed!");
    }

    IUI_TextEdit("Edit value:", str_buff, sizeof(str_buff));

    if (IUI_PushButton("Quit"))
    {
        SDL_Log("Quit button pressed!");
        show_quit_window = true;
    }

    const char* options[] = { "Option 1", "Option 2", "Option 3" };

    if (IUI_Select("Select one", &option_selected, options, sizeof(options) / sizeof(options[0])))
    {
        SDL_Log("Option selected %d", option_selected);
    }

    if (IUI_Slider("Volume", &master_volume))
    {
        SDL_Log("Volume is %f", master_volume);
    }

    IUI_ProgressBar("Progress", master_volume);

    if (show_quit_window)
    {
        IUI_BeginWindow("=== QUIT? ===");
        if (IUI_PushButton("No"))
        {
            show_quit_window = false;
        }
        if (IUI_PushButton("Yes"))
        {
            return SDL_APP_SUCCESS;
        }
        IUI_EndWindow();
    }

    IUI_PostTick();
    SDL_RenderPresent(renderer);
    return SDL_APP_CONTINUE;
}

/* This function runs once at shutdown. */
void SDL_AppQuit(void *appstate, SDL_AppResult result)
{
}

