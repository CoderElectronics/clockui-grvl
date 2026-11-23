/*
 * Smart alarm clock UI. All data (alarms, playlists, settings) is fake and lives here,
 * there is no backend behind any of it.
 *
 * main.cpp provides the time as the clk_* globals and calls ClockTick() every 100 ms. It calls
 * FrameTick() on every frame, with the scrolling asked for by the wheel and the keys in scroll_px
 * and the pointer in mouse_x, mouse_y and mouse_down. Sounds are played with PlaySound(), see sound.h.
 */

var ACCENT = 0xFFFF8F3F;
var TXT = 0xFFF2F2F3;
var TXT2 = 0xFF8E8E93;
var TXT3 = 0xFF5A5A5F;
var CHIP_OFF_BG = 0xFF1C1C1F;
var CHIP_ON_BG = 0xFFF2F2F3;
var CHIP_ON_TEXT = 0xFF111113;

var TABS = ["digital", "analog", "alarms", "music", "settings"];
var DAYS_SHORT = ["MON", "TUE", "WED", "THU", "FRI", "SAT", "SUN"];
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

// The sound of each tone is the file with its name in sounds/, made by scripts/gen_sounds.py
var TONES = [
        { name: "Classic", file: "tone_classic" },
        { name: "Chime", file: "tone_chime" },
        { name: "Sunrise", file: "tone_sunrise" },
        { name: "Pulse", file: "tone_pulse" },
        { name: "Marimba", file: "tone_marimba" }
];

// days: Monday to Sunday. An alarm with no days rings once, at the next occurrence of its time.
// tone: index in TONES. There are as many cards in alarms.xml as MAX_ALARMS.
var MAX_ALARMS = 8;
var NAME_LENGTH = 20;
var SNOOZE_MINUTES = 9;
var RING_MAX_TICKS = 3000; // an alarm that is not answered stops after 5 minutes
var ALARMS = [
        { h: 6, m: 45, name: "Weekday wake-up", days: [1, 1, 1, 1, 1, 0, 0], on: true, tone: 0 },
        { h: 8, m: 30, name: "Weekend lie-in", days: [0, 0, 0, 0, 0, 1, 1], on: true, tone: 2 },
        { h: 7, m: 15, name: "Gym", days: [0, 1, 0, 1, 0, 0, 0], on: false, tone: 3 },
        { h: 13, m: 0, name: "Power nap", days: [0, 0, 0, 0, 0, 0, 0], on: false, tone: 1 },
        { h: 22, m: 30, name: "Wind down", days: [1, 1, 1, 1, 1, 1, 1], on: true, tone: 4 }
];

// The music of each playlist is the file with its lowercase name in sounds/, see StartMusic()
var PLAYLISTS = [
  { name: "Relax", art: "relax", desc: "Gentle tunes to start the day" },
  { name: "Jazz", art: "jazz", desc: "Smooth and warm, late evening" },
  { name: "Rain", art: "rain", desc: "Rain on a winder with a slight hint of thunder" },
  { name: "Chimes", art: "chimes", desc: "Peaceful windchimes in the distance" }
];

// file: the sound that is playing or paused, see StartMusic(). finished: the music is at its end, and
// stays there until it is started again. elapsed: the position of a playlist that has no file, which
// is as long as FAKE_MUSIC_LENGTH seconds.
var music = { playlist: 0, elapsed: 0, playing: false, file: null, finished: false };
var FAKE_MUSIC_LENGTH = 180;
// AirPlay mode covers the music page with its own screen and ignores the controls, see AirPlayClicked()
var airplay = false;

// A ringing alarm is shown on the "alarm_ring" screen until it is stopped or snoozed, see StartRinging().
// snooze: the alarm that rings again, or null. last_alarm_minute: the minute RingAlarms() looked at last.
var ring = { active: false, alarm: null, until: 0, return_screen: "alarms" };
var snooze = null;
var last_alarm_minute = -1;
var upd = { state: "idle", ticks: 0, version: "1.4.2", available: "1.5.0" };

// "digital", "analog", "alarms", "alarm_edit", "alarm_ring", "music", "settings", "wifi" or "timezone"
var screen = "digital";
var started = false;
var tick = 0;
var last_sec = -1;

// The scrolling screens: where the scrolling body is, and the height of its content, see gui.xml
var SCROLL_VIEWS = {
        alarms: { top: 96, height: 624 },
        settings: { top: 96, height: 624 },
        wifi: { top: 128, height: 592 },
        timezone: { top: 96, height: 624 }
};
// The bar floats over the bottom of the screen, so the scrolling bodies end with room to scroll the last row clear of it
var BAR_CLEARANCE = 80;
var scroll_content = { alarms: 744 + BAR_CLEARANCE, settings: 2040 + BAR_CLEARANCE, wifi: 120 + BAR_CLEARANCE, timezone: 1582 + BAR_CLEARANCE };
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

function is_once(alarm) {
        return alarm.days.join("").indexOf("1") < 0;
}

// The enabled alarm that rings first, with the number of minutes until then. A snoozed alarm counts too.
function next_alarm() {
        var now = clk_hour * 60 + clk_min;
        var best = null;

        if (snooze) {
                var wait = (snooze.h * 60 + snooze.m - now + 1440) % 1440;
                if (wait > 0) {
                        best = { alarm: snooze, minutes: wait };
                }
        }
        for (var i = 0; i < ALARMS.length; i++) {
                var alarm = ALARMS[i];
                if (!alarm.on) {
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
        // grvl checks that every widget of a screen is inside it when the screen opens, and the bar of the screen
        // that is left may be part of the way down when it is, which is outside. Put it back where it is valid.
        var left_bar = GetElementById("tabbar");
        if (left_bar) {
                left_bar.y = BAR_SHOWN_Y;
        }

        screen = name;
        thumb_state = "";
        SetActiveScreen(name, 0);
        ShowTab(name === "wifi" || name === "timezone" ? "settings" : (name === "alarm_edit" || name === "alarm_ring" ? "alarms" : name));

        if (name === "digital") {
                UpdateDigital();
        } else if (name === "analog") {
                UpdateAnalog();
        } else if (name === "alarms") {
                LayoutAlarms();
                ApplyAlarms();
                UpdateAlarmBanner();
        } else if (name === "alarm_edit") {
                ApplyEditor();
        } else if (name === "alarm_ring") {
                UpdateRing();
        } else if (name === "music") {
                SetSliderValue("music_volume", settings.volume);
                SetText("music_volume_value", settings.volume + "%");
                ApplyAirplay();
                ApplyMusic();
        } else if (name === "settings") {
                WifiInfo();
                ApplySettings();
        } else if (name === "wifi") {
                ApplyNetworks();
                LayoutNetworks();
                UpdateWifiStatus();
        } else if (name === "timezone") {
                ApplyZones();
        }
        ApplyBar(); // most screens have a tab bar of their own
        ScheduleRedraw();
}

// The soft tick of a tap, unless it is switched off in the settings
function Click() {
        if (settings.button_sounds) {
                PlaySound("click", settings.volume);
        }
}

function TabClicked(caller) {
        Click();
        nav.hide_at = tick + BAR_PICKED_TICKS; // the bar has done its job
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
        var bottom = 112 + Math.max(ALARMS.length - 1, 0) * 124 + 112;

        SetVisible("alarms_empty", ALARMS.length === 0);
        SetVisible("alarm_new", ALARMS.length < MAX_ALARMS);

        var spacer = GetElementById("alarms_spacer");
        if (spacer) {
                spacer.y = bottom + 22 + BAR_CLEARANCE;
        }
        var panel = GetElementById("alarms_scroll");
        if (panel) {
                panel.Refresh();
        }
        scroll_content.alarms = bottom + 24 + BAR_CLEARANCE;
}

function ApplyAlarms() {
        for (var i = 0; i < MAX_ALARMS; i++) {
                var shown = i < ALARMS.length;

                SetVisible("alarm_" + i, shown);
                if (!shown) {
                        continue;
                }
                var alarm = ALARMS[i];
                var once = is_once(alarm);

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
        Click();
        OpenAlarmEditor(-1);
}

// A tap on an alarm card, except for its switch, opens the alarm in the editor
function AlarmClicked(caller) {
        Click();
        OpenAlarmEditor(parseInt(caller.name.substring(11), 10));
}

/* ------------------------------------------------------------------ alarm editor */

var DAYS_LONG = ["Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"];
var ON_ACCENT_TEXT = 0xFF1A0F05;
var DANGER = 0xFFFF5A59;

// The arrows of the time. x, y, w and h are where they are on the screen, see alarm_edit.xml. Holding one repeats it.
var STEP_BUTTONS = {
        ae_hour_up: { x: 180, y: 156, w: 100, h: 44, field: "h", dir: 1 },
        ae_hour_down: { x: 180, y: 256, w: 100, h: 44, field: "h", dir: -1 },
        ae_min_up: { x: 440, y: 156, w: 100, h: 44, field: "m", dir: 1 },
        ae_min_down: { x: 440, y: 256, w: 100, h: 44, field: "m", dir: -1 }
};
var HOLD_TICKS = 5;

// index: the alarm that is edited, -1 for a new one. hold: for how many ticks an arrow is held down.
// repeated: the hold has stepped, so the click that ends it is not another step.
var edit = { index: -1, h: 7, m: 0, name: "", days: [0, 0, 0, 0, 0, 0, 0], tone: 0, confirm: false, hold: 0, hold_key: "", repeated: false };

// "Once", "Every day", "Weekdays", "Weekends" or "Mon, Wed"
function days_text(days) {
        var code = days.join("");
        var names = [];

        if (code === "0000000") {
                return "Once";
        } else if (code === "1111111") {
                return "Every day";
        } else if (code === "1111100") {
                return "Weekdays";
        } else if (code === "0000011") {
                return "Weekends";
        }
        for (var d = 0; d < 7; d++) {
                if (days[d]) {
                        names.push(DAYS_LONG[d]);
                }
        }
        return names.join(", ");
}

function OpenAlarmEditor(index) {
        edit.index = index;
        edit.confirm = false;
        edit.hold = 0;
        edit.repeated = false;
        if (index >= 0) {
                var alarm = ALARMS[index];

                edit.h = alarm.h;
                edit.m = alarm.m;
                edit.name = alarm.name;
                edit.days = alarm.days.slice();
                edit.tone = alarm.tone;
        } else {
                edit.h = 7;
                edit.m = 0;
                edit.name = "";
                edit.days = [0, 0, 0, 0, 0, 0, 0];
                edit.tone = 0;
        }

        ShowScreen("alarm_edit");
        var field = GetElementById("ae_name");
        if (field) {
                field.text = edit.name;
        }
}

function ApplyEditor() {
        var hour = edit.h;

        if (!settings.hour24) {
                hour = hour % 12 === 0 ? 12 : hour % 12;
        }
        SetText("ae_title", edit.index < 0 ? "New alarm" : "Edit alarm");
        SetText("ae_hour", pad2(hour));
        SetText("ae_minute", pad2(edit.m));
        SetVisible("ae_ampm", !settings.hour24);
        SetText("ae_ampm", edit.h < 12 ? "AM" : "PM");

        SetText("ae_repeat_summary", days_text(edit.days));
        for (var d = 0; d < 7; d++) {
                var day = GetElementById("ae_day_" + d);
                if (day) {
                        day.backgroundColor = edit.days[d] ? ACCENT : CHIP_OFF_BG;
                        day.textColor = edit.days[d] ? ON_ACCENT_TEXT : TXT;
                }
        }
        for (var t = 0; t < TONES.length; t++) {
                var chip = GetElementById("ae_tone_" + t);
                if (chip) {
                        chip.backgroundColor = t === edit.tone ? CHIP_ON_BG : CHIP_OFF_BG;
                        chip.textColor = t === edit.tone ? CHIP_ON_TEXT : TXT;
                }
        }

        SetVisible("ae_delete", edit.index >= 0);
        SetText("ae_delete", edit.confirm ? "Tap again to delete" : "Delete alarm");
        var remove = GetElementById("ae_delete");
        if (remove) {
                remove.backgroundColor = edit.confirm ? DANGER : CHIP_OFF_BG;
                remove.textColor = edit.confirm ? ON_ACCENT_TEXT : DANGER;
        }
}

function StepEditor(field, dir) {
        if (field === "m") {
                edit.m = (edit.m + dir + 60) % 60;
        } else if (settings.hour24) {
                edit.h = (edit.h + dir + 24) % 24;
        } else {
                // The hour goes round within AM or PM, which AM/PM changes
                var base = edit.h >= 12 ? 12 : 0;

                edit.h = base + ((edit.h % 12) + dir + 12) % 12;
        }
        ApplyEditor();
        ScheduleRedraw();
}

function EditStepClicked(caller) {
        var step = STEP_BUTTONS[caller.name];

        if (edit.repeated) {
                edit.repeated = false;
                return;
        }
        Click();
        StepEditor(step.field, step.dir);
}

function EditAmPmClicked() {
        Click();
        edit.h = (edit.h + 12) % 24;
        ApplyEditor();
        ScheduleRedraw();
}

// Called every 100 ms: an arrow that is held down steps on every tick, after a short wait
function EditorTick() {
        var key = "";

        if (screen === "alarm_edit" && mouse_down) {
                for (var name in STEP_BUTTONS) {
                        var b = STEP_BUTTONS[name];

                        if (mouse_x >= b.x && mouse_x < b.x + b.w && mouse_y >= b.y && mouse_y < b.y + b.h) {
                                key = name;
                        }
                }
        }
        if (key === "") {
                edit.hold = 0;
                edit.hold_key = "";
                if (!mouse_down) {
                        edit.repeated = false;
                }
                return;
        }
        if (key !== edit.hold_key) {
                edit.hold_key = key;
                edit.hold = 0;
        }
        if (++edit.hold >= HOLD_TICKS) {
                edit.repeated = true;
                StepEditor(STEP_BUTTONS[key].field, STEP_BUTTONS[key].dir);
        }
}

function EditDayClicked(caller) {
        var day = parseInt(caller.name.substring(7), 10);

        Click();
        edit.days[day] = edit.days[day] ? 0 : 1;
        ApplyEditor();
        ScheduleRedraw();
}

function StopTonePreview() {
        for (var i = 0; i < TONES.length; i++) {
                StopSound(TONES[i].file);
        }
}

// Choosing a tone plays it
function EditToneClicked(caller) {
        edit.tone = parseInt(caller.name.substring(8), 10);
        StopTonePreview();
        PlaySound(TONES[edit.tone].file, settings.alarm_volume);
        ApplyEditor();
        ScheduleRedraw();
}

function EditCancelClicked() {
        Click();
        StopTonePreview();
        ClosePopup(); // the keyboard
        ShowScreen("alarms");
}

function EditSaveClicked() {
        var field = GetElementById("ae_name");
        var name = field ? field.text : edit.name;

        Click();
        StopTonePreview();
        ClosePopup();

        name = name.replace(/^\s+|\s+$/g, "").substring(0, NAME_LENGTH);
        if (name === "") {
                name = "Alarm";
        }
        var alarm = { h: edit.h, m: edit.m, name: name, days: edit.days.slice(), on: true, tone: edit.tone };

        if (edit.index >= 0) {
                ALARMS[edit.index] = alarm;
        } else if (ALARMS.length < MAX_ALARMS) {
                ALARMS.push(alarm);
        }
        MarkConfigDirty();
        ShowScreen("alarms");

        if (edit.index < 0) {
                var panel = GetElementById("alarms_scroll");
                if (panel) {
                        panel.scroll = 100000; // to the new alarm
                }
        }
}

// The first tap asks, the second one removes the alarm
function EditDeleteClicked() {
        Click();
        if (edit.index < 0) {
                return;
        }
        if (!edit.confirm) {
                edit.confirm = true;
                ApplyEditor();
                ScheduleRedraw();
                return;
        }
        ALARMS.splice(edit.index, 1);
        MarkConfigDirty();
        StopTonePreview();
        ClosePopup();
        ShowScreen("alarms");
}

/* ------------------------------------------------------------------ ringing alarm */

function StartRinging(alarm) {
        if (ring.active) {
                return;
        }
        ring.active = true;
        ring.alarm = alarm;
        ring.until = tick + RING_MAX_TICKS;
        ring.return_screen = screen === "alarm_edit" || screen === "alarm_ring" ? "alarms" : screen;

        // Whatever is in the way of the alarm goes: the keyboard, the preview of a tone and the music
        if (wifi.prompt_open) {
                ClosePrompt();
        } else {
                ClosePopup();
        }
        StopTonePreview();
        if (music.playing) {
                music.playing = false;
                if (music.file) {
                        FadeOutSound(music.file, 800);
                }
        }

        PlaySound(TONES[alarm.tone].file, settings.alarm_volume);
        ShowScreen("alarm_ring");
}

// The alarm goes on ringing until it is stopped, so the tone is played again whenever it is over
function RingTick() {
        if (!ring.active) {
                return;
        }
        if (tick >= ring.until) {
                StopRinging(false);
        } else if (SoundAtEnd(TONES[ring.alarm.tone].file)) {
                PlaySound(TONES[ring.alarm.tone].file, settings.alarm_volume);
        }
        if (screen === "alarm_ring") {
                UpdateRing();
        }
}

function UpdateRing() {
        SetText("ring_time", clock_text(clk_hour, clk_min, true));
        SetText("ring_name", ring.alarm ? ring.alarm.name : "");
        SetText("ring_snooze", "Snooze " + SNOOZE_MINUTES + " min");
}

function StopRinging(snoozed) {
        if (!ring.active) {
                return;
        }
        StopSound(TONES[ring.alarm.tone].file);
        ring.active = false;
        if (snoozed) {
                var at = (clk_hour * 60 + clk_min + SNOOZE_MINUTES) % 1440;

                snooze = { h: Math.floor(at / 60), m: at % 60, name: ring.alarm.name, days: [0, 0, 0, 0, 0, 0, 0], tone: ring.alarm.tone };
        }
        ShowScreen(ring.return_screen);
}

function RingStopClicked() {
        StopRinging(false);
}

function RingSnoozeClicked() {
        StopRinging(true);
}

/* ------------------------------------------------------------------ music */

function time_text(seconds) {
        return Math.floor(seconds / 60) + ":" + pad2(seconds % 60);
}

function ApplyMusic() {
        SetText("music_name", PLAYLISTS[music.playlist].name);
        SetText("music_desc", PLAYLISTS[music.playlist].desc);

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
        var length = MusicLength();
        var position = Math.min(MusicPosition(), length);

        SetText("music_elapsed", time_text(Math.floor(position)));
        SetText("music_length", time_text(Math.round(length)));

        // The bar is left alone while a finger is dragging it
        var bar = GetElementById("music_progress");
        if (bar && !(mouse_down && mouse_y > 448 && mouse_y < 500)) {
                bar.value = position / length * 100;
        }
}

// Called when the progress bar is moved. Setting the bar from the position calls this as well, which is
// skipped because it asks for the place that the music is at already.
function SeekChanged(caller) {
        var length = MusicLength();

        if (airplay) {
                UpdateMusicProgress();
                return;
        }
        var target = Math.min(Math.max(caller.value, 0), 100) / 100 * length;
        if (Math.abs(target - MusicPosition()) < 0.5) {
                return;
        }
        target = Math.min(target, Math.max(length - 0.5, 0));
        MusicSeek(target);
        music.finished = false;
        SetText("music_elapsed", time_text(Math.floor(target)));
        ScheduleRedraw();
}

function MusicSecond() {
        if (!music.playing) {
                return;
        }

        if (MusicHasFile()) {
                if (SoundAtEnd(MusicFile())) {
                        FinishMusic();
                }
        } else if (++music.elapsed >= FAKE_MUSIC_LENGTH) {
                FinishMusic();
        }
        if (screen === "music") {
                ApplyMusic();
        }
}

/*
 * The music of a playlist is the file with its name in sounds/: relax.mp3 for Relax, then
 * jazz.mp3, rain.mp3 and chimes.mp3. The length of the file and the position in it drive the progress
 * bar. A playlist without a file is timed by its first track instead, and is silent.
 */
var MUSIC_FADE_MS = 2500;

function MusicFile() {
        return PLAYLISTS[music.playlist].name.toLowerCase();
}

function MusicHasFile() {
        return SoundLength(MusicFile()) > 0;
}

function MusicLength() {
        return MusicHasFile() ? SoundLength(MusicFile()) : FAKE_MUSIC_LENGTH;
}

function MusicPosition() {
        if (music.finished) {
                return MusicLength();
        }
        return MusicHasFile() ? SoundPosition(MusicFile()) : music.elapsed;
}

function MusicSeek(seconds) {
        if (MusicHasFile()) {
                SeekSound(MusicFile(), seconds);
        }
        music.elapsed = seconds;
}

// Fades in over `fade` ms, or starts at once for 0. Carries on where it was, unless it was finished or `restart`.
function StartMusic(fade, restart) {
        var file = MusicFile();

        if (music.file && music.file !== file) {
                StopSound(music.file);
        }
        music.file = file;
        if (restart || music.finished) {
                MusicSeek(0);
                music.finished = false;
        }
        FadeInSound(file, fade, settings.volume);
}

// The music stops at its end, until play is pressed
function FinishMusic() {
        music.playing = false;
        music.finished = true;
        if (music.file) {
                StopSound(music.file);
        }
        ScheduleRedraw();
}

var AIRPLAY_FADE_MS = 1200;

function ApplyAirplay() {
        var button = GetElementById("airplay_button");

        if (button) {
                button.backgroundColor = airplay ? ACCENT : 0xFF000000;
                button.textColor = airplay ? 0xFF1A0F05 : TXT;
                button.activeTextColor = airplay ? 0xFF1A0F05 : TXT2;
                button.borderColor = airplay ? ACCENT : 0xFF26262A;
        }
        SetVisible("airplay_screen", airplay);
        SetVisible("airplay_hint", airplay);
}

// AirPlay takes the speakers: the music fades out and stops, and the AirPlay screen covers the page
function AirPlayClicked() {
        Click();
        airplay = !airplay;
        if (airplay) {
                if (music.playing) {
                        music.playing = false;
                        if (music.file) {
                                FadeOutSound(music.file, AIRPLAY_FADE_MS);
                        }
                }
                AirPlayEnable();
        } else {
                AirPlayDisable();
        }
        ApplyAirplay();
        ApplyMusic();
        ScheduleRedraw();
}

function PlayPauseClicked() {
        if (airplay) {
                return;
        }
        Click();
        music.playing = !music.playing;
        if (music.playing) {
                StartMusic(0, false); // a press takes effect at once
        } else if (music.file) {
                StopSound(music.file);
        }
        ApplyMusic();
        ScheduleRedraw();
}

// Skip to the end
function NextClicked() {
        if (airplay) {
                return;
        }
        Click();
        FinishMusic();
        ApplyMusic();
}

// Skip to the start
function PrevClicked() {
        if (airplay) {
                return;
        }
        Click();
        MusicSeek(0);
        music.finished = false;
        ApplyMusic();
        ScheduleRedraw();
}

function PlaylistClicked(caller) {
        if (airplay) {
                return;
        }
        Click();
        music.playlist = parseInt(caller.name.substring(5), 10);
        music.playing = true;
        StartMusic(MUSIC_FADE_MS, true);
        ApplyMusic();
        ScheduleRedraw();
}

/* ------------------------------------------------------------------ settings */

var SETTINGS_SLIDERS = ["brightness", "volume", "alarm_volume"];
var SETTINGS_SWITCHES = ["wifi", "auto_brightness", "hour24", "night", "button_sounds", "auto_update"];

var SHUTDOWN_CONFIRM_TICKS = 40; // 4 s
var shutdown_confirm_until = -1;

function ApplyShutdownButton() {
        var armed = shutdown_confirm_until >= 0;
        var button = GetElementById("shutdown_button");

        SetText("shutdown_button", armed ? "Tap again to shut down" : "Shut down");
        if (button) {
                button.backgroundColor = armed ? DANGER : CHIP_OFF_BG;
                button.textColor = armed ? ON_ACCENT_TEXT : DANGER;
        }
}

// The first tap asks, and the question goes away after a few seconds. The second tap ends the program: the
// config is saved and AirPlay is stopped first, then the shutdown command of platform.json is run, see
// platform.h.
function ShutdownClicked() {
        Click();
        if (shutdown_confirm_until < 0) {
                shutdown_confirm_until = tick + SHUTDOWN_CONFIRM_TICKS;
                ApplyShutdownButton();
                ScheduleRedraw();
                return;
        }
        shutdown_confirm_until = -1;
        ShutdownDevice();
}

function ShutdownTick() {
        if (shutdown_confirm_until >= 0 && tick >= shutdown_confirm_until) {
                shutdown_confirm_until = -1;
                if (screen === "settings") {
                        ApplyShutdownButton();
                        ScheduleRedraw();
                }
        }
}

function ApplySettings() {
        shutdown_confirm_until = -1;
        ApplyShutdownButton();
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
        Click();
        var name = caller.name;
        var on = caller.switchState;

        if (name.indexOf("alarm_sw_") === 0) {
                var index = parseInt(name.substring(9), 10);
                if (ALARMS[index].on !== on) {
                        MarkConfigDirty();
                }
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
                // The Wi-Fi switch is not kept
                if (name !== "sw_wifi" && settings[name.substring(3)] !== on) {
                        MarkConfigDirty();
                }
                settings[name.substring(3)] = on;
                if (name === "sw_wifi") {
                        if (UseNetworkManager()) {
                                NetworkSetWifi(on);
                                wifi.waiting = true;
                                if (!on) {
                                        wifi.connected = -1;
                                }
                        }
                        ApplyWifi();
                } else if (name === "sw_hour24") {
                        UpdateLocalTime();
                }
        }
}

function SetSliderValue(id, value) {
        GetElementById(id).value = value;
}

// Called for every slider
function SliderChanged(caller) {
        if (airplay && caller.name === "music_volume") {
                SetSliderValue("music_volume", settings.volume);
                return;
        }
        var key = caller.name === "music_volume" ? "volume" : caller.name;

        if (settings[key] !== Math.round(caller.value)) {
                MarkConfigDirty();
                if (key === "brightness") {
                        SetBrightness(Math.round(caller.value));
                }
        }
        settings[key] = Math.round(caller.value);
        if (key === "volume" && music.file) {
                SetSoundVolume(music.file, settings.volume);
        }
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
        MarkConfigDirty();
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
        notice_error: false,
        connect_ssid: "",    // the network that is being joined, by name: the list can change meanwhile
        waiting: false       // a job of the NetworkManager backend runs that the page does not show
};

// With NetworkManager (platform.json, see network.h) the networks are the real ones, and this list
// starts empty. Without it the simulated list above is used.
var NM_MAX_NETWORKS = 7; // the rows of wifi.xml

function UseNetworkManager() {
        return NetworkAvailable();
}

if (UseNetworkManager()) {
        NETWORKS = [];
        wifi.connected = -1;
}

// Takes the networks of a NetworkState() result
function LoadNetworks(state) {
        NETWORKS = [];
        wifi.connected = -1;
        for (var i = 0; i < state.networks.length && i < NM_MAX_NETWORKS; i++) {
                var net = state.networks[i];

                if (net.connected && state.connected) {
                        net.ip = state.connected.ip;
                        wifi.connected = i;
                }
                NETWORKS.push(net);
        }
        // The connection is shown even when it is not among the rows
        if (wifi.connected < 0 && state.connected && settings.wifi) {
                state.connected.ip = state.connected.ip || "-";
                NETWORKS.push(state.connected);
                wifi.connected = NETWORKS.length - 1;
        }
        wifi.revealed = NETWORKS.length;
}

// Reads the connection without a new scan, for the details of the settings
function WifiInfo() {
        if (UseNetworkManager() && settings.wifi && !wifi.scanning && wifi.connecting < 0) {
                NetworkRefresh(false);
                wifi.waiting = true;
        }
}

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
        var content = 8 + wifi.revealed * 86 + 14 + BAR_CLEARANCE;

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
                progress = UseNetworkManager() ? (wifi.scan_ticks * 4) % 100 : wifi.scan_ticks / SCAN_TICKS * 100;
        } else if (wifi.connecting >= 0) {
                text = "Connecting to " + wifi.connect_ssid + "...";
                progress = UseNetworkManager() ? (wifi.connect_ticks * 4) % 100 : wifi.connect_ticks / CONNECT_TICKS * 100;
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
        wifi.notice = "";
        wifi.notice_error = false;
        if (UseNetworkManager()) {
                // The list stays until the new one is there
                NetworkRefresh(true);
        } else {
                wifi.revealed = 0;
        }

        ApplyNetworks();
        LayoutNetworks();
        UpdateWifiStatus();
        ScheduleRedraw();
}

function StartConnect(index, password) {
        wifi.connecting = index;
        wifi.connect_ticks = 0;
        wifi.connect_ssid = NETWORKS[index].ssid;
        wifi.password = password;
        if (UseNetworkManager()) {
                NetworkConnect(wifi.connect_ssid, password);
        }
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

// The part of WifiTick() with NetworkManager: waits for the job of the backend, then takes its result
function WifiTickReal() {
        if (!wifi.scanning && wifi.connecting < 0 && !wifi.waiting) {
                return;
        }
        wifi.scan_ticks++;
        wifi.connect_ticks++;

        var state = JSON.parse(NetworkState());
        if (!state.busy) {
                var index = wifi.connecting;
                var ssid = wifi.connect_ssid;

                LoadNetworks(state);
                wifi.scanning = false;
                wifi.waiting = false;
                wifi.connecting = -1;

                if (index >= 0 && state.error) {
                        wifi.notice = "Couldn't join " + ssid;
                        wifi.notice_error = true;
                        if (screen === "wifi" && wifi.password !== "") {
                                // Most likely the password: ask again
                                for (var i = 0; i < NETWORKS.length; i++) {
                                        if (NETWORKS[i].ssid === ssid) {
                                                OpenPrompt(i);
                                                SetText("wifi_error", "Couldn't join. Check the password.");
                                        }
                                }
                        }
                } else if (index >= 0) {
                        wifi.notice = "Connected to " + ssid;
                        wifi.notice_error = false;
                } else if (state.error) {
                        wifi.notice = state.error;
                        wifi.notice_error = true;
                }
                wifi.password = "";
                ApplyWifi();
        }

        if (screen === "wifi") {
                ApplyNetworks();
                LayoutNetworks();
                UpdateWifiStatus();
                ScheduleRedraw();
        } else if (screen === "settings") {
                ApplyWifi();
                ScheduleRedraw();
        }
}

// Called every 100 ms
function WifiTick() {
        if (UseNetworkManager()) {
                WifiTickReal();
                return;
        }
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
        var radio_was_off = !settings.wifi;
        if (radio_was_off) {
                settings.wifi = true;
                if (UseNetworkManager()) {
                        NetworkSetWifi(true);
                        wifi.waiting = true;
                }
        }
        ShowScreen("wifi");
        if (!(radio_was_off && UseNetworkManager())) {
                StartScan(); // after the radio is on, "Scan again" does it
        }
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

/* ------------------------------------------------------------------ config file */

/*
 * The alarms and the settings are kept in a JSON file, see config.h. The Wi-Fi switch and the networks are
 * not kept. A change is saved a second after the last one, so that dragging a slider does not write the file
 * over and over, and when the program ends, see ConfigFlush(). A file that is not right is not trusted:
 * every value is checked, and the one that is wrong keeps its default.
 */
var CONFIG_VERSION = 1;
var CONFIG_SAVE_TICKS = 10;
var CONFIG_PERCENT = ["brightness", "volume", "alarm_volume"];
var CONFIG_FLAGS = ["auto_brightness", "hour24", "night", "button_sounds", "auto_update"];
var config_dirty_at = -1;

function MarkConfigDirty() {
        config_dirty_at = tick;
}

function number_in(value, low, high, fallback) {
        return typeof value === "number" && value >= low && value <= high ? Math.round(value) : fallback;
}

function flag_or(value, fallback) {
        return typeof value === "boolean" ? value : fallback;
}

// An alarm of the file, or null when it is not one
function alarm_from_config(item) {
        if (!item || typeof item !== "object" || typeof item.name !== "string" || !(item.days instanceof Array) ||
            item.days.length !== 7) {
                return null;
        }
        var days = [];
        for (var d = 0; d < 7; d++) {
                days.push(item.days[d] ? 1 : 0);
        }
        return {
                h: number_in(item.h, 0, 23, 7),
                m: number_in(item.m, 0, 59, 0),
                name: item.name.substring(0, NAME_LENGTH),
                days: days,
                on: flag_or(item.on, true),
                tone: number_in(item.tone, 0, TONES.length - 1, 0)
        };
}

function LoadConfigFile() {
        var text = ReadConfigFile();
        var data;

        if (text === "") {
                return;
        }
        try {
                data = JSON.parse(text);
        } catch (e) {
                return;
        }

        var saved = data.settings;
        if (saved && typeof saved === "object") {
                for (var i = 0; i < CONFIG_PERCENT.length; i++) {
                        settings[CONFIG_PERCENT[i]] = number_in(saved[CONFIG_PERCENT[i]], 0, 100, settings[CONFIG_PERCENT[i]]);
                }
                for (var f = 0; f < CONFIG_FLAGS.length; f++) {
                        settings[CONFIG_FLAGS[f]] = flag_or(saved[CONFIG_FLAGS[f]], settings[CONFIG_FLAGS[f]]);
                }
                settings.zone = number_in(saved.zone, 0, ZONES.length - 1, settings.zone);
        }

        // Also an empty list: all alarms were removed
        if (data.alarms instanceof Array) {
                var alarms = [];

                for (var a = 0; a < data.alarms.length && alarms.length < MAX_ALARMS; a++) {
                        var alarm = alarm_from_config(data.alarms[a]);
                        if (alarm) {
                                alarms.push(alarm);
                        }
                }
                ALARMS = alarms;
        }
}

function SaveConfigFile() {
        var saved = {};

        for (var i = 0; i < CONFIG_PERCENT.length; i++) {
                saved[CONFIG_PERCENT[i]] = settings[CONFIG_PERCENT[i]];
        }
        for (var f = 0; f < CONFIG_FLAGS.length; f++) {
                saved[CONFIG_FLAGS[f]] = settings[CONFIG_FLAGS[f]];
        }
        saved.zone = settings.zone;

        var alarms = [];
        for (var a = 0; a < ALARMS.length; a++) {
                alarms.push({ h: ALARMS[a].h, m: ALARMS[a].m, name: ALARMS[a].name, days: ALARMS[a].days, on: ALARMS[a].on, tone: ALARMS[a].tone });
        }
        config_dirty_at = -1;
        WriteConfigFile(JSON.stringify({ version: CONFIG_VERSION, settings: saved, alarms: alarms }));
}

function ConfigTick() {
        if (config_dirty_at >= 0 && tick - config_dirty_at >= CONFIG_SAVE_TICKS) {
                SaveConfigFile();
        }
}

// Called by main.cpp when the program ends
function ConfigFlush() {
        if (config_dirty_at >= 0) {
                SaveConfigFile();
        }
}

/* ------------------------------------------------------------------ main loop */

function minute_stamp() {
        return clk_wday * 1440 + clk_hour * 60 + clk_min;
}

// Rings the alarms that are due, once in the minute they are set to. An alarm without days rings once and
// switches itself off. Of the alarms of the same minute one rings, which is also what a snooze does.
function RingAlarms() {
        var rang = false;

        if (minute_stamp() === last_alarm_minute) {
                return;
        }
        last_alarm_minute = minute_stamp();

        if (snooze && snooze.h === clk_hour && snooze.m === clk_min) {
                var again = snooze;

                snooze = null;
                StartRinging(again);
                rang = true;
        }
        for (var i = 0; i < ALARMS.length; i++) {
                var alarm = ALARMS[i];
                var once = is_once(alarm);

                if (!alarm.on || alarm.h !== clk_hour || alarm.m !== clk_min || (!once && !alarm.days[clk_wday])) {
                        continue;
                }
                if (once) {
                        alarm.on = false;
                        MarkConfigDirty();
                }
                if (!rang) {
                        StartRinging(alarm);
                        rang = true;
                }
        }
}

function SecondTick() {
        RingAlarms();
        RingTick();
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
                LoadConfigFile();
                SetBrightness(settings.brightness); // the display is as bright as it was left
                SetUtcOffset(ZONES[settings.zone].offset);
                last_alarm_minute = minute_stamp(); // an alarm of the minute the clock starts in has been missed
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
        EditorTick();
        ConfigTick();
        ShutdownTick();
}

/* ------------------------------------------------------------------ tab bar */

/*
 * The tab bar floats at the bottom and slides away when it is not in use. Drag up from the bottom
 * edge, or tap there, to bring it back. It goes again after a few seconds without a touch on it.
 */
var BAR_SHOWN_Y = 648;
var BAR_HIDDEN_Y = 722;
var BAR_EDGE_Y = 680;        // a press below this, off the bar, picks the bar up
var BAR_GRAB = 24;           // how far above the finger the top of the bar is
var BAR_HIDE_TICKS = 30;     // 3 s
var BAR_PICKED_TICKS = 12;   // after a tab was chosen
var nav = { y: BAR_HIDDEN_Y, target: BAR_HIDDEN_Y, dragging: false, was_down: false, hide_at: 0, applied: -1 };

// Puts the bar of the active screen where it is
function ApplyBar() {
        var panel = GetElementById("tabbar");
        var handle = GetElementById("bar_handle");
        var y = Math.round(nav.y);

        nav.applied = y; // also on a screen without a bar, so that BarTick() does not ask for redraws
        if (!panel) {
                return;
        }
        // Off the screen is not a valid place for a widget, so a hidden bar waits where it is shown
        panel.y = y < BAR_HIDDEN_Y ? y : BAR_SHOWN_Y;
        panel.visibility = y < BAR_HIDDEN_Y;
        if (handle) {
                handle.visibility = y >= BAR_HIDDEN_Y;
        }
        nav.applied = y;
}

function BarTick() {
        var down = mouse_down !== 0;
        var pressed = down && !nav.was_down;

        nav.was_down = down;

        // The editor and the ringing alarm have no bar, and the keyboard of the editor covers its place
        if (pressed && !wifi.prompt_open && screen !== "alarm_edit" && screen !== "alarm_ring" &&
            mouse_y >= BAR_EDGE_Y && nav.y > mouse_y) {
                nav.dragging = true;
        }

        if (nav.dragging) {
                if (down) {
                        nav.y = Math.min(BAR_HIDDEN_Y, Math.max(BAR_SHOWN_Y, mouse_y - BAR_GRAB));
                } else {
                        nav.dragging = false;
                        nav.target = nav.y < BAR_HIDDEN_Y - BAR_GRAB ? BAR_SHOWN_Y : BAR_HIDDEN_Y;
                        nav.hide_at = tick + BAR_HIDE_TICKS;
                }
        } else {
                if (down && mouse_y >= nav.y) {
                        nav.hide_at = tick + BAR_HIDE_TICKS; // in use
                }
                if (nav.target === BAR_SHOWN_Y && tick >= nav.hide_at) {
                        nav.target = BAR_HIDDEN_Y;
                }
                nav.y += (nav.target - nav.y) * 0.3;
                if (Math.abs(nav.target - nav.y) < 1) {
                        nav.y = nav.target;
                }
        }

        if (Math.round(nav.y) !== nav.applied) {
                ApplyBar();
                ScheduleRedraw();
        }
}

// Scrolls the scrolling body, and keeps the scroll bar thumb in line with it
function FrameTick() {
        BarTick();

        var view = SCROLL_VIEWS[screen];
        if (!view) {
                return;
        }

        var panel = GetElementById(screen + "_scroll");
        var thumb = GetElementById(screen + "_thumb");
        if (!panel || !thumb) {
                return;
        }

        if (scroll_px !== 0) {
                panel.scroll = panel.scroll + scroll_px;
                ScheduleRedraw();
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
