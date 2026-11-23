#include "sound.h"

#include <algorithm>
#include <cstdio>
#include <map>
#include <memory>
#include <string>

#include <miniaudio.h>

#include <grvl/JSEngine.h>

namespace fs = std::filesystem;

namespace {

struct SoundDeleter {
	void operator()(ma_sound *sound) const
	{
		ma_sound_uninit(sound);
		delete sound;
	}
};

ma_engine engine;
bool engine_ready;
std::map<std::string, std::unique_ptr<ma_sound, SoundDeleter>> sounds;

/* The sound that the first argument of the JavaScript function names */
ma_sound *sound_arg(duk_context *ctx)
{
	const auto it = sounds.find(duk_to_string(ctx, 0));

	return it == sounds.end() ? nullptr : it->second.get();
}

duk_ret_t js_play_sound(duk_context *ctx)
{
	ma_sound *sound = sound_arg(ctx);
	const int args = duk_get_top(ctx);

	if (sound) {
		ma_sound_set_volume(sound, args > 1 ? static_cast<float>(duk_to_number(ctx, 1)) / 100.0f : 1.0f);
		ma_sound_seek_to_pcm_frame(sound, 0);
		ma_sound_set_fade_in_milliseconds(sound, 1.0f, 1.0f, 1);
		ma_sound_set_stop_time_in_pcm_frames(sound, ~static_cast<ma_uint64>(0));
		ma_sound_start(sound); /* returns at once, the audio thread plays it */
	}
	return 0;
}

/*
 * Starts a sound at zero volume and brings it up to `volume` over `ms` milliseconds, or at `volume` right away
 * when `ms` is 0. A sound that was stopped in the middle carries on from there, which makes this a resume as well.
 */
duk_ret_t js_fade_in_sound(duk_context *ctx)
{
	ma_sound *sound = sound_arg(ctx);
	const int args = duk_get_top(ctx);

	if (sound) {
		ma_sound_set_volume(sound, args > 2 ? static_cast<float>(duk_to_number(ctx, 2)) / 100.0f : 1.0f);
		if (ma_sound_at_end(sound)) {
			ma_sound_seek_to_pcm_frame(sound, 0);
		}
		const ma_uint64 ms = static_cast<ma_uint64>(std::max(0.0, duk_to_number(ctx, 1)));

		/* The one millisecond fade from 1 to 1 cancels a fade that is still going on */
		ma_sound_set_fade_in_milliseconds(sound, ms ? 0.0f : 1.0f, 1.0f, ms ? ms : 1);
		ma_sound_set_stop_time_in_pcm_frames(sound, ~static_cast<ma_uint64>(0)); /* cancels a FadeOutSound */
		ma_sound_start(sound);
	}
	return 0;
}

/* Brings a sound down to silence over `ms` milliseconds and stops it there, so that it can be resumed */
duk_ret_t js_fade_out_sound(duk_context *ctx)
{
	if (ma_sound *sound = sound_arg(ctx)) {
		const ma_uint64 ms = static_cast<ma_uint64>(std::max(1.0, duk_to_number(ctx, 1)));

		ma_sound_set_stop_time_with_fade_in_milliseconds(sound, ma_engine_get_time_in_milliseconds(&engine) + ms,
								 ms);
	}
	return 0;
}

// SoundLength(name) is in seconds, and 0 for a name without a sound
duk_ret_t js_sound_length(duk_context *ctx)
{
	float length = 0.0f;

	if (ma_sound *sound = sound_arg(ctx)) {
		ma_sound_get_length_in_seconds(sound, &length);
	}
	duk_push_number(ctx, length);
	return 1;
}

duk_ret_t js_sound_position(duk_context *ctx)
{
	float position = 0.0f;

	if (ma_sound *sound = sound_arg(ctx)) {
		ma_sound_get_cursor_in_seconds(sound, &position);
	}
	duk_push_number(ctx, position);
	return 1;
}

// True once a sound has played to its end
duk_ret_t js_sound_at_end(duk_context *ctx)
{
	ma_sound *sound = sound_arg(ctx);

	duk_push_boolean(ctx, sound && ma_sound_at_end(sound));
	return 1;
}

duk_ret_t js_seek_sound(duk_context *ctx)
{
	if (ma_sound *sound = sound_arg(ctx)) {
		ma_sound_seek_to_second(sound, static_cast<float>(duk_to_number(ctx, 1)));
	}
	return 0;
}

duk_ret_t js_set_sound_volume(duk_context *ctx)
{
	if (ma_sound *sound = sound_arg(ctx)) {
		ma_sound_set_volume(sound, static_cast<float>(duk_to_number(ctx, 1)) / 100.0f);
	}
	return 0;
}

duk_ret_t js_stop_sound(duk_context *ctx)
{
	if (ma_sound *sound = sound_arg(ctx)) {
		ma_sound_stop(sound);
	}
	return 0;
}

} /* namespace */

void sound_init(const fs::path &dir)
{
	engine_ready = ma_engine_init(nullptr, &engine) == MA_SUCCESS;
	if (!engine_ready) {
		std::fprintf(stderr, "No audio device, the sound is off\n");
	}

	/* Every sound is opened up front, so that it starts without a delay */
	if (engine_ready && fs::is_directory(dir)) {
		for (const auto &entry : fs::directory_iterator(dir)) {
			std::unique_ptr<ma_sound, SoundDeleter> sound { new ma_sound };
			const std::string ext = entry.path().extension().string();

			/* An effect is small, so it is decoded now. Music is long, so it is streamed while it plays. */
			const bool effect = ext == ".wav";
			const bool music = ext == ".mp3" || ext == ".flac";

			if ((effect || music) &&
			    ma_sound_init_from_file(&engine, entry.path().c_str(),
						    effect ? MA_SOUND_FLAG_DECODE : MA_SOUND_FLAG_STREAM, nullptr, nullptr,
						    sound.get()) == MA_SUCCESS) {
				float length = 0.0f;

				ma_sound_get_length_in_seconds(sound.get(), &length);
				if (music && length <= 0.0f) {
					/* An mp3 that was encoded to a pipe has a header that claims zero frames */
					std::fprintf(stderr,
						     "%s has no length, the UI will time it as a fake track. Rewrite its header "
						     "with: ffmpeg -i in.mp3 -c copy -map_metadata -1 out.mp3\n",
						     entry.path().filename().c_str());
				}
				sounds[entry.path().stem().string()] = std::move(sound);
			} else {
				delete sound.release(); /* never initialized, so it must not be uninitialized */
			}
		}
	}

	grvl::JSEngine::AddGlobalFunction("PlaySound", js_play_sound, DUK_VARARGS);
	grvl::JSEngine::AddGlobalFunction("FadeInSound", js_fade_in_sound, DUK_VARARGS);
	grvl::JSEngine::AddGlobalFunction("FadeOutSound", js_fade_out_sound, 2);
	grvl::JSEngine::AddGlobalFunction("SetSoundVolume", js_set_sound_volume, 2);
	grvl::JSEngine::AddGlobalFunction("SoundLength", js_sound_length, 1);
	grvl::JSEngine::AddGlobalFunction("SoundPosition", js_sound_position, 1);
	grvl::JSEngine::AddGlobalFunction("SoundAtEnd", js_sound_at_end, 1);
	grvl::JSEngine::AddGlobalFunction("SeekSound", js_seek_sound, 2);
	grvl::JSEngine::AddGlobalFunction("StopSound", js_stop_sound, 1);
}

void sound_shutdown()
{
	sounds.clear();
	if (engine_ready) {
		ma_engine_uninit(&engine);
		engine_ready = false;
	}
}
