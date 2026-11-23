#include "airplay.h"

#include <cstdio>

#include <grvl/JSEngine.h>

#include "platform.h"

namespace {

bool enabled;

duk_ret_t js_airplay_enable(duk_context *)
{
	airplay_enable();
	return 0;
}

duk_ret_t js_airplay_disable(duk_context *)
{
	airplay_disable();
	return 0;
}

} /* namespace */

void airplay_enable()
{
	if (enabled) {
		return;
	}
	enabled = true;
	std::fprintf(stderr, "AirPlay enabled\n");
	platform_run_airplay(true);
}

void airplay_disable()
{
	if (!enabled) {
		return;
	}
	enabled = false;
	std::fprintf(stderr, "AirPlay disabled\n");
	platform_run_airplay(false);
}

bool airplay_is_enabled()
{
	return enabled;
}

void airplay_init()
{
	grvl::JSEngine::AddGlobalFunction("AirPlayEnable", js_airplay_enable, 0);
	grvl::JSEngine::AddGlobalFunction("AirPlayDisable", js_airplay_disable, 0);
}
