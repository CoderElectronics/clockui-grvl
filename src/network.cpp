#include "network.h"

#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <nlohmann/json.hpp>

#include <grvl/JSEngine.h>

#include "platform.h"

using json = nlohmann::json;

namespace {

std::mutex lock;
std::thread worker;
bool busy;
std::string error;
json networks = json::array();
json connected; /* null or an object */

/* Runs a program without a shell, so that names and passwords need no quoting. Returns its output (stderr too). */
bool run(const std::vector<std::string> &args, std::string &out)
{
	int fds[2];

	out.clear();
	if (pipe(fds) != 0) {
		return false;
	}
	const pid_t pid = fork();
	if (pid < 0) {
		close(fds[0]);
		close(fds[1]);
		return false;
	}
	if (pid == 0) {
		std::vector<char *> argv;

		dup2(fds[1], STDOUT_FILENO);
		dup2(fds[1], STDERR_FILENO);
		close(fds[0]);
		close(fds[1]);
		for (const auto &arg : args) {
			argv.push_back(const_cast<char *>(arg.c_str()));
		}
		argv.push_back(nullptr);
		execvp(argv[0], argv.data());
		_exit(127);
	}
	close(fds[1]);

	char buffer[512];
	ssize_t n;
	while ((n = read(fds[0], buffer, sizeof buffer)) > 0) {
		out.append(buffer, n);
	}
	close(fds[0]);

	int status = 0;
	waitpid(pid, &status, 0);
	return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

/* One line of `nmcli -t` output as its fields. ':' and '\' in a field are escaped with a '\'. */
std::vector<std::string> split_fields(const std::string &line)
{
	std::vector<std::string> fields(1);

	for (size_t i = 0; i < line.size(); i++) {
		if (line[i] == '\\' && i + 1 < line.size()) {
			fields.back() += line[++i];
		} else if (line[i] == ':') {
			fields.emplace_back();
		} else {
			fields.back() += line[i];
		}
	}
	return fields;
}

std::vector<std::vector<std::string>> table(const std::string &out)
{
	std::vector<std::vector<std::string>> rows;
	size_t start = 0;

	while (start < out.size()) {
		size_t end = out.find('\n', start);
		if (end == std::string::npos) {
			end = out.size();
		}
		if (end > start) {
			rows.push_back(split_fields(out.substr(start, end - start)));
		}
		start = end + 1;
	}
	return rows;
}

std::string last_line(std::string text)
{
	while (!text.empty() && (text.back() == '\n' || text.back() == ' ')) {
		text.pop_back();
	}
	return text.substr(text.rfind('\n') == std::string::npos ? 0 : text.rfind('\n') + 1);
}

int level_of(int signal)
{
	return signal >= 67 ? 3 : (signal >= 34 ? 2 : 1);
}

/* The IPv4 address of the first Wi-Fi device that has one, without the prefix length */
std::string ip_address()
{
	std::string out;

	if (!run({ "nmcli", "-t", "-f", "DEVICE,TYPE", "device" }, out)) {
		return "";
	}
	for (const auto &row : table(out)) {
		std::string ip;

		if (row.size() < 2 || row[1] != "wifi") {
			continue;
		}
		if (run({ "nmcli", "-t", "-g", "IP4.ADDRESS", "device", "show", row[0] }, ip) && !ip.empty()) {
			return ip.substr(0, ip.find_first_of("/\n"));
		}
	}
	return "";
}

/* Reads the networks and the connection. Returns "" or what went wrong. */
std::string refresh(bool rescan)
{
	std::string out;

	if (!run({ "nmcli", "-t", "-f", "IN-USE,SSID,SIGNAL,SECURITY", "device", "wifi", "list", "--rescan",
		   rescan ? "yes" : "no" },
		 out)) {
		return last_line(out).empty() ? "Could not run nmcli" : last_line(out);
	}

	json list = json::array();
	json current;

	for (const auto &row : table(out)) {
		if (row.size() < 4 || row[1].empty()) {
			continue;
		}
		const bool in_use = row[0] == "*";
		const int signal = std::atoi(row[2].c_str());
		json net = { { "ssid", row[1] },
			     { "secured", !row[3].empty() && row[3] != "--" },
			     { "signal", signal },
			     { "level", level_of(signal) },
			     { "connected", in_use } };

		/* The same name is listed once per access point, the strongest or the one in use wins */
		auto same = std::find_if(list.begin(), list.end(), [&](const json &n) { return n["ssid"] == row[1]; });
		if (same == list.end()) {
			list.push_back(net);
		} else if (in_use || (!(*same)["connected"] && signal > (*same)["signal"].get<int>())) {
			*same = net;
		}
		if (in_use) {
			current = net;
		}
	}
	std::sort(list.begin(), list.end(), [](const json &a, const json &b) {
		return a["signal"].get<int>() > b["signal"].get<int>();
	});
	if (current.is_object()) {
		current["ip"] = ip_address();
	}

	std::lock_guard<std::mutex> guard(lock);
	networks = list;
	connected = current;
	return "";
}

void start(std::function<std::string()> work)
{
	if (!platform_networkmanager_enabled()) {
		return;
	}
	{
		std::lock_guard<std::mutex> guard(lock);
		if (busy) {
			return;
		}
		busy = true;
		error.clear();
	}
	if (worker.joinable()) {
		worker.join(); /* the last one is done: busy was false */
	}
	worker = std::thread([work] {
		const std::string result = work();

		std::lock_guard<std::mutex> guard(lock);
		error = result;
		busy = false;
	});
}

duk_ret_t js_available(duk_context *ctx)
{
	duk_push_boolean(ctx, platform_networkmanager_enabled());
	return 1;
}

duk_ret_t js_refresh(duk_context *ctx)
{
	const bool rescan = duk_to_boolean(ctx, 0);

	start([rescan] { return refresh(rescan); });
	return 0;
}

duk_ret_t js_connect(duk_context *ctx)
{
	const std::string ssid = duk_to_string(ctx, 0);
	const std::string password = duk_is_undefined(ctx, 1) ? "" : duk_to_string(ctx, 1);

	start([ssid, password] {
		std::vector<std::string> args = { "nmcli", "device", "wifi", "connect", ssid };
		std::string out;

		if (!password.empty()) {
			args.push_back("password");
			args.push_back(password);
		}
		if (!run(args, out)) {
			const std::string reason = last_line(out);
			return reason.empty() ? std::string("Could not connect") : reason;
		}
		return refresh(false);
	});
	return 0;
}

duk_ret_t js_set_wifi(duk_context *ctx)
{
	const bool on = duk_to_boolean(ctx, 0);

	start([on] {
		std::string out;

		if (!run({ "nmcli", "radio", "wifi", on ? "on" : "off" }, out)) {
			return last_line(out);
		}
		return on ? std::string() : refresh(false);
	});
	return 0;
}

duk_ret_t js_state(duk_context *ctx)
{
	std::lock_guard<std::mutex> guard(lock);
	const json state = { { "busy", busy }, { "error", error }, { "connected", connected }, { "networks", networks } };

	duk_push_string(ctx, state.dump().c_str());
	return 1;
}

} /* namespace */

void network_init()
{
	grvl::JSEngine::AddGlobalFunction("NetworkAvailable", js_available, 0);
	grvl::JSEngine::AddGlobalFunction("NetworkRefresh", js_refresh, 1);
	grvl::JSEngine::AddGlobalFunction("NetworkConnect", js_connect, 2);
	grvl::JSEngine::AddGlobalFunction("NetworkSetWifi", js_set_wifi, 1);
	grvl::JSEngine::AddGlobalFunction("NetworkState", js_state, 0);
}

void network_shutdown()
{
	if (worker.joinable()) {
		worker.join();
	}
}
