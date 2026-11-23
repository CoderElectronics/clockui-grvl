#include "config.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <system_error>

#include <SDL2/SDL.h>
#include <nlohmann/json.hpp>

#include <grvl/JSEngine.h>

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace {

fs::path config_file;

duk_ret_t js_read_config_file(duk_context *ctx)
{
	std::string text;
	std::ifstream in(config_file);

	if (in) {
		const json doc = json::parse(in, nullptr, false);

		if (doc.is_object()) {
			text = doc.dump();
		} else {
			std::fprintf(stderr, "%s is not a JSON object, the defaults are used\n", config_file.c_str());
		}
	}
	duk_push_string(ctx, text.c_str());
	return 1;
}

duk_ret_t js_write_config_file(duk_context *ctx)
{
	const json doc = json::parse(duk_to_string(ctx, 0), nullptr, false);
	bool ok = false;

	if (doc.is_object()) {
		std::error_code ec;
		const fs::path tmp = fs::path(config_file).concat(".tmp");

		fs::create_directories(config_file.parent_path(), ec);
		{
			std::ofstream out(tmp, std::ios::trunc);
			out << doc.dump(2) << '\n';
			ok = static_cast<bool>(out.flush());
		}
		if (ok) {
			fs::rename(tmp, config_file, ec);
			ok = !ec;
		}
		if (!ok) {
			std::fprintf(stderr, "Could not write %s\n", config_file.c_str());
		}
	}
	duk_push_boolean(ctx, ok);
	return 1;
}

} /* namespace */

/* The folder of the executable. Without it, the working directory is the best guess. */
fs::path executable_dir()
{
	fs::path dir = ".";

	if (char *base = SDL_GetBasePath()) {
		dir = base;
		SDL_free(base);
	}
	return dir;
}

fs::path config_default_path()
{
	if (const char *file = std::getenv("CLOCKUI_CONFIG")) {
		return file;
	}
	return executable_dir() / "config.json";
}

void config_init(const fs::path &file)
{
	config_file = file;
	grvl::JSEngine::AddGlobalFunction("ReadConfigFile", js_read_config_file, 0);
	grvl::JSEngine::AddGlobalFunction("WriteConfigFile", js_write_config_file, 1);
}
