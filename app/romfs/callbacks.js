/*
 * Smart alarm clock UI. All data (alarms, playlists, settings) is fake and lives here,
 * there is no backend behind any of it.
 *
 * main.cpp provides the time as the clk_* globals, calls ClockTick() every 100 ms and
 * FrameTick() on every frame of the screens that scroll.
 */

var ACCENT = 0xFFFF8F3F;
var TXT = 0xFFF2F2F3;
var TXT2 = 0xFF8E8E93;
var TXT3 = 0xFF5A5A5F;
var CHIP_OFF_BG = 0xFF1C1C1F;
var CHIP_ON_BG = 0xFFF2F2F3;
var CHIP_ON_TEXT = 0xFF111113;

var TABS = ["digital", "analog", "alarms", "music", "settings"];
var DAYS = ["Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday"];
var DAYS_SHORT = ["MON", "TUE", "WED", "THU", "FRI", "SAT", "SUN"];
var MONTHS = ["January", "February", "March", "April", "May", "June", "July", "August", "September",
              "October", "November", "December"];
var MONTHS_SHORT = ["JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"];

var settings = {
        wifi: true,
        brightness: 70,
        auto_brightness: false,
        hour24: true,
        night: true,
        volume: 40,
        alarm_volume: 60,
        button_sounds: true,
        auto_update: true,
        zone: 8          // index in ZONES, UTC
};

// days: Monday to Sunday. An alarm with no days rings once, at the next occurrence of its time
var ALARMS = [
        { h: 6, m: 45, name: "Weekday wake-up", days: [1, 1, 1, 1, 1, 0, 0], on: true },
        { h: 8, m: 30, name: "Weekend lie-in", days: [0, 0, 0, 0, 0, 1, 1], on: true },
        { h: 7, m: 15, name: "Gym", days: [0, 1, 0, 1, 0, 0, 0], on: false },
        { h: 13, m: 0, name: "Power nap", days: [0, 0, 0, 0, 0, 0, 0], on: false },
        { h: 22, m: 30, name: "Wind down", days: [1, 1, 1, 1, 1, 1, 1], on: true },
        { h: 9, m: 30, name: "New alarm", days: [0, 0, 0, 0, 0, 0, 0], on: true, hidden: true }
];

var PLAYLISTS = [
        { name: "Morning", art: "morning", tracks: [
                { t: "Golden Hour", a: "Sunrise Collective", len: 214 },
                { t: "Coffee & Sunlight", a: "The Early Birds", len: 187 },
                { t: "Slow Mornings", a: "Marlowe", len: 241 } ] },
        { name: "Focus", art: "focus", tracks: [
                { t: "Deep Work", a: "Alpha Waves", len: 263 },
                { t: "Concentric", a: "Kiln", len: 198 },
                { t: "Quiet Hours", a: "North Room", len: 226 } ] },
        { name: "Jazz", art: "jazz", tracks: [
                { t: "Blue Hour", a: "The Marlow Quartet", len: 232 },
                { t: "Late Train", a: "Ines Alvarez Trio", len: 205 },
                { t: "Velvet Rain", a: "Cole & Kemp", len: 279 } ] },
        { name: "Chill", art: "chill", tracks: [
                { t: "Soft Focus", a: "Verdant", len: 192 },
                { t: "Low Tide", a: "Paper Lanterns", len: 218 },
                { t: "Overlap", a: "Mirabel", len: 207 } ] }
];

var music = { playlist: 0, track: 0, elapsed: 42, playing: true };
var upd = { state: "idle", ticks: 0, version: "1.4.2", available: "1.5.0" };

// "digital", "analog", "alarms", "music" or "settings"
var screen = "digital";
var started = false;
var tick = 0;
var last_sec = -1;

// The scrolling screens: where the scrolling body is, and the height of its content, see gui.xml
var SCROLL_VIEWS = {
        alarms: { top: 96, height: 560 },
        settings: { top: 96, height: 560 },
        wifi: { top: 128, height: 528 },
        timezone: { top: 96, height: 560 }
};
var scroll_content = { alarms: 744, settings: 1948, wifi: 120, timezone: 1582 };
var thumb_state = "";

function pad2(n) {
        return n < 10 ? "0" + n : "" + n;
}

function SetText(id, text) {
        var element = GetElementById(id);
        if (element && element.text != text) {
                element.text = text;
        }
}

function SetVisible(id, visible) {
        var element = GetElementById(id);
        if (element) {
                element.visibility = visible;
        }
}

function SetTextColor(id, color) {
        var element = GetElementById(id);
        if (element) {
                element.textColor = color;
        }
}

// 13:05 or 1:05 PM
function clock_text(h, m, with_ampm) {
        if (settings.hour24) {
                return pad2(h) + ":" + pad2(m);
        }
        var h12 = h % 12;
        if (h12 === 0) {
                h12 = 12;
        }
        return h12 + ":" + pad2(m) + (with_ampm ? (h < 12 ? " AM" : " PM") : "");
}

function duration_text(minutes) {
        if (minutes < 60) {
                return minutes + " min";
        }
        var hours = Math.floor(minutes / 60);
        if (hours < 24) {
                return hours + " h " + (minutes % 60) + " min";
        }
        return Math.floor(hours / 24) + " d " + (hours % 24) + " h";
}

// The enabled alarm that rings first, with the number of minutes until then
function next_alarm() {
        var now = clk_hour * 60 + clk_min;
        var best = null;

        for (var i = 0; i < ALARMS.length; i++) {
                var alarm = ALARMS[i];
                if (alarm.hidden || !alarm.on) {
                        continue;
                }
                var once = alarm.days.join("").indexOf("1") < 0;
                for (var d = 0; d < 8; d++) {
                        if (!once && !alarm.days[(clk_wday + d) % 7]) {
                                continue;
                        }
                        var minutes = d * 1440 + alarm.h * 60 + alarm.m - now;
                        if (minutes <= 0) {
                                continue;
                        }
                        if (best === null || minutes < best.minutes) {
                                best = { alarm: alarm, minutes: minutes };
                        }
                        break;
                }
        }
        return best;
}

/* ------------------------------------------------------------------ navigation */

function ShowTab(name) {
        for (var i = 0; i < TABS.length; i++) {
                var active = TABS[i] === name;
                SetVisible("tab_pill_" + i, active);
                SetVisible("tab_icon_" + i, !active);
                SetVisible("tab_icon_on_" + i, active);
                SetTextColor("tab_label_" + i, active ? TXT : TXT2);
        }
}

function ShowScreen(name) {
        screen = name;
        thumb_state = "";
        SetActiveScreen(name, 0);
        ShowTab(name === "wifi" || name === "timezone" ? "settings" : name);

        if (name === "digital") {
                UpdateDigital();
        } else if (name === "analog") {
                UpdateAnalog();
        } else if (name === "alarms") {
                LayoutAlarms();
                ApplyAlarms();
                UpdateAlarmBanner();
        } else if (name === "music") {
                SetSliderValue("music_volume", settings.volume);
                SetText("music_volume_value", settings.volume + "%");
                ApplyMusic();
        } else if (name === "settings") {
                ApplySettings();
        } else if (name === "wifi") {
                ApplyNetworks();
                LayoutNetworks();
                UpdateWifiStatus();
        } else if (name === "timezone") {
                ApplyZones();
        }
        ScheduleRedraw();
}

function TabClicked(caller) {
        ShowScreen(TABS[parseInt(caller.name.substring(4), 10)]);
}

/* ------------------------------------------------------------------ faces */

// The digits of the digital face are images, one per digit and slot, see gen_assets.py.
// Slots: h1 (tens of the hour, 0-2), h2 (ones of the hour), m1 (tens of the minute, 0-5), m2
var digit_shown = {};
var colon_shown = null;

function SetDigit(slot, value) {
        var previous = digit_shown[slot];
        if (previous === value) {
                return;
        }
        if (previous !== undefined) {
                SetVisible(slot + "_d" + previous, false);
        }
        SetVisible(slot + "_d" + value, true);
        digit_shown[slot] = value;
}

function UpdateDigital() {
        var hour = clk_hour;
        if (!settings.hour24) {
                hour = hour % 12 === 0 ? 12 : hour % 12;
        }

        // The hour always has two digits, 07 as well on a 12-hour clock
        SetDigit("h1", Math.floor(hour / 10));
        SetDigit("h2", hour % 10);
        SetDigit("m1", Math.floor(clk_min / 10));
        SetDigit("m2", clk_min % 10);
        SetText("ampm_label", settings.hour24 ? "" : (clk_hour < 12 ? "AM" : "PM"));
        UpdateColon();
}

// The colon is on for the first half of every second
function UpdateColon() {
        var on = clk_ms < 500;

        if (on !== colon_shown) {
                colon_shown = on;
                SetVisible("colon", on);
        }
}

function UpdateAnalog() {
        SetText("analog_date", DAYS_SHORT[clk_wday] + " " + clk_mday + " " + MONTHS_SHORT[clk_month - 1]);

        var next = next_alarm();
        SetText("analog_alarm", next ? clock_text(next.alarm.h, next.alarm.m, false) : "--:--");
}

/* ------------------------------------------------------------------ alarms */

// Shows as many alarm cards as there are alarms, and sizes the scrolling area to fit
function LayoutAlarms() {
        var visible = 0;
        for (var i = 0; i < ALARMS.length; i++) {
                if (!ALARMS[i].hidden) {
                        visible++;
                }
        }
        var bottom = 112 + (visible - 1) * 124 + 112;

        var spacer = GetElementById("alarms_spacer");
        if (spacer) {
                spacer.y = bottom + 22;
        }
        var panel = GetElementById("alarms_scroll");
        if (panel) {
                panel.Refresh();
        }
        scroll_content.alarms = bottom + 24;
}

function ApplyAlarms() {
        for (var i = 0; i < ALARMS.length; i++) {
                var alarm = ALARMS[i];
                var once = alarm.days.join("").indexOf("1") < 0;

                SetText("alarm_" + i + "_time", clock_text(alarm.h, alarm.m, true));
                SetTextColor("alarm_" + i + "_time", alarm.on ? TXT : TXT2);
                SetText("alarm_" + i + "_name", alarm.name + (once ? "  \u00B7  Once" : ""));
                for (var d = 0; d < 7; d++) {
                        SetTextColor("alarm_" + i + "_day_" + d, alarm.days[d] && alarm.on ? ACCENT : TXT3);
                }
                var toggle = GetElementById("alarm_sw_" + i);
                if (toggle) {
                        toggle.switchState = alarm.on;
                }
        }
}

function UpdateAlarmBanner() {
        var next = next_alarm();
        if (next) {
                SetText("alarms_next_text", "in " + duration_text(next.minutes));
                SetText("alarms_next_detail", clock_text(next.alarm.h, next.alarm.m, true) + "  \u00B7  " + next.alarm.name);
        } else {
                SetText("alarms_next_text", "No alarm set");
                SetText("alarms_next_detail", "");
        }
}

function NewAlarmClicked() {
        ALARMS[ALARMS.length - 1].hidden = false;
        SetVisible("alarm_" + (ALARMS.length - 1), true);
        SetVisible("alarm_new", false);

        LayoutAlarms();
        ApplyAlarms();
        UpdateAlarmBanner();

        var panel = GetElementById("alarms_scroll");
        if (panel) {
                panel.scroll = 100000;
        }
        ScheduleRedraw();
}

/* ------------------------------------------------------------------ music */

function current_track() {
        return PLAYLISTS[music.playlist].tracks[music.track];
}

function time_text(seconds) {
        return Math.floor(seconds / 60) + ":" + pad2(seconds % 60);
}

function ApplyMusic() {
        var track = current_track();

        SetText("music_title", track.t);
        SetText("music_artist", track.a);

        for (var i = 0; i < PLAYLISTS.length; i++) {
                var selected = i === music.playlist;
                SetVisible("art_" + PLAYLISTS[i].art, selected);

                var chip = GetElementById("chip_" + i);
                if (chip) {
                        chip.backgroundColor = selected ? CHIP_ON_BG : CHIP_OFF_BG;
                        chip.textColor = selected ? CHIP_ON_TEXT : TXT;
                }
        }
        SetVisible("music_play_icon", !music.playing);
        SetVisible("music_pause_icon", music.playing);
        UpdateMusicProgress();
}

function UpdateMusicProgress() {
        var track = current_track();

        SetText("music_elapsed", time_text(music.elapsed));
        SetText("music_length", time_text(track.len));

        var bar = GetElementById("music_progress");
        if (bar) {
                bar.progressValue = music.elapsed / track.len * 100;
        }
}

function MusicSecond() {
        if (!music.playing) {
                return;
        }
        music.elapsed++;
        if (music.elapsed >= current_track().len) {
                music.track = (music.track + 1) % PLAYLISTS[music.playlist].tracks.length;
                music.elapsed = 0;
                if (screen === "music") {
                        ApplyMusic();
                }
        } else if (screen === "music") {
                UpdateMusicProgress();
        }
}

function PlayPauseClicked() {
        music.playing = !music.playing;
        ApplyMusic();
        ScheduleRedraw();
}

function NextClicked() {
        music.track = (music.track + 1) % PLAYLISTS[music.playlist].tracks.length;
        music.elapsed = 0;
        ApplyMusic();
        ScheduleRedraw();
}

function PrevClicked() {
        // Like most players: restart the track first, go back when it just started
        if (music.elapsed > 3) {
                music.elapsed = 0;
        } else {
                var count = PLAYLISTS[music.playlist].tracks.length;
                music.track = (music.track + count - 1) % count;
                music.elapsed = 0;
        }
        ApplyMusic();
        ScheduleRedraw();
}

function PlaylistClicked(caller) {
        music.playlist = parseInt(caller.name.substring(5), 10);
        music.track = 0;
        music.elapsed = 0;
        music.playing = true;
        ApplyMusic();
        ScheduleRedraw();
}

/* ------------------------------------------------------------------ settings */

var SETTINGS_SLIDERS = ["brightness", "volume", "alarm_volume"];
var SETTINGS_SWITCHES = ["wifi", "auto_brightness", "hour24", "night", "button_sounds", "auto_update"];

function ApplySettings() {
        for (var i = 0; i < SETTINGS_SLIDERS.length; i++) {
                var key = SETTINGS_SLIDERS[i];
                SetSliderValue(key, settings[key]);
                SetText(key + "_value", settings[key] + "%");
        }
        for (var s = 0; s < SETTINGS_SWITCHES.length; s++) {
                var toggle = GetElementById("sw_" + SETTINGS_SWITCHES[s]);
                if (toggle) {
                        toggle.switchState = settings[SETTINGS_SWITCHES[s]];
                }
        }
        ApplyWifi();
        ApplyUpdate();
        ApplyTimeZone();
}

function ApplyWifi() {
        var net = wifi.connected >= 0 ? NETWORKS[wifi.connected] : null;

        if (!settings.wifi) {
                SetText("wifi_network_value", "Wi-Fi off");
        } else {
                SetText("wifi_network_value", net ? net.ssid : "Not connected");
        }
        SetText("wifi_ip_value", settings.wifi && net ? net.ip : "-");
        SetText("wifi_signal_value", settings.wifi && net ? SIGNAL_TEXT[net.level] : "-");
}

// Called for every switch, after it changed
function SwitchToggled(caller) {
        var name = caller.name;
        var on = caller.switchState;

        if (name.indexOf("alarm_sw_") === 0) {
                var index = parseInt(name.substring(9), 10);
                ALARMS[index].on = on;
                SetTextColor("alarm_" + index + "_time", on ? TXT : TXT2);
                ApplyAlarms();
                UpdateAlarmBanner();
        } else if (name === "sw_wifi_show") {
                var field = GetElementById("wifi_password");
                if (field) {
                        field.type = on ? "text" : "password";
                }
        } else if (name.indexOf("sw_") === 0) {
                settings[name.substring(3)] = on;
                if (name === "sw_wifi") {
                        ApplyWifi();
                } else if (name === "sw_hour24") {
                        UpdateLocalTime();
                }
        }
}

// Called for every slider, the value is a string
function SliderChanged(caller, value) {
        var key = caller.name === "music_volume" ? "volume" : caller.name;

        settings[key] = parseInt(value, 10);
        SetText(caller.name + "_value", settings[key] + "%");
}

function UpdateClicked() {
        if (upd.state === "idle") {
                upd.state = "checking";
                upd.ticks = 0;
        } else if (upd.state === "available") {
                upd.state = "installing";
                upd.ticks = 0;
        }
        ApplyUpdate();
        ScheduleRedraw();
}

function ApplyUpdate() {
        var status = "Up to date";
        var button = "Check for updates";

        if (upd.state === "checking") {
                status = "Checking...";
                button = "Checking...";
        } else if (upd.state === "available") {
                status = "Version " + upd.available + " available";
                button = "Install update";
        } else if (upd.state === "installing") {
                status = "Installing... " + Math.round(upd.ticks * 2) + "%";
                button = "Installing...";
        }

        SetText("version_value", upd.version);
        SetText("update_status_value", status);
        SetText("update_button", button);

        SetVisible("update_button_progress", upd.state === "installing");
        var bar = GetElementById("update_button_progress");
        if (bar) {
                bar.progressValue = upd.ticks * 2;
        }
}

// The check takes 2.5 s and the installation 5 s
function UpdateTick() {
        if (upd.state === "checking") {
                if (++upd.ticks >= 25) {
                        upd.state = "available";
                }
        } else if (upd.state === "installing") {
                if (++upd.ticks >= 50) {
                        upd.state = "idle";
                        upd.version = upd.available;
                }
        } else {
                return;
        }

        if (screen === "settings") {
                ApplyUpdate();
                ScheduleRedraw();
        }
}

/* ------------------------------------------------------------------ time zone */

// Standard time offsets from UTC in minutes, there is no daylight saving. One row of timezone.xml each
var ZONES = [
        { name: "Honolulu", offset: -600 },
        { name: "Anchorage", offset: -540 },
        { name: "Los Angeles", offset: -480 },
        { name: "Denver", offset: -420 },
        { name: "Chicago", offset: -360 },
        { name: "New York", offset: -300 },
        { name: "Santiago", offset: -240 },
        { name: "Sao Paulo", offset: -180 },
        { name: "UTC", offset: 0 },
        { name: "London", offset: 0 },
        { name: "Berlin", offset: 60 },
        { name: "Helsinki", offset: 120 },
        { name: "Moscow", offset: 180 },
        { name: "Dubai", offset: 240 },
        { name: "Delhi", offset: 330 },
        { name: "Bangkok", offset: 420 },
        { name: "Singapore", offset: 480 },
        { name: "Tokyo", offset: 540 },
        { name: "Sydney", offset: 600 },
        { name: "Auckland", offset: 720 }
];

// UTC+05:30
function utc_text(offset) {
        var magnitude = Math.abs(offset);

        return "UTC" + (offset < 0 ? "\u2212" : "+") + pad2(Math.floor(magnitude / 60)) + ":" + pad2(magnitude % 60);
}

// Time zone and local time rows of the settings
function ApplyTimeZone() {
        var zone = ZONES[settings.zone];

        SetText("timezone_value", zone.name === "UTC" ? "UTC" : zone.name + "  \u00B7  " + utc_text(zone.offset));
        UpdateLocalTime();
}

function UpdateLocalTime() {
        SetText("local_time_value", clock_text(clk_hour, clk_min, true));
}

function ApplyZones() {
        for (var i = 0; i < ZONES.length; i++) {
                SetText("zone_" + i + "_name", ZONES[i].name);
                SetText("zone_" + i + "_sub", utc_text(ZONES[i].offset));
                SetText("zone_" + i + "_state", i === settings.zone ? "Selected" : "");
        }
}

function TimezoneClicked() {
        ShowScreen("timezone");
}

function TimezoneBackClicked() {
        ShowScreen("settings");
}

function ZoneClicked(caller) {
        settings.zone = parseInt(caller.name.substring(5), 10);
        SetUtcOffset(ZONES[settings.zone].offset);
        ApplyZones();
        ScheduleRedraw();
}

/* ------------------------------------------------------------------ Wi-Fi networks */

// The networks the scan finds. There is no radio: the scan only reveals this list, one by one
var NETWORKS = [
        { ssid: "Home-5G", secured: true, level: 3, ip: "192.168.1.42" },
        { ssid: "Home-2.4G", secured: true, level: 3, ip: "192.168.1.43" },
        { ssid: "NETGEAR-47", secured: true, level: 2, ip: "192.168.0.18" },
        { ssid: "Cafe Guest", secured: false, level: 2, ip: "10.20.0.114" },
        { ssid: "TP-Link_9A21", secured: true, level: 1, ip: "192.168.0.101" },
        { ssid: "The Neighbours", secured: true, level: 1, ip: "192.168.2.9" },
        { ssid: "xfinitywifi", secured: false, level: 1, ip: "10.1.10.77" }
];
var SIGNAL_TEXT = ["", "Weak", "Good", "Excellent"];

var SCAN_TICKS = 34;
var CONNECT_TICKS = 20;

var wifi = {
        connected: 0,        // index in NETWORKS, -1 for none
        scanning: false,
        scan_ticks: 0,
        revealed: 0,         // how many networks the scan found so far
        connecting: -1,
        connect_ticks: 0,
        password: "",
        target: -1,          // the network the prompt asks the password of
        prompt_open: false,
        notice: "",
        notice_error: false
};

function ApplyNetworks() {
        for (var i = 0; i < NETWORKS.length; i++) {
                var net = NETWORKS[i];
                var shown = i < wifi.revealed;

                SetVisible("net_row_" + i, shown);
                if (!shown) {
                        continue;
                }
                SetText("net_" + i + "_name", net.ssid);
                SetText("net_" + i + "_sub", (net.secured ? "Secured" : "Open") + "  \u00B7  " + SIGNAL_TEXT[net.level]);
                SetText("net_" + i + "_state", wifi.connected === i ? "Connected" : (wifi.connecting === i ? "Connecting..." : ""));
                SetVisible("net_" + i + "_lock", net.secured);
                for (var level = 1; level <= 3; level++) {
                        SetVisible("net_" + i + "_l" + level, level === net.level);
                }
        }
}

// Sizes the scrolling area to the networks found so far
function LayoutNetworks() {
        var content = 8 + wifi.revealed * 86 + 14;

        var spacer = GetElementById("wifi_spacer");
        if (spacer) {
                spacer.y = content - 2;
        }
        var panel = GetElementById("wifi_scroll");
        if (panel) {
                panel.Refresh();
        }
        scroll_content.wifi = content;
}

function UpdateWifiStatus() {
        var busy = wifi.scanning || wifi.connecting >= 0;
        var text = wifi.notice;
        var progress = 0;

        if (wifi.scanning) {
                text = "Searching for networks...";
                progress = wifi.scan_ticks / SCAN_TICKS * 100;
        } else if (wifi.connecting >= 0) {
                text = "Connecting to " + NETWORKS[wifi.connecting].ssid + "...";
                progress = wifi.connect_ticks / CONNECT_TICKS * 100;
        } else if (text === "") {
                text = wifi.revealed + " networks found";
        }

        SetText("wifi_status", text);
        SetTextColor("wifi_status", !busy && wifi.notice_error ? 0xFFFF5A59 : TXT2);
        SetVisible("wifi_scan_bar", busy);
        var bar = GetElementById("wifi_scan_bar");
        if (bar) {
                bar.progressValue = progress;
        }
}

function StartScan() {
        wifi.scanning = true;
        wifi.scan_ticks = 0;
        wifi.revealed = 0;
        wifi.notice = "";
        wifi.notice_error = false;

        ApplyNetworks();
        LayoutNetworks();
        UpdateWifiStatus();
        ScheduleRedraw();
}

function StartConnect(index, password) {
        wifi.connecting = index;
        wifi.connect_ticks = 0;
        wifi.password = password;
        wifi.notice = "";
        wifi.notice_error = false;

        ApplyNetworks();
        UpdateWifiStatus();
        ScheduleRedraw();
}

// There is no network to join, so passwords are checked against a rule: anything of 8 characters or
// more works, except for the two most common ones, which makes the wrong password case reachable
function password_accepted(password) {
        return password !== "12345678" && password.toLowerCase() !== "password";
}

function FinishConnect() {
        var index = wifi.connecting;
        var net = NETWORKS[index];

        wifi.connecting = -1;
        if (net.secured && !password_accepted(wifi.password)) {
                wifi.notice = "Couldn't join " + net.ssid;
                wifi.notice_error = true;
                if (screen === "wifi") {
                        ApplyNetworks();
                        OpenPrompt(index);
                        SetText("wifi_error", "Incorrect password. Try again.");
                }
        } else {
                wifi.connected = index;
                wifi.notice = "Connected to " + net.ssid;
                wifi.notice_error = false;
        }
        wifi.password = "";
}

// Called every 100 ms
function WifiTick() {
        if (wifi.scanning) {
                wifi.scan_ticks++;

                // A network turns up every 400 ms, after the first 600 ms
                var found = Math.min(NETWORKS.length, Math.max(0, Math.floor((wifi.scan_ticks - 2) / 4)));
                if (found > wifi.revealed) {
                        wifi.revealed = found;
                        if (screen === "wifi") {
                                ApplyNetworks();
                                LayoutNetworks();
                        }
                }
                if (wifi.scan_ticks >= SCAN_TICKS) {
                        wifi.scanning = false;
                }
        } else if (wifi.connecting >= 0) {
                if (++wifi.connect_ticks >= CONNECT_TICKS) {
                        FinishConnect();
                }
        } else {
                return;
        }

        if (screen === "wifi") {
                ApplyNetworks();
                UpdateWifiStatus();
                ScheduleRedraw();
        }
}

function WifiSearchClicked() {
        if (!settings.wifi) {
                settings.wifi = true;
        }
        ShowScreen("wifi");
        StartScan();
}

function WifiScanClicked() {
        if (wifi.connecting < 0) {
                StartScan();
        }
}

function WifiBackClicked() {
        ShowScreen("settings");
}

function NetworkClicked(caller) {
        var index = parseInt(caller.name.substring(4), 10);

        if (wifi.connecting >= 0 || wifi.connected === index) {
                return;
        }
        if (NETWORKS[index].secured) {
                OpenPrompt(index);
        } else {
                StartConnect(index, "");
        }
}

/* The password prompt. Activating its text input pops up the keyboard of the XML layout */

function OpenPrompt(index) {
        wifi.target = index;
        wifi.prompt_open = true;

        SetText("wifi_prompt_ssid", NETWORKS[index].ssid);
        SetText("wifi_error", "");
        var field = GetElementById("wifi_password");
        if (field) {
                field.text = "";
                field.type = "password";
        }
        var show = GetElementById("sw_wifi_show");
        if (show) {
                show.switchState = false;
        }
        SetVisible("wifi_prompt", true);
        SetActiveInput("wifi_password");
        ScheduleRedraw();
}

function ClosePrompt() {
        ClosePopup(); // the keyboard
        wifi.prompt_open = false;
        SetVisible("wifi_prompt", false);
        ScheduleRedraw();
}

function WifiCancelClicked() {
        ClosePrompt();
}

function WifiJoinClicked() {
        var field = GetElementById("wifi_password");
        var password = field ? field.text : "";

        if (password.length < 8) {
                SetText("wifi_error", "A Wi-Fi password has at least 8 characters.");
                ScheduleRedraw();
                return;
        }

        var index = wifi.target;
        ClosePrompt();
        StartConnect(index, password);
}

// The Done key of the keyboard
function KeyboardDone() {
        ClosePopup();
        if (wifi.prompt_open) {
                WifiJoinClicked();
        }
}

/* ------------------------------------------------------------------ main loop */

function SecondTick() {
        MusicSecond();

        if (screen === "digital") {
                UpdateDigital();
        } else if (screen === "analog") {
                UpdateAnalog();
        } else if (screen === "alarms") {
                UpdateAlarmBanner();
        } else if (screen === "settings") {
                UpdateLocalTime();
        }
        // No ScheduleRedraw() here: it keeps the renderer at full speed for a second, so doing it
        // every second would stop it from idling. The idle redraw, 4 times a second, picks the change up.
}

function ClockTick() {
        tick++;

        if (!started) {
                started = true;
                SetUtcOffset(ZONES[settings.zone].offset);
                ShowScreen("digital");
        }

        if (clk_sec !== last_sec) {
                last_sec = clk_sec;
                SecondTick();
        }
        if (screen === "digital") {
                UpdateColon();
        }
        UpdateTick();
        WifiTick();
}

// Keeps the scroll bar thumb in line with the scrolling body
function FrameTick() {
        var view = SCROLL_VIEWS[screen];
        if (!view) {
                return;
        }

        var panel = GetElementById(screen + "_scroll");
        var thumb = GetElementById(screen + "_thumb");
        if (!panel || !thumb) {
                return;
        }

        var track = view.height - 12;
        var content = scroll_content[screen];
        var max_scroll = Math.max(content - view.height, 1);
        var visible = content > view.height;
        var height = Math.max(28, Math.round(track * view.height / content));
        var scroll = Math.min(Math.max(panel.scroll, 0), max_scroll);
        var y = view.top + 4 + Math.round((track - height) * scroll / max_scroll);

        var state = screen + visible + height + ":" + y;
        if (state !== thumb_state) {
                thumb_state = state;
                thumb.visibility = visible;
                thumb.height = height;
                thumb.y = y;
        }
}
