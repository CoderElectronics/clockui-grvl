#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <map>
#include <memory>
#include <string>

#include <SDL2/SDL.h>

#include <grvl/JSEngine.h>
#include <grvl/Manager.h>
#include <grvl/component/Label.h>
#include <grvl/platform/LinuxDesktopApp.h>

#include "airplay.h"
#include "analog_hands.h"
#include "config.h"
#include "network.h"
#include "platform.h"
#include "round_widgets.h"
#include "snoopy_background.h"
#include "snoopy_sprite.h"
#include "sound.h"
#include "wall_clock.h"

namespace fs = std::filesystem;

static constexpr int WINDOW_SIZE = 720;
static constexpr Uint32 FRAME_MS = 16;
// The pace while a Snoopy clip plays or its background fades, 24 frames a second for the 12 of the clip
static constexpr Uint32 CLIP_FRAME_MS = 41;
// How often callbacks.js gets to update the clock, the music player and so on
static constexpr Uint32 CLOCK_TICK_MS = 100;

// grvl's SDL backend turns the mouse, key and text events into UI input by itself. It does
// not scroll on the wheel or on keys, so those are collected here and handed to FrameTick()
// in callbacks.js, which knows what is scrolling.
static std::atomic<int> scroll_px;

static int collect_scroll(void *, SDL_Event *event)
{
	constexpr int step = 48;
	constexpr int page = 360;
	constexpr int end = 100000;

	if (event->type == SDL_MOUSEWHEEL) {
		// Wheel up moves the content down, so the view goes towards the start
		scroll_px += -std::lround(event->wheel.preciseY * step);
	} else if (event->type == SDL_KEYDOWN) {
		switch (event->key.keysym.sym) {
		case SDLK_UP:       scroll_px += -step; break;
		case SDLK_DOWN:     scroll_px += step; break;
		case SDLK_PAGEUP:   scroll_px += -page; break;
		case SDLK_PAGEDOWN: scroll_px += page; break;
		case SDLK_HOME:     scroll_px += -end; break;
		case SDLK_END:      scroll_px += end; break;
		case SDLK_ESCAPE:   // there is no window to close on a bare framebuffer
			SDL_Event quit {};
			quit.type = SDL_QUIT;
			SDL_PushEvent(&quit);
			break;
		}
	}
	return 0;
}

// SDL 2.32's evdev code reports touchscreen events without a window (a FIXME in SDL_evdev.c),
// so on KMSDRM SDL never turns a touch into a mouse press and grvl, which reads the mouse
// state, sees nothing. The finger events are used as the pointer here instead. A real mouse
// takes over again as soon as it moves or clicks.
struct Pointer {
	bool use_touch = false;
	bool down = false;
	SDL_FingerID finger = 0;
	int x = 0;
	int y = 0;
};
static Pointer pointer;

static void pointer_event(const SDL_Event &e)
{
	switch (e.type) {
	case SDL_FINGERDOWN:
		if (!pointer.down) {
			pointer.finger = e.tfinger.fingerId;
			pointer.down = true;
		}
		[[fallthrough]];
	case SDL_FINGERMOTION:
	case SDL_FINGERUP:
		if (e.tfinger.fingerId == pointer.finger) {
			pointer.use_touch = true;
			pointer.x = std::clamp(static_cast<int>(e.tfinger.x * WINDOW_SIZE), 0, WINDOW_SIZE - 1);
			pointer.y = std::clamp(static_cast<int>(e.tfinger.y * WINDOW_SIZE), 0, WINDOW_SIZE - 1);
			if (e.type == SDL_FINGERUP) {
				pointer.down = false;
			}
		}
		break;
	case SDL_MOUSEMOTION:
	case SDL_MOUSEBUTTONDOWN:
		if (e.motion.which != SDL_TOUCH_MOUSEID) {
			pointer.use_touch = false;
		}
		break;
	}
}

// The pointer as the UI sees it: the finger when one was used last, otherwise the mouse
static bool pointer_state(int *x, int *y)
{
	if (pointer.use_touch) {
		*x = pointer.x;
		*y = pointer.y;
		return pointer.down;
	}
	return (SDL_GetMouseState(x, y) & SDL_BUTTON_LMASK) != 0;
}

class TouchApp : public grvl::LinuxDesktopApp {
public:
	using grvl::LinuxDesktopApp::LinuxDesktopApp;

	// Same as grvl's LinuxDesktopApp::Poll(), except for where the pointer comes from
	void Poll() override
	{
		auto &mgr = grvl::Manager::GetInstance();
		SDL_Event event;

		while (SDL_PollEvent(&event)) {
			pointer_event(event);
			switch (event.type) {
			case SDL_MOUSEWHEEL:
				mgr.MarkUserActivity();
				break;
			case SDL_TEXTINPUT:
				mgr.ProcessTextInput(event.text.text);
				break;
			case SDL_QUIT:
				should_run = false;
				break;
			case SDL_KEYDOWN:
				mgr.ProcessKeyInput(true, event.key.keysym.sym, static_cast<uint16_t>(event.key.keysym.sym));
				break;
			case SDL_KEYUP:
				mgr.ProcessKeyInput(false, event.key.keysym.sym, static_cast<uint16_t>(event.key.keysym.sym));
				break;
			}
		}

		int x, y;
		const bool down = pointer_state(&x, &y);
		mgr.ProcessTouchPoint(down, std::min(x, width), std::min(y, height));
	}
};

// Hands the time to callbacks.js, as clk_* globals
static void publish_clock()
{
	int ms;
	const std::tm t = wall_clock_get(&ms);

	grvl::JSEngine::DefineGlobalNumber("clk_year", t.tm_year + 1900);
	grvl::JSEngine::DefineGlobalNumber("clk_month", t.tm_mon + 1);
	grvl::JSEngine::DefineGlobalNumber("clk_mday", t.tm_mday);
	grvl::JSEngine::DefineGlobalNumber("clk_wday", (t.tm_wday + 6) % 7); // 0 = Monday
	grvl::JSEngine::DefineGlobalNumber("clk_hour", t.tm_hour);
	grvl::JSEngine::DefineGlobalNumber("clk_min", t.tm_min);
	grvl::JSEngine::DefineGlobalNumber("clk_sec", t.tm_sec);
	grvl::JSEngine::DefineGlobalNumber("clk_ms", ms);
}

// SetUtcOffset(minutes) for JavaScript, selects the time zone
static duk_ret_t js_set_utc_offset(duk_context *ctx)
{
	wall_clock_utc_offset_minutes = duk_to_int(ctx, 0);
	return 0;
}

// SnoopyPlay() for JavaScript, plays a Snoopy clip
static duk_ret_t js_snoopy_play(duk_context *)
{
	snoopy_sprite_play();
	return 0;
}

static void set_label(const char *id, const std::string &text)
{
	auto *screen = grvl::Manager::GetInstance().GetScreen("settings");

	dynamic_cast<grvl::Label *>(screen->GetElement(id))->SetText(text.c_str());
}

int main(int argc, char **argv)
{
	const fs::path romfs = argc > 1 ? fs::path(argv[1]) : executable_dir() / "romfs";
	const char *cursor_env = std::getenv("CLOCKUI_CURSOR");
	const bool show_cursor = cursor_env && *cursor_env && std::strcmp(cursor_env, "0") != 0;

	if (!fs::is_directory(romfs)) {
		std::fprintf(stderr, "romfs directory not found: %s\n"
				     "It is the romfs folder next to the executable, unless one is given as an argument.\n",
			     romfs.c_str());
		return 1;
	}

	TouchApp app { WINDOW_SIZE, WINDOW_SIZE };
	app.SetTitle("ClockUI");
	grvl::Application::Init(&app);

	// The window exists now. A touch panel has no use for a pointer, and it would sit on the last tap,
	// so it is hidden unless CLOCKUI_CURSOR is set.
	SDL_ShowCursor(show_cursor ? SDL_ENABLE : SDL_DISABLE);

	SDL_AddEventWatch(collect_scroll, nullptr);

	auto &mgr = grvl::Manager::GetInstance();

	// An image is loaded the first time the UI asks for it: "digit_0" is images/digit_0.png
	mgr.SetLoaderCallback([&mgr, romfs](const std::string &name) {
		const std::string path = (romfs / "images" / (name + ".png")).string();

		mgr.AddImageContentToContainer(name, new grvl::ImageContent(path.c_str(), grvl::Format::ARGB8888));
	});

	// So is a font: "inter-medium-16" is fonts/inter-medium.ttf at size 16, and "normal" is the default
	mgr.SetFontCallback([&mgr, romfs](const std::string &name) {
		static std::map<std::string, std::shared_ptr<grvl::TrueTypeData>> files;

		const std::string spec = name == "normal" ? "inter-regular-16" : name;
		const size_t dash = spec.rfind('-');
		const std::string family = spec.substr(0, dash);
		const int size = dash == std::string::npos ? 0 : std::atoi(spec.c_str() + dash + 1);
		const fs::path file = romfs / "fonts" / (family + ".ttf");

		if (size <= 0 || !fs::exists(file)) {
			return;
		}
		auto &data = files[family];
		if (!data) {
			data = std::make_shared<grvl::TrueTypeData>(file.c_str());
		}
		mgr.AddFontToFontContainer(name, new grvl::TrueTypeFont(data, size));
	});

	grvl::register_widget<AnalogHands>();
	grvl::register_widget<RoundProgressBar>();
	grvl::register_widget<RoundSlider>();
	grvl::register_widget<SnoopySprite>();
	grvl::register_widget<SnoopyBackground>();
	snoopy_sprite_init(romfs / "snoopy");
	snoopy_background_init(romfs / "snoopy" / "backgrounds");
	grvl::JSEngine::AddGlobalFunction("SetUtcOffset", js_set_utc_offset, 1);
	grvl::JSEngine::AddGlobalFunction("SnoopyPlay", js_snoopy_play, 0);
	sound_init(romfs / "sounds");
	airplay_init();
	config_init(config_default_path());
	platform_init(platform_default_path());
	network_init();
	grvl::JSEngine::SetSourceCodeWorkingDirectory(romfs.string());

	publish_clock();
	mgr.BuildFromXML((romfs / "gui.xml").string().c_str());
	mgr.InitializationFinished();
	mgr.SetActiveScreen("digital", 0);

	SDL_version sdl;
	SDL_GetVersion(&sdl);
	set_label("about_driver_value", SDL_GetCurrentVideoDriver());
	set_label("about_sdl_value",
		  std::to_string(sdl.major) + "." + std::to_string(sdl.minor) + "." + std::to_string(sdl.patch));

	Uint32 next_clock_tick = SDL_GetTicks();

	while (app.ShouldRun()) {
		const Uint32 frame_start = SDL_GetTicks();

		// The pointer is there for ClockTick() as well as FrameTick(): the alarm editor repeats a held arrow
		grvl::JSEngine::DefineGlobalNumber("scroll_px", scroll_px.exchange(0));
		int mouse_x, mouse_y;
		const bool pointer_down = pointer_state(&mouse_x, &mouse_y);
		grvl::JSEngine::DefineGlobalNumber("mouse_x", mouse_x);
		grvl::JSEngine::DefineGlobalNumber("mouse_y", mouse_y);
		grvl::JSEngine::DefineGlobalNumber("mouse_down", pointer_down);

		if (frame_start >= next_clock_tick) {
			next_clock_tick += CLOCK_TICK_MS;
			publish_clock();
			grvl::JSEngine::MakeJavaScriptFunctionCall("ClockTick");
		}
		grvl::JSEngine::MakeJavaScriptFunctionCall("FrameTick");

		app.Render();
		app.Swap();
		app.Poll();

		// Keep a steady pace. When a frame takes longer, the next one starts right away. A Snoopy clip has
		// 12 frames a second, so while one plays the loop does not need to draw 60 times a second.
		snoopy_sprite_poll();
		snoopy_background_poll();
		const Uint32 frame_ms = (snoopy_sprite_playing() || snoopy_background_fading()) ? CLIP_FRAME_MS : FRAME_MS;
		const Uint32 spent = SDL_GetTicks() - frame_start;
		if (spent < frame_ms) {
			SDL_Delay(frame_ms - spent);
		}
	}

	// A change of the last second has not been saved yet
	grvl::JSEngine::MakeJavaScriptFunctionCall("ConfigFlush");

	// The AirPlay receiver is not left running. This is queued before the shutdown command, which comes last.
	airplay_disable();
	network_shutdown();
	platform_shutdown();
	sound_shutdown();
	return 0;
}
