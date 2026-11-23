#include "platform.h"

#include <sys/wait.h>

#include <algorithm>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>

#include <SDL2/SDL.h>
#include <nlohmann/json.hpp>

#include <grvl/JSEngine.h>

#include "config.h"

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace {

struct Platform {
	std::string airplay_start;
	std::string airplay_stop;
	std::string brightness;
	std::string shutdown;
	bool networkmanager = false;
};

bool shutdown_requested;

Platform platform;

/* A command that waits to be run. A job replaces a waiting one with the same key, unless the key is empty. */
struct Job {
	std::string key;
	std::string command;
};

std::mutex jobs_lock;
std::condition_variable jobs_wake;
std::deque<Job> jobs;
bool quitting;
std::thread worker;

void worker_main()
{
	std::unique_lock<std::mutex> lock(jobs_lock);

	for (;;) {
		jobs_wake.wait(lock, [] { return quitting || !jobs.empty(); });
		if (jobs.empty()) {
			return; /* quitting, and nothing is left */
		}
		const Job job = std::move(jobs.front());
		jobs.pop_front();

		lock.unlock();
		const int status = std::system(job.command.c_str());
		if (status != 0) {
			std::fprintf(stderr, "Command failed (%s): %s\n",
				     WIFEXITED(status) ? ("exit " + std::to_string(WEXITSTATUS(status))).c_str()
						       : "did not exit normally",
				     job.command.c_str());
		}
		lock.lock();
	}
}

void enqueue(const std::string &key, const std::string &command)
{
	if (command.empty()) {
		return;
	}
	{
		std::lock_guard<std::mutex> lock(jobs_lock);
		auto waiting = key.empty() ? jobs.end()
					   : std::find_if(jobs.begin(), jobs.end(),
							  [&key](const Job &job) { return job.key == key; });

		if (waiting != jobs.end()) {
			waiting->command = command;
		} else {
			jobs.push_back({ key, command });
		}
	}
	jobs_wake.notify_one();
}

void replace_all(std::string &text, const std::string &from, const std::string &to)
{
	for (size_t at = text.find(from); at != std::string::npos; at = text.find(from, at + to.size())) {
		text.replace(at, from.size(), to);
	}
}

/* The string `key` of the object `parent`, or "" */
std::string string_of(const json &parent, const char *key, const char *where)
{
	const auto it = parent.find(key);

	if (it == parent.end()) {
		return "";
	}
	if (!it->is_string()) {
		std::fprintf(stderr, "platform.json: \"%s.%s\" is not a string, it is ignored\n", where, key);
		return "";
	}
	return *it;
}

/* The object `key` of the object `parent`, or null */
json object_of(const json &parent, const char *key)
{
	const auto it = parent.find(key);

	if (it == parent.end()) {
		return json();
	}
	if (!it->is_object()) {
		std::fprintf(stderr, "platform.json: \"%s\" is not an object, it is ignored\n", key);
		return json();
	}
	return *it;
}

void load(const fs::path &file)
{
	std::ifstream in(file);

	if (!in) {
		return; /* no file, no platform specifics */
	}
	const json doc = json::parse(in, nullptr, false);

	if (!doc.is_object()) {
		std::fprintf(stderr, "%s is not a JSON object, it is ignored\n", file.c_str());
		return;
	}

	if (const json airplay = object_of(doc, "airplay"); airplay.is_object()) {
		platform.airplay_start = string_of(airplay, "start_command", "airplay");
		platform.airplay_stop = string_of(airplay, "stop_command", "airplay");
	}
	if (const json brightness = object_of(doc, "brightness"); brightness.is_object()) {
		platform.brightness = string_of(brightness, "command", "brightness");
	}
	if (const json power = object_of(doc, "shutdown"); power.is_object()) {
		platform.shutdown = string_of(power, "command", "shutdown");
	}
	if (const json nm = object_of(doc, "networkmanager"); nm.is_object()) {
		const auto enabled = nm.find("enabled");

		if (enabled != nm.end() && enabled->is_boolean()) {
			platform.networkmanager = *enabled;
		} else if (enabled != nm.end()) {
			std::fprintf(stderr, "platform.json: \"networkmanager.enabled\" is not true or false, it is ignored\n");
		}
	}
}

duk_ret_t js_set_brightness(duk_context *ctx)
{
	platform_set_brightness(duk_to_int(ctx, 0));
	return 0;
}

duk_ret_t js_shutdown_device(duk_context *)
{
	platform_request_shutdown();
	return 0;
}

duk_ret_t js_networkmanager_enabled(duk_context *ctx)
{
	duk_push_boolean(ctx, platform_networkmanager_enabled());
	return 1;
}

} /* namespace */

fs::path platform_default_path()
{
	if (const char *file = std::getenv("CLOCKUI_PLATFORM")) {
		return file;
	}
	return executable_dir() / "platform.json";
}

void platform_init(const fs::path &file)
{
	load(file);
	worker = std::thread(worker_main);

	grvl::JSEngine::AddGlobalFunction("SetBrightness", js_set_brightness, 1);
	grvl::JSEngine::AddGlobalFunction("ShutdownDevice", js_shutdown_device, 0);
	grvl::JSEngine::AddGlobalFunction("NetworkManagerEnabled", js_networkmanager_enabled, 0);
}

void platform_run_airplay(bool start)
{
	/* No key: a start and a stop must both be run, in order */
	enqueue("", start ? platform.airplay_start : platform.airplay_stop);
}

void platform_set_brightness(int percent)
{
	std::string command = platform.brightness;

	percent = std::clamp(percent, 0, 100);
	replace_all(command, "{brightness_255}", std::to_string((percent * 255 + 50) / 100));
	replace_all(command, "{brightness}", std::to_string(percent));
	enqueue("brightness", command);
}

bool platform_networkmanager_enabled()
{
	return platform.networkmanager;
}

void platform_request_shutdown()
{
	shutdown_requested = true;

	SDL_Event quit {};
	quit.type = SDL_QUIT;
	SDL_PushEvent(&quit);
}

void platform_shutdown()
{
	/* After everything that was queued, such as the stop of AirPlay */
	if (shutdown_requested) {
		enqueue("", platform.shutdown);
	}
	{
		std::lock_guard<std::mutex> lock(jobs_lock);
		quitting = true;
	}
	jobs_wake.notify_one();
	if (worker.joinable()) {
		worker.join();
	}
}
