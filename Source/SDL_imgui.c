
#include <SDL3/SDL_render.h>
#include <SDL3/SDL_mouse.h>
#include "SDL_imgui.h"

typedef struct
{
	int x;
	int y;
} UICursor;

typedef struct
{
	float h;
} UIFontSpec;

typedef enum UIState
{
	UIState_Default,

	UIState_Hover,
	UIState_Pressed,

	//Not sure about this as state cause it's only one frame. 
	UIState_Clicked,
} UIState;

// Some events will be processed in one frame and then gone. There's no need for an event queue right now.
// TODO: There's no difference yet between escape and commit
typedef enum UITextEditEvent
{
	UITextEditEvent_None,

	UITextEditEvent_Backspace,
	UITextEditEvent_Delete,
	UITextEditEvent_Escape,
	UITextEditEvent_Commit,
	UITextEditEvent_MoveSelectionForwards,
	UITextEditEvent_MoveSelectionBackwards,

} UITextEditEvent;

typedef struct
{
	int id;

	float x;
	float y;
	float w;
	float h;

	//bigger is front
	int z;

	struct IUIWidget* Next;
	struct IUIWidget* FirstChild;
} IUIWidget;

typedef struct
{
	SDL_Color normal_text_color;
	SDL_Color hovered_text_color;
} IUTheme;

#define SG_MAX 128
#define BUFFER_MAX 64
#define BLINKING_TIME 1
typedef struct
{
	int hovered_id;
	int focus_id;
	UIState state;
	IUIWidget scene_graph[SG_MAX];

	char text_buffer[BUFFER_MAX];
	int text_cursor_pos;
	float text_cursor_blinking_timer;

	//At least it should hold a couple of them
	UITextEditEvent last_event;
	char last_key_pressed[8];

	Uint32 frame_count;
	int last_ticks[2];
	SDL_Renderer* renderer;
	IUIWidget screen;
	IUTheme theme;
} UIContext;

static IUIWidget* GetNewWidgetInSceneGraph(UIContext* context, int wid)
{
	int pos = wid % SG_MAX;

	IUIWidget* W = context->scene_graph + pos;
	//empty space, take it
	if (W->id == 0)
	{
		W->id = wid;
		return W;
	}

	//id occupied, look for next one
	int newpos = pos;
	while (W->id != 0)
	{
		if (newpos == SG_MAX-1)
		{
			newpos = 0;
		}
		else
		{
			++newpos;
		}

		if (newpos == pos)
		{
			SDL_Log("Not possible to find an empty space, all slots are occupied");
			return 0;
		}

		W = context->scene_graph + newpos;
		if (W->id == 0)
		{
			W->id = wid;
			return W;
		}
	}

	return 0;
}

static UICursor gcursor = { 0 };
static UIFontSpec gfont = {8};
static UIContext gcontext = { 0 };

static float get_elapsed_millis()
{
	return (gcontext.last_ticks[1] - gcontext.last_ticks[0]) / 1000.0f;
}

static char* find_insert_pos()
{
	const char* insert_pos = gcontext.text_buffer;
	for (int i = 0; i < gcontext.text_cursor_pos - 1; ++i)
	{
		SDL_StepUTF8(&insert_pos, 0);
	}

	return insert_pos;
}

static bool event_callback(void* user_data, SDL_Event* ev)
{
	if (ev->type == SDL_EVENT_TEXT_INPUT || ev->type == SDL_EVENT_TEXT_EDITING)
	{
		SDL_strlcpy(gcontext.last_key_pressed, ev->text.text, sizeof(gcontext.last_key_pressed));
	}
	else if (ev->type == SDL_EVENT_KEY_DOWN)
	{
		if (ev->key.key == SDLK_RETURN || ev->key.key == SDLK_RETURN2 || ev->key.key == SDLK_KP_ENTER || ev->key.key == SDLK_ESCAPE)
		{
			gcontext.last_event = UITextEditEvent_Commit;
		}
		else if (ev->key.key == SDLK_BACKSPACE)
		{
			gcontext.last_event = UITextEditEvent_Backspace;
		}
		else if (ev->key.key == SDLK_DELETE)
		{
			gcontext.last_event = UITextEditEvent_Delete;
		}
		else if (ev->key.key == SDLK_RIGHT)
		{
			gcontext.last_event = UITextEditEvent_MoveSelectionForwards;
		}
		else if (ev->key.key == SDLK_LEFT)
		{
			gcontext.last_event = UITextEditEvent_MoveSelectionBackwards;
		}
	}

	return true;
}

bool IUI_Init(SDL_Window* window)
{
	int W, H;
	SDL_GetWindowSize(window, &W, &H);
	gcontext.screen.w = W;
	gcontext.screen.h = H;
	gcontext.renderer = SDL_GetRenderer(window);
	
	SDL_Color n = { 255, 255, 255, 255 };
	gcontext.theme.normal_text_color = n;
	SDL_Color h = { 245, 255, 155, 255 };
	gcontext.theme.hovered_text_color = h;

	gcontext.last_ticks[0] = SDL_GetTicks();
	gcontext.last_ticks[1] = SDL_GetTicks();

	SDL_AddEventWatch(event_callback, 0);

	return true;
}

void IUI_PreTick()
{
}

void IUI_PostTick()
{
	float mx, my;
	SDL_MouseButtonFlags button_flags = SDL_GetMouseState(&mx, &my);

	int possible_hover_id = 0;
	int zlayer = 0;

	for (int i = 0; i < SG_MAX; ++i)
	{
		IUIWidget* W = gcontext.scene_graph + i;
		if (W->id != 0)
		{
			SDL_Point mp = { (int)mx, (int)my };
			SDL_Rect col_rect = { W->x, W->y, W->w, W->h };
			if (SDL_PointInRect(&mp, &col_rect))
			{
				if (zlayer <= W->z)
				{
					possible_hover_id = W->id;
					zlayer = W->z;
				}
			}
		}
	}

	if (possible_hover_id)
	{
		if (gcontext.state == UIState_Hover && (button_flags & SDL_BUTTON_LMASK))
		{
			//SDL_Log("%d Pressed", possible_hover_id);
			gcontext.state = UIState_Pressed;
		}
		else if (button_flags == 0)
		{
			if (gcontext.state == UIState_Pressed)
			{
				//SDL_Log("%d Clicked", possible_hover_id);
				gcontext.state = UIState_Clicked;
			}
			else
			{
				//SDL_Log("%d Hover", possible_hover_id);
				gcontext.state = UIState_Hover;
			}
		}
	}
	else
	{
		gcontext.state = UIState_Default;
	}

	gcontext.hovered_id = possible_hover_id;
	gcursor.y = gcursor.x = 0;
	gcontext.last_event = 0;
	gcontext.last_key_pressed[0] = 0;

	gcontext.last_ticks[0] = gcontext.last_ticks[1];
	gcontext.last_ticks[1] = SDL_GetTicks();


	SDL_memset(gcontext.scene_graph, 0, sizeof(gcontext.scene_graph));
}

static int GenerateStrId(const char* str)
{
	int Id = 0;
	for (int i = 0; i < SDL_strlen(str); ++i)
	{
		Id += str[i] + (i*10);
	}

	return Id;
}

void IUI_Text(const char* str)
{
	SDL_SetRenderDrawColor(gcontext.renderer, 255, 255, 255, 255);
	SDL_RenderDebugText(gcontext.renderer, gcursor.x, gcursor.y, str);

	gcursor.y += 8 + 2;
}

bool IUI_PushButton(const char* str)
{
	bool Res = false;

	int widget_id = GenerateStrId(str);

	IUIWidget* W = GetNewWidgetInSceneGraph(&gcontext, widget_id);

	size_t strw = SDL_utf8strlen(str) * 8;

	//TODO: Get the height from font
	int strh = gfont.h;
	
	//TODO: Get this values from the theme or button config
	int button_w = 100;
	int button_h = 20;

	W->x = gcursor.x;
	W->y = gcursor.y;
	W->w = button_w;
	W->h = button_h;

	SDL_FRect button_rect_outline = { W->x, W->y, W->w, W->h };
	SDL_SetRenderDrawColor(gcontext.renderer, 255, 255, 255, 255);
	SDL_RenderRect(gcontext.renderer, &button_rect_outline);
	
	SDL_FRect button_rect_in = { W->x+1, W->y+1, W->w-2, W->h -2};

	if (gcontext.hovered_id == widget_id)
	{
		if (gcontext.state == UIState_Pressed)
		{
			SDL_SetRenderDrawColor(gcontext.renderer, 80, 80, 80, 255);
		}
		else
		{
			SDL_SetRenderDrawColor(gcontext.renderer, 180, 180, 180, 255);
			if (gcontext.state == UIState_Clicked)
			{
				Res = true;
			}
		}
	}
	else
	{
		SDL_SetRenderDrawColor(gcontext.renderer, 110, 110, 110, 255);
	}
	SDL_RenderFillRect(gcontext.renderer, &button_rect_in);

	int fx = gcursor.x + ((button_w / 2) - (strw / 2));
	int fy = gcursor.y + ((button_h /2) - (strh/2));
	SDL_SetRenderDrawColor(gcontext.renderer, 0, 0, 0, 255);
	SDL_RenderDebugText(gcontext.renderer, fx, fy, str);

	gcursor.y += button_h + 2;

	return Res;
}

bool IUI_ToogleButton(const char* name, bool* bool_option)
{
	bool Res = false;

	int widget_id = GenerateStrId(name);

	IUIWidget* widget = GetNewWidgetInSceneGraph(&gcontext, widget_id);

	size_t strw = SDL_utf8strlen(name) * 8;

	//TODO: Get the height from font
	int strh = 8;

	//TODO: Get this values from the theme or button config
	int option_w = strw + 30;
	int option_h = 20;
	int fx = 10 + gcursor.x + ((option_w / 2) - (strw / 2));
	int fy = gcursor.y + ((option_h / 2) - (strh / 2));
	
	widget->x = gcursor.x;
	widget->y = gcursor.y;
	widget->w = option_w;
	widget->h = option_h;

	SDL_FRect Box = { gcursor.x, fy, 10, 10 };
	
	SDL_SetRenderDrawColor(gcontext.renderer, 255, 255, 255, 255);

	if (gcontext.hovered_id == widget_id)
	{
		if (gcontext.state == UIState_Hover)
		{
			SDL_Color h = gcontext.theme.hovered_text_color;
			SDL_SetRenderDrawColor(gcontext.renderer, h.r, h.g, h.b, h.a);
		}
		else if (gcontext.state == UIState_Clicked)
		{
			if (bool_option)
			{
				*bool_option = !*bool_option;
				Res = true;
			}
		}
	}

	SDL_RenderRect(gcontext.renderer, &Box);
	
	if (bool_option && *bool_option)
	{
		Box.x += 1;
		Box.y += 1;
		Box.w -= 2;
		Box.h -= 2;
		SDL_RenderFillRect(gcontext.renderer, &Box);
	}
	
	SDL_RenderDebugText(gcontext.renderer, fx, fy, name);

	gcursor.y += option_h + 2;

	return Res;
}

static void move_cursor_back()
{
	if (gcontext.text_cursor_pos > 0)
	{
		gcontext.text_cursor_pos--;
	}
}

//TODO: What should I return here true for.. a click on the text? a complete edit?
// how big is the text box should be configured on an extra param?
bool IUI_TextEdit(const char* name, char* text, Uint32 size)
{
	int widget_id = GenerateStrId(name);

	IUIWidget* widget = GetNewWidgetInSceneGraph(&gcontext, widget_id);

	size_t strw = SDL_utf8strlen(name) * 8;
	int strh = gfont.h;

	int box_w = 300;
	int option_w = strw + box_w;
	int option_h = 20;

	widget->x = gcursor.x;
	widget->y = gcursor.y;
	widget->w = option_w;
	widget->h = option_h;

	SDL_Color c = gcontext.theme.normal_text_color;
	SDL_FRect Box = { strw + 10, gcursor.y, box_w, option_h};

	if (gcontext.focus_id == widget_id)
	{
		c = gcontext.theme.hovered_text_color;
		size_t end = SDL_strlen(text);
		SDL_utf8strlcpy(text, gcontext.text_buffer, size);

		gcontext.text_cursor_blinking_timer -= get_elapsed_millis();

		int bar_x = Box.x + gcontext.text_cursor_pos * 8;
		if (gcontext.text_cursor_blinking_timer > BLINKING_TIME / 2.0f)
		{
			SDL_RenderLine(gcontext.renderer, bar_x, gcursor.y + 1, bar_x, gcursor.y + option_h -2);
		}

		if (gcontext.text_cursor_blinking_timer <= 0)
		{
			gcontext.text_cursor_blinking_timer += BLINKING_TIME;
		}
		
		//TODO: Maybe add a real event and maybe add params to events?
		if (gcontext.last_key_pressed[0])
		{
			gcontext.text_cursor_pos++;
			const char* cursor_ptr = find_insert_pos();
			int text_cursor = cursor_ptr - gcontext.text_buffer;
			int copied = SDL_strlcpy(cursor_ptr, gcontext.last_key_pressed, size - text_cursor - 1);
			SDL_strlcpy(cursor_ptr+copied, text+text_cursor, size - text_cursor - 1 - copied);
		}

		switch (gcontext.last_event)
		{
		case UITextEditEvent_Commit:
		{
			SDL_StopTextInput(SDL_GetRenderWindow(gcontext.renderer));
			gcontext.focus_id = 0;
		} break;

		case UITextEditEvent_Backspace:
		{
			if (gcontext.text_cursor_pos > 0)
			{
				const char* cursor_ptr = find_insert_pos();

				const char* to_copy_from = cursor_ptr;
				SDL_StepUTF8(&to_copy_from, 0);

				SDL_strlcpy(cursor_ptr, to_copy_from, size - (cursor_ptr - gcontext.text_buffer)-1);

				move_cursor_back();
			}
		} break;

		case UITextEditEvent_Delete:
		{
			if (gcontext.text_cursor_pos < end)
			{
				const char* cursor_ptr = find_insert_pos();
				SDL_StepUTF8(&cursor_ptr, 0);

				const char* to_copy_from = cursor_ptr;
				SDL_StepUTF8(&to_copy_from, 0);

				SDL_strlcpy(cursor_ptr, to_copy_from, size - (cursor_ptr - gcontext.text_buffer) - 1);
			}

		} break;

		case UITextEditEvent_MoveSelectionForwards:
		{
			if (gcontext.text_cursor_pos < end)
			{
				gcontext.text_cursor_pos++;
			}
		} break;

		case UITextEditEvent_MoveSelectionBackwards:
		{
			move_cursor_back();
		}break;
		}
	} 
	else if (gcontext.hovered_id == widget_id)
	{
		if (gcontext.state == UIState_Hover)
		{
			c = gcontext.theme.hovered_text_color;
		}
		else if (gcontext.state == UIState_Clicked)
		{
			gcontext.focus_id = widget_id;
			bool S = SDL_StartTextInput(SDL_GetRenderWindow(gcontext.renderer));
			gcontext.text_cursor_blinking_timer = BLINKING_TIME;
		}
	} 

	SDL_SetRenderDrawColor(gcontext.renderer, c.r, c.g, c.b, c.a);
	SDL_RenderDebugText(gcontext.renderer, gcursor.x, gcursor.y, name);

	SDL_RenderRect(gcontext.renderer, &Box);

	SDL_RenderDebugText(gcontext.renderer, gcursor.x + strw + 10, gcursor.y + 4, text);

	gcursor.y += option_h + 2;

	return false;
}
