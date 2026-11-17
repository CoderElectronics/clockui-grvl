#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <string>

#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/display.h>
#include <zephyr/input/input.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/util.h>
#include <zephyr/toolchain.h>
#include <zephyr/version.h>

#include <grvl/platform/ZephyrApp.h>

#include <grvl/grvl.h>
#include <grvl/JSEngine.h>
#include <grvl/Manager.h>
#include <grvl/Misc.h>

#include <grvl/component/Label.h>
#include <grvl/component/Slider.h>
#include <grvl/container/ScrollPanel.h>

#include "analog_hands.h"
#include "round_widgets.h"
#include "usb_hid.h"
#include "wall_clock.h"

LOG_MODULE_REGISTER(demo, CONFIG_APP_LOG_LEVEL);

namespace fs = std::filesystem;

static constexpr auto GRVL_THREAD_STACK_SIZE = KB(10);
static constexpr auto GRVL_THREAD_PRIORITY = 1;
static constexpr auto TARGET_FRAMERATE = 60;
static constexpr auto FRAME_PERIOD_US = 1000000 / TARGET_FRAMERATE;
// How often callbacks.js gets to update the clock, the music player and so on
static constexpr auto CLOCK_TICK_MS = 100;
static constexpr auto FPS_LOG_MS = 5000;

K_TIMER_DEFINE(refresh_rate_timer, nullptr, nullptr);

#include <zephyr/fs/ext2.h>
#include <zephyr/fs/fs.h>

static constexpr auto ROMFS_PATH = "/romfs";

static int setup_romfs()
{
	int rc;
	static struct fs_mount_t mount;

	// this struct needs to stay static - it must not go out of scope
	// while we are still using the filesystem.
	mount.type = FS_EXT2;
	mount.mnt_point = ROMFS_PATH;
	mount.storage_dev = (void*) "SD";
	mount.flags = FS_MOUNT_FLAG_NO_FORMAT | FS_MOUNT_FLAG_READ_ONLY;

	if ((rc = fs_mount(&mount))) {
		LOG_ERR("Failed to mount sdcard (err: %d)", rc);
	}
	return rc;
}

static fs::path get_romfs_path()
{
	return fs::path(ROMFS_PATH);
}

static void load_fonts(fs::path &rpath, grvl::Manager &manager)
{
	LOG_DBG("Loading fonts");

	auto load = [&](const char *file) {
		return std::make_shared<grvl::TrueTypeData>((rpath / "fonts" / file).string().c_str());
	};
	auto add = [&](const std::shared_ptr<grvl::TrueTypeData> &data, const char *family, int size) {
		manager.AddFontToFontContainer(std::string(family) + "-" + std::to_string(size),
					       new grvl::TrueTypeFont(data, size));
	};

	auto inter_regular = load("inter-regular.ttf");
	auto inter_medium = load("inter-medium.ttf");
	auto geistmono_regular = load("geistmono-regular.ttf");
	auto geistmono_medium = load("geistmono-medium.ttf");

	for (int size : { 12, 14, 16, 18, 20, 24, 28 }) {
		add(inter_regular, "inter-regular", size);
	}
	for (int size : { 14, 16, 18, 20, 24, 28, 36 }) {
		add(inter_medium, "inter-medium", size);
	}
	for (int size : { 18, 24 }) {
		add(geistmono_regular, "geistmono-regular", size);
	}
	// The alarm times
	for (int size : { 44 }) {
		add(geistmono_medium, "geistmono-medium", size);
	}

	manager.AddFontToFontContainer("normal", manager.GetFontPointer("inter-regular-16"));
}

// The mouse cursor is not part of any screen: it is drawn last, so that it is also above popups such as
// the on-screen keyboard
static grvl::ImageContent *cursor_image;
static int32_t cursor_x;
static int32_t cursor_y;

static void load_images(fs::path &rpath, grvl::Manager &manager)
{
	auto load_image = [&](const char *name, grvl::Format format) {
		const std::string path = (rpath / "images" / (std::string(name) + ".png")).string();

		manager.AddImageContentToContainer(name, new grvl::ImageContent(path.c_str(), format));
	};

	LOG_DBG("Loading images");

	const std::string cursor_path = (rpath / "images" / "cursor.png").string();

	cursor_image = new grvl::ImageContent(cursor_path.c_str(), grvl::Format::AL88);
	manager.AddImageContentToContainer("cursor", cursor_image);

	for (const char *name : {
		     "bg_face", "dial", "slider_knob",
		     "digit_0", "digit_1", "digit_2", "digit_3", "digit_4", "digit_5", "digit_6", "digit_7", "digit_8",
		     "digit_9", "colon",
		     "art_morning", "art_focus", "art_jazz", "art_chill",
		     "ic_digital", "ic_digital_on", "ic_analog", "ic_analog_on", "ic_alarm", "ic_alarm_on",
		     "ic_music", "ic_music_on", "ic_settings", "ic_settings_on",
		     "ic_wifi", "ic_lock", "ic_wifi_l1", "ic_wifi_l2", "ic_wifi_l3", "ic_sun", "ic_volume", "ic_refresh", "ic_gear", "ic_clock", "ic_bell",
		     "ic_prev", "ic_next", "ic_play", "ic_pause",
	     }) {
		load_image(name, grvl::Format::ARGB8888);
	}
}

static const char *const SCROLL_PANEL_IDS[] = { "alarms_scroll", "settings_scroll", "wifi_scroll", "timezone_scroll" };
static constexpr auto WHEEL_STEP_PX = 48;
static constexpr auto KEY_STEP_PX = 48;
static constexpr auto PAGE_STEP_PX = 360;

// The scrolling body of the active screen, if it has one
static grvl::VerticalScrollView *active_scroll_panel()
{
	grvl::AbstractView *screen = grvl::Manager::GetInstance().GetActiveScreen();

	for (const char *id : SCROLL_PANEL_IDS) {
		if (auto *panel = dynamic_cast<grvl::VerticalScrollView *>(screen->GetElement(id))) {
			return panel;
		}
	}
	return nullptr;
}

static void scroll_active_panel(int32_t delta)
{
	if (auto *panel = active_scroll_panel()) {
		panel->SetScrollingValue(panel->GetScrollingValue() + delta);
	}
}

static void handle_key_event(uint16_t key_code, bool key_pressed)
{
	if (!key_pressed) {
		return;
	}

	switch (key_code) {
	case INPUT_KEY_UP:
		scroll_active_panel(-KEY_STEP_PX);
		break;
	case INPUT_KEY_DOWN:
		scroll_active_panel(KEY_STEP_PX);
		break;
	case INPUT_KEY_PAGEUP:
		scroll_active_panel(-PAGE_STEP_PX);
		break;
	case INPUT_KEY_PAGEDOWN:
		scroll_active_panel(PAGE_STEP_PX);
		break;
	case INPUT_KEY_HOME:
		scroll_active_panel(-100000);
		break;
	case INPUT_KEY_END:
		scroll_active_panel(100000);
		break;
	default:
		return;
	}

	grvl::Manager::GetInstance().ScheduleRedraw();
}

// The value of a slider is not reachable from JavaScript, so hand it over as an argument
static void SliderChanged(void *sender, const grvl::Event::ArgVector &Args)
{
	auto *slider = static_cast<grvl::Slider *>(sender);

	grvl::JSEngine::ExecuteJavaScriptCallback("SliderChanged", sender,
						  { std::to_string(lroundf(slider->GetValue())) });
}

// SetSliderValue(id, value) for JavaScript, sets a slider of the active screen
static duk_ret_t js_set_slider_value(duk_context *ctx)
{
	const char *id = duk_to_string(ctx, 0);
	const double value = duk_to_number(ctx, 1);

	auto *slider = dynamic_cast<grvl::Slider *>(
		grvl::Manager::GetInstance().FindElementInTheActiveScreenById(id));
	if (slider != nullptr) {
		slider->SetValue(value);
	}
	return 0;
}

// SetUtcOffset(minutes) for JavaScript, selects the time zone
static duk_ret_t js_set_utc_offset(duk_context *ctx)
{
	wall_clock_set_utc_offset(duk_to_int(ctx, 0));
	return 0;
}

// Hands the time to callbacks.js, as clk_* globals
static void publish_clock()
{
	struct wall_time t;

	wall_clock_get(&t);

	grvl::JSEngine::DefineGlobalNumber("clk_year", t.year);
	grvl::JSEngine::DefineGlobalNumber("clk_month", t.month);
	grvl::JSEngine::DefineGlobalNumber("clk_mday", t.mday);
	grvl::JSEngine::DefineGlobalNumber("clk_wday", t.wday);
	grvl::JSEngine::DefineGlobalNumber("clk_hour", t.hour);
	grvl::JSEngine::DefineGlobalNumber("clk_min", t.minute);
	grvl::JSEngine::DefineGlobalNumber("clk_sec", t.second);
	grvl::JSEngine::DefineGlobalNumber("clk_ms", t.millisecond);
}

static void set_label(grvl::Manager &mgr, const char *screen_id, const char *label_id, const char *text)
{
	grvl::AbstractView *screen = mgr.GetScreen(screen_id);
	if (screen == nullptr) {
		return;
	}
	if (auto *label = dynamic_cast<grvl::Label *>(screen->GetElement(label_id))) {
		label->SetText(text);
	}
}

static void grvl_thread(void *a1, void *a2, void *a3)
{
	const device* display = DEVICE_DT_GET(DT_CHOSEN(zephyr_display));
	int32_t mouse_x = 0;
	int32_t mouse_y = 0;
	bool mouse_pressed = false;
	uint16_t key_code = 0;
	bool key_pressed = false;

	const int usb_err = usb_hid_init();
	if (usb_err) {
		LOG_ERR("Failed to initialize USB HID (err: %d)", usb_err);
	}

	setup_romfs();

	grvl::ZephyrApp app {display};
	grvl::Application::Init(&app);

	auto mgr = &grvl::Manager::GetInstance();

	fs::path romfs_path = get_romfs_path();

	grvl::JSEngine::SetSourceCodeWorkingDirectory(romfs_path.string());

	load_fonts(romfs_path, *mgr);
	load_images(romfs_path, *mgr);

	grvl::register_widget<AnalogHands>();
	grvl::register_widget<RoundProgressBar>();
	grvl::register_widget<RoundSlider>();
	grvl::JSEngine::AddGlobalFunction("SetSliderValue", js_set_slider_value, 2);
	grvl::JSEngine::AddGlobalFunction("SetUtcOffset", js_set_utc_offset, 1);

	mgr->AddCallbackToContainer("SliderChanged", SliderChanged);

	publish_clock();
	mgr->BuildFromXML((romfs_path / "gui.xml").string().c_str());
	mgr->InitializationFinished();

	// Redraw only when something changes: the clock is idle most of the time
	mgr->SetIdleThrottle(true);

	mgr->SetRenderCallback([](grvl::Painter &painter) {
		painter.DrawImage(cursor_x, cursor_y, cursor_image);
	});

	mgr->SetActiveScreen("digital", 0);

	set_label(*mgr, "settings", "about_zephyr_value", KERNEL_VERSION_STRING);
	set_label(*mgr, "settings", "about_board_value", CONFIG_BOARD);

	int64_t next_clock_tick = k_uptime_get();
	int64_t next_fps_log = k_uptime_get() + FPS_LOG_MS;
	int frames = 0;
	auto drawn_before = mgr->perf.frame_count;
	uint64_t render_cycles = 0;
	uint64_t swap_cycles = 0;

	// A periodic timer does not accumulate the rounding and wake-up latency of every frame.
	// When a frame takes longer than the period the next one starts straight away.
	k_timer_start(&refresh_rate_timer, K_USEC(FRAME_PERIOD_US), K_USEC(FRAME_PERIOD_US));

	LOG_INF("Ready to draw");

	while (true) {
		const int32_t previous_x = mouse_x;
		const int32_t previous_y = mouse_y;

		usb_hid_mouse_state(&mouse_x, &mouse_y, &mouse_pressed);

		while (usb_hid_keyboard_pop_event(&key_code, &key_pressed)) {
			handle_key_event(key_code, key_pressed);
		}

		cursor_x = mouse_x;
		cursor_y = mouse_y;
		if (mouse_x != previous_x || mouse_y != previous_y) {
			mgr->ScheduleRedraw();
		}

		if (const int32_t wheel = usb_hid_scroll_take()) {
			// Wheel up moves the content down, so towards the start
			scroll_active_panel(-wheel * WHEEL_STEP_PX);
			mgr->ScheduleRedraw();
		}

		if (k_uptime_get() >= next_clock_tick) {
			next_clock_tick += CLOCK_TICK_MS;
			publish_clock();
			grvl::JSEngine::MakeJavaScriptFunctionCall("ClockTick");
		}
		if (active_scroll_panel() != nullptr) {
			grvl::JSEngine::MakeJavaScriptFunctionCall("FrameTick");
		}

		frames++;
		if (k_uptime_get() >= next_fps_log) {
			const uint64_t cycles_per_ms = sys_clock_hw_cycles_per_sec() / 1000;
			const auto drawn = mgr->perf.frame_count - drawn_before;
			drawn_before = mgr->perf.frame_count;
			LOG_DBG("%d loops, %d drawn in the last %d ms (render %llu us, swap %llu us per loop)", frames,
				(int)drawn, FPS_LOG_MS, render_cycles * 1000 / cycles_per_ms / MAX(frames, 1),
				swap_cycles * 1000 / cycles_per_ms / MAX(frames, 1));
			frames = 0;
			render_cycles = 0;
			swap_cycles = 0;
			next_fps_log += FPS_LOG_MS;
		}

		const uint64_t render_start = k_cycle_get_64();
		app.Render();
		const uint64_t swap_start = k_cycle_get_64();
		app.Swap();
		const uint64_t swap_end = k_cycle_get_64();
		render_cycles += swap_start - render_start;
		swap_cycles += swap_end - swap_start;

		mgr->ProcessTouchPoint(mouse_pressed, mouse_x, mouse_y);

		k_timer_status_sync(&refresh_rate_timer);
	}
}

K_THREAD_DEFINE(grvl_tid, GRVL_THREAD_STACK_SIZE, grvl_thread, nullptr, nullptr, nullptr, GRVL_THREAD_PRIORITY, 0, 0);
