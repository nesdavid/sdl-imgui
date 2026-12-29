
#include <SDL3/SDL_render.h>
#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_log.h>
#include "SDL_imgui.h"

//TODO: Change this to a SDL_Point
typedef struct
{
	int x;
	int y;
} IUICursor;

typedef struct
{
	float h;
} IUIFontSpec;

typedef enum IUIState
{
	IUIState_Default,

	IUIState_Hover,
	IUIState_Pressed,

	//Not sure about this as state cause it's only one frame. 
	IUIState_Clicked,
} IUIState;

// Some events will be processed in one frame and then gone. There's no need for an event queue right now.
// TODO: There's no difference yet between escape and commit
typedef enum IUITextEditEvent
{
	IUITextEditEvent_None,

	IUITextEditEvent_Backspace,
	IUITextEditEvent_Delete,
	IUITextEditEvent_Escape,
	IUITextEditEvent_Commit,
	IUITextEditEvent_MoveSelectionForwards,
	IUITextEditEvent_MoveSelectionBackwards,

} IUITextEditEvent;

typedef enum IUIRenderCommandType
{
	IUIRenderCommandType_None,
	IUIRenderCommandType_Text,
	IUIRenderCommandType_Line,
	IUIRenderCommandType_RectOutline,
	IUIRenderCommandType_Rect,
} IUIRenderCommandType;

typedef struct
{
	int x;
	int y;
	char* str;
} IUIRenderCommand_Text;

typedef struct
{
	int x1;
	int y1;
	int x2;
	int y2;
} IUIRenderCommand_Line;

typedef struct
{
	SDL_FRect rect;
} IUIRenderCommand_Rect;

typedef struct
{
	IUIRenderCommandType type;
	float z;
	SDL_Color color;
	union
	{
		IUIRenderCommand_Text text;
		IUIRenderCommand_Line line;
		IUIRenderCommand_Rect rect;
	};
} IUIRenderCommand;

typedef struct
{
	int id;

	float x;
	float y;
	float w;
	float h;

	//bigger is front
	int z;

	bool is_container;
	//containers list
	struct IUIWidget* parent;

	IUICursor cursor;
} IUIWidget;

//To keep some state changes like window position and size
//TODO: What is a good strategy for removing states out of this list?
typedef struct
{
	int id;

	float x;
	float y;
	float w;
	float h;
} IUIWidget_State;

#define RC_MAX 256

#define WIDGET_STATE_MAX 64

#define SG_MAX 128
#define BUFFER_MAX 64
#define BLINKING_TIME 1

#define Z_IN_LAYER_INC 0.5

typedef struct
{
	int hovered_id;
	int focus_id;
	//For movable objects
	int grabbed_id;

	IUIState state;
	IUIWidget scene_graph[SG_MAX];
	IUIWidget_State states[WIDGET_STATE_MAX];

	char text_buffer[BUFFER_MAX];
	int text_cursor_pos;
	float text_cursor_blinking_timer;

	IUIRenderCommand render_commands[RC_MAX];
	int rcnext;

	//At least it should hold a couple of them
	IUITextEditEvent last_event;
	char last_key_pressed[8];

	SDL_Point mouse_move_vector;
	SDL_Point last_mouse_pos;
	
	Uint32 frame_count;
	int last_ticks[2];
	SDL_Renderer* renderer;
	IUIWidget screen;
	IUIWidget* current_container;
	IUITheme theme;
} IUIContext;

static IUIWidget* GetNewWidgetInSceneGraph(IUIContext* context, int wid)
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

static IUIContext gcontext = { 0 };

static IUIWidget_State* get_widget_state_for_id(int id)
{
	int ix = id % WIDGET_STATE_MAX;

	IUIWidget_State* ws = 0;

	//already occupied with different id
	int first_ix = ix;
	for (ix; ix < WIDGET_STATE_MAX; ++ix)
	{
		ws = gcontext.states + ix;
		if (ws->id == 0)
		{
			ws->id = id;
		}

		if (ws->id == id)
		{
			return ws;
		}
	}

	for (ix = 0; ix < first_ix; ++ix)
	{
		ws = gcontext.states + ix;
		if (ws->id == 0)
		{
			ws->id = id;
		}

		if (ws->id == id)
		{
			return ws;
		}
	}

	return 0;
}

static IUIFontSpec gfont = {8};

static float get_elapsed_millis()
{
	return (gcontext.last_ticks[1] - gcontext.last_ticks[0]) / 1000.0f;
}

static const char* find_insert_pos()
{
	const char* insert_pos = gcontext.text_buffer;
	for (int i = 0; i < gcontext.text_cursor_pos - 1; ++i)
	{
		SDL_StepUTF8(&insert_pos, 0);
	}

	return insert_pos;
}

static void theme_switch_to_color(SDL_Color* c)
{
	SDL_SetRenderDrawColor(gcontext.renderer, c->r, c->g, c->b, c->a);
}

static void switch_to_text_color()
{
	SDL_Color c = gcontext.theme.text_color;
	SDL_SetRenderDrawColor(gcontext.renderer, c.r, c.g, c.b, c.a);
}

static void switch_to_outline_color()
{
	SDL_Color c = gcontext.theme.outline_color;
	SDL_SetRenderDrawColor(gcontext.renderer, c.r, c.g, c.b, c.a);
}

static void switch_to_hover_color()
{
	SDL_Color c = gcontext.theme.hover_color;
	SDL_SetRenderDrawColor(gcontext.renderer, c.r, c.g, c.b, c.a);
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
			gcontext.last_event = IUITextEditEvent_Commit;
		}
		else if (ev->key.key == SDLK_BACKSPACE)
		{
			gcontext.last_event = IUITextEditEvent_Backspace;
		}
		else if (ev->key.key == SDLK_DELETE)
		{
			gcontext.last_event = IUITextEditEvent_Delete;
		}
		else if (ev->key.key == SDLK_RIGHT)
		{
			gcontext.last_event = IUITextEditEvent_MoveSelectionForwards;
		}
		else if (ev->key.key == SDLK_LEFT)
		{
			gcontext.last_event = IUITextEditEvent_MoveSelectionBackwards;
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
	
	gcontext.current_container = &gcontext.screen;

	SDL_Color n = { 121, 128, 129, 255 };
	gcontext.theme.text_color = n;

	SDL_Color o = { 147, 161, 161, 255 };
	gcontext.theme.outline_color = o;

	SDL_Color h = { 16, 63, 60, 255 };
	gcontext.theme.hover_color = h;

	SDL_Color b = { 0, 17, 21, 255 };
	gcontext.theme.background_color = b;

	SDL_Color bb = { 3, 21, 26, 255 };
	gcontext.theme.button_background_color = b;

	SDL_Color f = { 203, 75, 22, 255 };
	gcontext.theme.focus_color = f;

	gcontext.last_ticks[0] = SDL_GetTicks();
	gcontext.last_ticks[1] = SDL_GetTicks();

	SDL_AddEventWatch(event_callback, 0);

	return true;
}

void IUI_PreTick()
{
}

typedef struct {
	IUIWidget* w;
	int z;
} widz_pair;

int SDLCALL widz_compare_func(const void* a, const void* b)
{
	widz_pair* wa = (widz_pair*)a;
	widz_pair* wb = (widz_pair*)b;

	if (wa->z > wb->z)
	{
		return -1;
	}
	else if (wa->z < wb->z)
	{
		return 1;
	}

	return 0;
}

int SDLCALL render_command_compare_func(const void* a, const void* b)
{
	IUIRenderCommand* rca = (IUIRenderCommand*)a;
	IUIRenderCommand* rcb = (IUIRenderCommand*)b;

	if (rca->z < rcb->z)
	{
		return -1;
	}
	else if (rca->z > rcb->z)
	{
		return 1;
	}
	return 0;
}

void IUI_PostTick()
{
	float mx, my;
	SDL_MouseButtonFlags button_flags = SDL_GetMouseState(&mx, &my);
	
	gcontext.mouse_move_vector.x = mx - gcontext.last_mouse_pos.x;
	gcontext.mouse_move_vector.y = my - gcontext.last_mouse_pos.y;

	gcontext.last_mouse_pos.x = mx;
	gcontext.last_mouse_pos.y = my;

	int possible_hover_id = 0;
	int zlayer = 0;

	int widget_count = 0;

	for (int i = 0; i < SG_MAX; ++i)
	{
		IUIWidget* W = gcontext.scene_graph + i;
		if (W->id != 0)
		{
			++widget_count;
		}
	}

	widz_pair* sorted_widgets = (widz_pair*)SDL_malloc(sizeof(widz_pair) * widget_count);
	widget_count = 0;
	
	for (int i = 0; i < SG_MAX; ++i)
	{
		IUIWidget* W = gcontext.scene_graph + i;
		if (W->id != 0)
		{
			sorted_widgets[widget_count].w = W;
			sorted_widgets[widget_count].z = W->z;
			++widget_count;
		}
	}

	SDL_qsort(sorted_widgets, widget_count, sizeof(widz_pair), widz_compare_func);
	//Now that they are sorted, the first one that can be in focus is the right one
	for (int i = 0; i < widget_count; ++i)
	{
		widz_pair* pair = sorted_widgets + i;
		IUIWidget* w = pair->w;
		SDL_Point mp = { (int)mx, (int)my };
		SDL_Rect col_rect = { w->x, w->y, w->w, w->h };
		if (SDL_PointInRect(&mp, &col_rect))
		{
			if (zlayer <= w->z)
			{
				possible_hover_id = w->id;
				zlayer = w->z;
				break;
			}
		}
	}

	SDL_free(sorted_widgets);

	if (possible_hover_id)
	{
		SDL_Log("Hovering in %d", possible_hover_id);
		if (gcontext.state == IUIState_Hover && (button_flags & SDL_BUTTON_LMASK))
		{
			//SDL_Log("%d Pressed", possible_hover_id);
			gcontext.state = IUIState_Pressed;
		}
		else if (button_flags == 0)
		{
			if (gcontext.state == IUIState_Pressed)
			{
				//SDL_Log("%d Clicked", possible_hover_id);
				gcontext.state = IUIState_Clicked;
			}
			else
			{
				//SDL_Log("%d Hover", possible_hover_id);
				gcontext.state = IUIState_Hover;
			}
		}
	}
	else
	{
		gcontext.state = IUIState_Default;
		if (button_flags & SDL_BUTTON_LMASK)
		{
			gcontext.focus_id = 0;
		}
	}

	gcontext.hovered_id = possible_hover_id;
	gcontext.last_event = 0;
	gcontext.last_key_pressed[0] = 0;

	//Render
	{
		SDL_qsort(gcontext.render_commands, gcontext.rcnext, sizeof(IUIRenderCommand), render_command_compare_func);

		for (int i = 0; i < gcontext.rcnext; ++i)
		{
			IUIRenderCommand* rc = gcontext.render_commands + i;
			theme_switch_to_color(&rc->color);
			switch (rc->type)
			{
			case IUIRenderCommandType_Line:
				SDL_RenderLine(gcontext.renderer, rc->line.x1, rc->line.y1, rc->line.x2, rc->line.y2);
				break;
			case IUIRenderCommandType_Rect:
				SDL_RenderFillRect(gcontext.renderer, &rc->rect.rect);
				break;
			case IUIRenderCommandType_RectOutline:
				SDL_RenderRect(gcontext.renderer, &rc->rect);
				break;
			case IUIRenderCommandType_Text:
				SDL_RenderDebugText(gcontext.renderer, rc->text.x, rc->text.y, rc->text.str);
				SDL_free(rc->text.str);
				break;
			}
		}
	}

	gcontext.rcnext = 0;

	gcontext.last_ticks[0] = gcontext.last_ticks[1];
	gcontext.last_ticks[1] = SDL_GetTicks();

	SDL_memset(&gcontext.screen.cursor, 0, sizeof(gcontext.screen.cursor));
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

static void position_widget(IUIWidget* w)
{
	w->x = gcontext.current_container->cursor.x;
	w->y = gcontext.current_container->cursor.y;
	w->z = gcontext.current_container->z + 1;

	//It should always have one
	if (gcontext.current_container)
	{
		w->x += gcontext.current_container->x;
		w->y += gcontext.current_container->y;
		w->parent = gcontext.current_container;
	}
	else
	{
		SDL_Log("Error! No container");
	}
}

static void add_render_command(IUIRenderCommand rc)
{
	IUIRenderCommand copy = rc;
	if (copy.type == IUIRenderCommandType_Text)
	{
		copy.text.str = SDL_strdup(rc.text.str);
	}
	gcontext.render_commands[gcontext.rcnext++] = copy;
}

IUITheme IUI_SetTheme(IUITheme theme)
{
	IUITheme old = gcontext.theme;
	gcontext.theme = theme;
	return old;
}

IUITheme IUI_GetCurrentTheme()
{
	return gcontext.theme;
}

#define USE_RENDER_LIST 1

void IUI_Text(const char* str)
{
	//TODO: This has to be a widget
	SDL_Color c = gcontext.theme.text_color;

#if USE_RENDER_LIST == 0
	SDL_SetRenderDrawColor(gcontext.renderer, c.r, c.g, c.b, c.a);
	SDL_RenderDebugText(gcontext.renderer, gcontext.current_container->cursor.x, gcontext.current_container->cursor.y, str);
#else
	IUIRenderCommand_Text rct = { .x = gcontext.current_container->cursor.x,
		.y = gcontext.current_container->cursor.y,
		.str = str
	};

	IUIRenderCommand rc = { .type = IUIRenderCommandType_Text,
		.z = gcontext.current_container->z,
		.color = c,
		.text = rct };

	add_render_command(rc);
#endif
	gcontext.current_container->cursor.y += 8 + 2;
}

bool IUI_PushButton(const char* str)
{
	bool Res = false;

	int widget_id = GenerateStrId(str);

	IUIWidget* w = GetNewWidgetInSceneGraph(&gcontext, widget_id);

	position_widget(w);

	size_t strw = SDL_utf8strlen(str) * 8;

	int strh = gfont.h;
	
	//TODO: Get this values from the theme or button config or content
	int button_w = 100;
	int button_h = 20;

	w->w = button_w;
	w->h = button_h;

	SDL_FRect button_rect_outline = { w->x, w->y, w->w, w->h };
	SDL_FRect button_rect_in = { w->x+1, w->y+1, w->w-2, w->h -2};

	SDL_Color text_color = gcontext.theme.text_color;
	SDL_Color box_color = gcontext.theme.text_color;

	if (gcontext.hovered_id == widget_id)
	{
		if (gcontext.state == IUIState_Pressed)
		{
			box_color = gcontext.theme.focus_color;
			text_color = gcontext.theme.focus_color;
		}
		else
		{
			text_color = gcontext.theme.hover_color;
			box_color = gcontext.theme.outline_color;

			if (gcontext.state == IUIState_Clicked)
			{
				SDL_Log("Button clicked [%d]", widget_id);
				Res = true;
			}
		}
	}

#if USE_RENDER_LIST == 0
	thceme_switch_to_color(&box_color);
	SDL_RenderRect(gcontext.renderer, &button_rect_outline);
#else
	IUIRenderCommand_Rect rcr = { button_rect_outline };
	IUIRenderCommand rc = { .type = IUIRenderCommandType_RectOutline, 
		.z = gcontext.current_container->z,
		.color = box_color,
		.rect = rcr };
	add_render_command(rc);
#endif

#if USE_RENDER_LIST == 0
	theme_switch_to_color(&gcontext.theme.button_background_color);
	SDL_RenderFillRect(gcontext.renderer, &button_rect_in);
#else
	IUIRenderCommand_Rect rcr2 = { button_rect_in };
	IUIRenderCommand rc2 = { .type = IUIRenderCommandType_Rect,
		.z = gcontext.current_container->z,
		.color = gcontext.theme.button_background_color,
		.rect = rcr2 };
	add_render_command(rc2);
#endif

	int fx = w->x + ((button_w / 2) - (strw / 2));
	int fy = w->y + ((button_h /2) - (strh/2));

#if USE_RENDER_LIST == 0
	theme_switch_to_color(&text_color);
	SDL_RenderDebugText(gcontext.renderer, fx, fy, str);
#else
	IUIRenderCommand_Text rct = { 
		.x = fx,
		.y = fy,
		.str = str
	};
	IUIRenderCommand rc3 = { .type = IUIRenderCommandType_Text,
		.z = gcontext.current_container->z + Z_IN_LAYER_INC,
		.color = text_color,
		.text = rct };
	add_render_command(rc3);
#endif

	gcontext.current_container->cursor.y += button_h + 2;

	return Res;
}

bool IUI_ToogleButton(const char* name, bool* bool_option)
{
	bool Res = false;

	int widget_id = GenerateStrId(name);

	IUIWidget* widget = GetNewWidgetInSceneGraph(&gcontext, widget_id);
	position_widget(widget);

	size_t strw = SDL_utf8strlen(name) * 8;

	int strh = gfont.h;

	//TODO: Get this values from the theme or button config
	int option_w = strw + 30;
	int option_h = 20;
	int fx = 10 + widget->x + ((option_w / 2) - (strw / 2));
	int fy = widget->y + ((option_h / 2) - (strh / 2));
	
	widget->w = option_w;
	widget->h = option_h;

	SDL_FRect box = { widget->x, fy, 10, 10 };

	SDL_Color box_color = gcontext.theme.text_color;
	SDL_Color text_color = gcontext.theme.text_color;
	
	if (gcontext.hovered_id == widget_id)
	{
		if (gcontext.state == IUIState_Hover)
		{
			box_color = text_color = gcontext.theme.hover_color;
		}
		else if (gcontext.state == IUIState_Clicked)
		{
			box_color = gcontext.theme.focus_color;
			if (bool_option)
			{
				*bool_option = !*bool_option;
				Res = true;
			}
		}
	}
	else
	{
		box_color = text_color = gcontext.theme.text_color;
	}

#if USE_RENDER_LIST == 0
	theme_switch_to_color(&box_color);
	SDL_RenderRect(gcontext.renderer, &box);
#else
	IUIRenderCommand_Rect rco = { box };
	IUIRenderCommand rc = { .type = IUIRenderCommandType_RectOutline, 
		.z = gcontext.current_container->z,
		.color = box_color,
		.rect = rco
	};
	add_render_command(rc);
#endif
	if (bool_option && *bool_option)
	{
		box.x += 1;
		box.y += 1;
		box.w -= 2;
		box.h -= 2;
		
#if USE_RENDER_LIST == 0
		SDL_RenderFillRect(gcontext.renderer, &box);
#else
		IUIRenderCommand_Rect rcfr = { box };
		IUIRenderCommand rc = { .type = IUIRenderCommandType_RectOutline,
			.z = gcontext.current_container->z,
			.color = box_color,
			.rect = rcfr 
		};

		add_render_command(rc);
#endif
	}
	
#if USE_RENDER_LIST == 0
	theme_switch_to_color(&text_color);
	SDL_RenderDebugText(gcontext.renderer, fx, fy, name);
#else
	IUIRenderCommand_Text rct = {
		.x = fx,
		.y = fy,
		.str = name
	};
	IUIRenderCommand rc2 = { .type = IUIRenderCommandType_Text, 
		.z = gcontext.current_container->z,
		.color = text_color,
		.text = rct 
	};
	add_render_command(rc2);
#endif
	gcontext.current_container->cursor.y += option_h + 2;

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
	position_widget(widget);

	size_t strw = SDL_utf8strlen(name) * 8;
	int strh = gfont.h;

	int box_w = 300;
	int option_w = strw + box_w;
	int option_h = 20;

	widget->w = option_w;
	widget->h = option_h;

	SDL_FRect box = { strw + 10, widget->y, box_w, option_h};
	SDL_Color box_color = gcontext.theme.text_color;
	SDL_Color text_color = gcontext.theme.text_color;

	if (gcontext.focus_id == widget_id)
	{
		box_color = gcontext.theme.focus_color;
		size_t end = SDL_strlen(text);
		SDL_utf8strlcpy(text, gcontext.text_buffer, size);

		gcontext.text_cursor_blinking_timer -= get_elapsed_millis();

		int bar_x = box.x + gcontext.text_cursor_pos * 8;
		if (gcontext.text_cursor_blinking_timer > BLINKING_TIME / 2.0f)
		{
#if USE_RENDER_LIST == 0
			switch_to_text_color();
			SDL_RenderLine(gcontext.renderer, bar_x, widget->y + 1, bar_x, widget->y + option_h -2);
#else
			IUIRenderCommand_Line rcl = { .x1 = bar_x, 
				.y1 = widget->y + 1,
				.x2 = bar_x,
				.y2 = widget->y + option_h - 2
			};
			IUIRenderCommand rc = { .type = IUIRenderCommandType_Line, 
				.z = gcontext.current_container->z,
				.color = gcontext.theme.text_color,
				.line = rcl };
			add_render_command(rc);
#endif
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
		case IUITextEditEvent_Commit:
		{
			SDL_StopTextInput(SDL_GetRenderWindow(gcontext.renderer));
			gcontext.focus_id = 0;
		} break;

		case IUITextEditEvent_Backspace:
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

		case IUITextEditEvent_Delete:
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

		case IUITextEditEvent_MoveSelectionForwards:
		{
			if (gcontext.text_cursor_pos < end)
			{
				gcontext.text_cursor_pos++;
			}
		} break;

		case IUITextEditEvent_MoveSelectionBackwards:
		{
			move_cursor_back();
		}break;
		}
	} 
	else if (gcontext.hovered_id == widget_id)
	{
		if (gcontext.state == IUIState_Hover)
		{
			text_color = box_color = gcontext.theme.hover_color;
		}
		else if (gcontext.state == IUIState_Clicked)
		{
			gcontext.focus_id = widget_id;
			bool S = SDL_StartTextInput(SDL_GetRenderWindow(gcontext.renderer));
			gcontext.text_cursor_blinking_timer = BLINKING_TIME;
			text_color = gcontext.theme.text_color;
			box_color = gcontext.theme.focus_color;
		}
	} 

#if USE_RENDER_LIST == 0
	theme_switch_to_color(&text_color);
	SDL_RenderDebugText(gcontext.renderer, widget->x, widget->y, name);

	theme_switch_to_color(&box_color);
	SDL_RenderRect(gcontext.renderer, &Box);

	theme_switch_to_color(&text_color);
	SDL_RenderDebugText(gcontext.renderer, widget->x + strw + 10, widget->y + 4, text);
#else
	IUIRenderCommand_Text rct = { .x = widget->x, .y = widget->y,
		.str = name
	};
	IUIRenderCommand rc = { .type = IUIRenderCommandType_Text,
		.z = gcontext.current_container->z,
		.color = text_color,
		.text = rct };
	add_render_command(rc);

	IUIRenderCommand_Rect rcr = { box };
	rc.type = IUIRenderCommandType_RectOutline;
	rc.color = box_color;
	rc.rect = rcr;
	add_render_command(rc);

	rct.x = widget->x + strw + 10;
	rct.y = widget->y + 4;
	rct.str = text;
	rc.text = rct;
	rc.type = IUIRenderCommandType_Text;
	rc.color = text_color,
	rc.z += Z_IN_LAYER_INC;
	add_render_command(rc);
#endif

	gcontext.current_container->cursor.y += option_h + 2;

	return false;
}

void IUI_BeginWindow(const char* title)
{
	int widget_id = GenerateStrId(title);

	IUIWidget_State* ws = get_widget_state_for_id(widget_id);

	IUIWidget* w = GetNewWidgetInSceneGraph(&gcontext, widget_id);
	position_widget(w);
	w->z++;
	w->is_container = true;
	w->parent = gcontext.current_container;
	w->h = 200;
	w->w = 300;

	if (ws->w == 0)
	{
		//it's the first time it was accessed.
		//TODO: Is there a best way to handle the first access? maybe a time or frame?
		ws->x = w->x;
		ws->y = w->y;
		ws->w = w->w;
		ws->h = w->h;
	}
	else
	{
		w->x = ws->x;
		w->y = ws->y;
		w->w = ws->w;
		w->h = ws->h;
	}

	gcontext.current_container = w;

	SDL_FRect window_rect;
	window_rect.x = w->x;
	window_rect.y = w->y;
	window_rect.w = w->w;
	window_rect.h = w->h;

#if USE_RENDER_LIST == 0
	SDL_Color c = gcontext.theme.background_color;
	SDL_SetRenderDrawColor(gcontext.renderer, c.r, c.g, c.b, c.a);
	SDL_RenderFillRect(gcontext.renderer, &window_rect);
	c = gcontext.theme.outline_color;
	SDL_SetRenderDrawColor(gcontext.renderer, c.r, c.g, c.b, c.a);
	SDL_RenderRect(gcontext.renderer, &window_rect);
	c = gcontext.theme.text_color;
	SDL_SetRenderDrawColor(gcontext.renderer, c.r, c.g, c.b, c.a);

	SDL_RenderDebugText(gcontext.renderer, w->x + 2, w->y + 2, title);

#else


	IUIRenderCommand_Rect rcr = { window_rect };
	IUIRenderCommand rc = { .type = IUIRenderCommandType_RectOutline,
		.z = gcontext.current_container->z,
		.color = gcontext.theme.background_color,
		.rect = rcr };
	add_render_command(rc);

	window_rect.x += 1;
	window_rect.y += 1;
	window_rect.h -= 2;
	window_rect.w -= 2;

	rcr.rect = window_rect;
	rc.color = gcontext.theme.outline_color;
	rc.type = IUIRenderCommandType_Rect;
	rc.rect = rcr;
	add_render_command(rc);

	IUIRenderCommand_Text rct = { .x = w->x + 2,
		.y = w->y + 2,
		.str = title };
	rc.type = IUIRenderCommandType_Text;
	rc.color = gcontext.theme.text_color;
	rc.text = rct;
	add_render_command(rc);
#endif
	gcontext.current_container->cursor.y += 14;
	gcontext.current_container->cursor.x += 2;

	float mx, my;
	SDL_MouseButtonFlags mouse_flags = SDL_GetMouseState(&mx, &my);

	if (gcontext.state == IUIState_Pressed)
	{
		SDL_Point mp = { mx, my };
		SDL_Rect title_rect = { w->x, w->y, window_rect.w, 18 };
		if (SDL_PointInRect(&mp, &title_rect))
		{
			gcontext.grabbed_id = widget_id;
		}
	}

	if (gcontext.grabbed_id == widget_id)
	{
		if (mouse_flags & SDL_BUTTON_LMASK)
		{
			ws->x += gcontext.mouse_move_vector.x;
			ws->y += gcontext.mouse_move_vector.y;
		}
		else
		{
			gcontext.grabbed_id = 0;
		}
	}
}

void IUI_EndWindow()
{
	if (gcontext.current_container)
	{
		gcontext.current_container = gcontext.current_container->parent;
	}
}

bool IUI_Select(const char* title, int* option_selected, const char** options, int options_count)
{
	int widget_id = GenerateStrId(title);
	IUIWidget* w = GetNewWidgetInSceneGraph(&gcontext, widget_id);
	position_widget(w);
	w->w = 200;
	w->h = 20;

	size_t strw = SDL_utf8strlen(title) * 8;

#if USE_RENDER_LIST == 0
	switch_to_text_color();
	SDL_RenderDebugText(gcontext.renderer, w->x, w->y, title);
#else
	IUIRenderCommand_Text rct = { .x = w->x,
		.y = w->y,
		.str = title
	};
	IUIRenderCommand rc = {.type = IUIRenderCommandType_Text, 
		.z = gcontext.current_container->z,
		.color = gcontext.theme.text_color,
		.text = rct
	};
	add_render_command(rc);
#endif
	if (option_selected == 0)
	{
		return false;
	}

	float Ret = false;
	gcontext.current_container->cursor.x += strw;
	
	gcontext.current_container->z++;
	if (gcontext.focus_id == widget_id)
	{
		IUICursor old_cursor = gcontext.current_container->cursor;
		for (int i = 0; i < options_count; ++i)
		{
			//TODO: create its own container
			if (IUI_PushButton(options[i]))
			{
				*option_selected = i;
				gcontext.focus_id = 0;
				Ret = true;
				break;
			}

			if (i == 0)
			{
				old_cursor = gcontext.current_container->cursor;
			}
		}

		gcontext.current_container->cursor = old_cursor;
	}
	else
	{
		if (IUI_PushButton(options[*option_selected]))
		{
			gcontext.focus_id = widget_id;
		}
	}
	gcontext.current_container->z--;

	gcontext.current_container->cursor.x -= strw;

	return Ret;
}

bool IUI_Slider(const char* title, float* value)
{
	int widget_id = GenerateStrId(title);
	IUIWidget* w = GetNewWidgetInSceneGraph(&gcontext, widget_id);
	position_widget(w);

	int strw = SDL_utf8strlen(title) * 8;
	float width = 200;
	w->w = width + strw;
	w->h = 20;
	w->y += 10;

	float start = w->x + strw + 20;
	float end = start + width;

#if USE_RENDER_LIST == 0
	switch_to_text_color();
	SDL_RenderDebugText(gcontext.renderer, w->x, w->y, title);
	SDL_RenderLine(gcontext.renderer, start, w->y+4, end, w->y + 4);
#else
	IUIRenderCommand_Text rct = { .x = w->x,
		.y = w->y,
		.str = title,
	};
	IUIRenderCommand rc = { .type = IUIRenderCommandType_Text,
		.z = gcontext.current_container->z,
		.color = gcontext.theme.text_color,
		.text = rct };
	add_render_command(rc);

	IUIRenderCommand_Line rcl = {
		.x1 = start,
		.y1 = w->y + 4,
		.x2 = end,
		.y2 = w->y + 4,
	};

	rc.type = IUIRenderCommandType_Line;
	rc.line = rcl;
	add_render_command(rc);

#endif

	if (value == 0)
	{
		return false;
	}

	bool Ret = false;

	*value = SDL_clamp(*value, 0.0f, 1.0f);
	float handle_center = *value * width;
	int handle_start = start + handle_center;
	SDL_FRect handle = {handle_start, w->y-6, 8, 20};

	SDL_Color handle_color = gcontext.theme.text_color;

	if (gcontext.grabbed_id == widget_id)
	{
		int movex = gcontext.mouse_move_vector.x;
		handle_color = gcontext.theme.focus_color;
		handle.x = SDL_clamp(handle.x + movex, start, end);
		*value = (handle.x - start) / width;

		SDL_MouseButtonFlags mf = SDL_GetMouseState(0, 0);
		if ((mf & SDL_BUTTON_LMASK) == 0)
		{
			gcontext.grabbed_id = 0;
			Ret = true;
		}
	}
	else if (gcontext.hovered_id == widget_id)
	{
		SDL_FPoint mp;
		mp.x = gcontext.last_mouse_pos.x;
		mp.y = gcontext.last_mouse_pos.y;

		if (SDL_PointInRectFloat(&mp, &handle))
		{
			handle_color = gcontext.theme.hover_color;
			if (gcontext.state == IUIState_Pressed)
			{
				SDL_Log("Handle grabbed");
				gcontext.grabbed_id = widget_id;
			}
		}
		else if (gcontext.state == IUIState_Pressed)
		{
			if (mp.x > start && mp.x < end && mp.y > w->y && mp.y < w->y + w->h)
			{
				SDL_Log("Pressed on slider bar");
				*value = (mp.x - start) / width;
				Ret = true;
			}
		}
	}
	
#if USE_RENDER_LIST == 0
	theme_switch_to_color(&handle_color);
	SDL_RenderFillRect(gcontext.renderer, &handle);
#else
	IUIRenderCommand_Rect rcr = { handle };
	rc.type = IUIRenderCommandType_Rect;
	rc.rect = rcr;
	rc.color = handle_color;
	rc.z = gcontext.current_container->z + Z_IN_LAYER_INC;
	add_render_command(rc);
#endif
	gcontext.current_container->cursor.y += 22;

	return Ret;
}

void IUI_ProgressBar(const char* title, float value)
{
	int widget_id = GenerateStrId(title);
	IUIWidget* w = GetNewWidgetInSceneGraph(&gcontext, widget_id);
	position_widget(w);
	w->y += 8;

	int strw = SDL_utf8strlen(title) * 8;
	w->w = strw + 200;
	w->h = 20;

#if USE_RENDER_LIST == 0
	switch_to_text_color();
	SDL_RenderDebugText(gcontext.renderer, w->x, w->y, title);
#else
	IUIRenderCommand_Text rct = { .x = w->x,
		.y = w->y,
		.str = title
	};
	IUIRenderCommand rc = { .type = IUIRenderCommandType_Text, .z = gcontext.current_container->z, 
		.color = gcontext.theme.text_color,
		.text = rct };
	add_render_command(rc);
#endif
	float start = w->x + strw + 20;
	SDL_FRect outline_rect = { start, w->y, 200, 20 };

#if USE_RENDER_LIST == 0
	SDL_RenderRect(gcontext.renderer, &outline_rect);
#else
	IUIRenderCommand_Rect rcr = {outline_rect};

	rc.type = IUIRenderCommandType_RectOutline;
	rc.rect = rcr;
	rc.color = gcontext.theme.text_color;
	rc.z = gcontext.current_container->z;
	add_render_command(rc);
#endif

	value = SDL_clamp(value, 0, 1);

	float prog_start = start + 2;

	SDL_FRect prog_rect = { prog_start, w->y + 2, value * (200 - 4), 16 };
#if USE_RENDER_LIST == 0
	switch_to_hover_color();
	SDL_RenderFillRect(gcontext.renderer, &prog_rect);
#else
	IUIRenderCommand_Rect rcfr = { .rect = prog_rect};
	rc.type = IUIRenderCommandType_Rect;
	rc.rect = rcfr;
	rc.color = gcontext.theme.hover_color;
	rc.z = gcontext.current_container->z + Z_IN_LAYER_INC;
	add_render_command(rc);
#endif

}