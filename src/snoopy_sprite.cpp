#include "snoopy_sprite.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <string>
#include <vector>

#include <grvl/ImageContent.h>

namespace fs = std::filesystem;

namespace {

constexpr int64_t FIRST_CLIP_DELAY_MS = 1200;
constexpr int64_t PAUSE_MIN_MS = 4LL * 60 * 1000;
constexpr int64_t PAUSE_MAX_MS = 6LL * 60 * 1000;
// The screen was not drawn for this long: it was left and has been shown again
constexpr int64_t AWAY_MS = 600;

fs::path sprite_dir;
std::atomic<bool> playing { false };
std::atomic<bool> tapped { false };

int64_t now_ms()
{
	using namespace std::chrono;

	return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

uint32_t le16(const uint8_t *p)
{
	return p[0] | (p[1] << 8);
}

uint32_t le32(const uint8_t *p)
{
	return p[0] | (p[1] << 8) | (p[2] << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

/*
 * Decodes an LZ4 block (the format of lz4.org, with no frame around it) that holds exactly `cap` bytes.
 * Every read and write is checked, a damaged file makes it return false.
 */
bool lz4_decode(const uint8_t *src, size_t n, uint8_t *dst, size_t cap)
{
	size_t i = 0;
	size_t o = 0;

	while (i < n) {
		const unsigned token = src[i++];
		size_t literals = token >> 4;

		if (literals == 15) {
			unsigned b;
			do {
				if (i >= n) {
					return false;
				}
				b = src[i++];
				literals += b;
			} while (b == 255);
		}
		if (literals > n - i || literals > cap - o) {
			return false;
		}
		std::memcpy(dst + o, src + i, literals);
		i += literals;
		o += literals;
		if (i == n) {
			break; /* the last sequence has literals only */
		}

		if (n - i < 2) {
			return false;
		}
		const size_t offset = le16(src + i);
		i += 2;
		if (offset == 0 || offset > o) {
			return false;
		}

		size_t length = token & 15;
		if (length == 15) {
			unsigned b;
			do {
				if (i >= n) {
					return false;
				}
				b = src[i++];
				length += b;
			} while (b == 255);
		}
		length += 4;
		if (length > cap - o) {
			return false;
		}
		for (size_t k = 0; k < length; k++) { /* may overlap, so a byte at a time */
			dst[o + k] = dst[o + k - offset];
		}
		o += length;
	}
	return o == cap;
}

struct FrameEntry {
	uint32_t offset;
	uint32_t size;
	uint16_t x, y, w, h;
};

} /* namespace */

struct SnoopySprite::State {
	enum Mode { Waiting, Playing };

	Mode mode = Waiting;
	int64_t last_draw = 0;
	int64_t next_start = 0;
	int64_t clip_start = 0;

	std::vector<fs::path> bag; /* the clips that have not been played in this round */
	std::vector<fs::path> all;
	std::string last_clip;
	std::mt19937 rng { std::random_device {}() };

	std::FILE *file = nullptr;
	int fps = 12;
	std::vector<FrameEntry> frames;
	std::vector<uint8_t> packed; /* the compressed frame being read, reused */

	int shown = -1; /* the frame that `image` holds */
	std::unique_ptr<grvl::ImageContent> image;
	int image_x = 0;
	int image_y = 0;

	~State()
	{
		close_clip();
	}

	void close_clip()
	{
		if (file) {
			std::fclose(file);
			file = nullptr;
		}
		frames.clear();
		frames.shrink_to_fit();
		packed.clear();
		packed.shrink_to_fit();
		image.reset();
		shown = -1;
		playing = false;
	}

	/* Called by the main loop. A screen that is left is not drawn, so it can not close its own clip. */
	void release_if_away(int64_t now)
	{
		if (file && now - last_draw > AWAY_MS) {
			close_clip();
			mode = Waiting;
		}
	}

	void schedule(int64_t now, int64_t delay)
	{
		next_start = now + delay;
		mode = Waiting;
	}

	void schedule_random(int64_t now)
	{
		std::uniform_int_distribution<int64_t> pause(PAUSE_MIN_MS, PAUSE_MAX_MS);

		schedule(now, static_cast<int64_t>(pause(rng) / snoopy_time_scale()));
	}

	fs::path pick_clip()
	{
		if (all.empty()) {
			std::error_code ec;

			for (fs::directory_iterator it(sprite_dir, ec), end; !ec && it != end; it.increment(ec)) {
				if (it->path().extension() == ".spr") {
					all.push_back(it->path());
				}
			}
			std::sort(all.begin(), all.end());
		}
		if (all.empty()) {
			return {};
		}
		if (bag.empty()) {
			bag = all;
			std::shuffle(bag.begin(), bag.end(), rng);
			// the first of a new round is not the last of the one before
			if (bag.size() > 1 && bag.back().string() == last_clip) {
				std::swap(bag.front(), bag.back());
			}
		}
		fs::path clip = bag.back();

		bag.pop_back();
		last_clip = clip.string();
		return clip;
	}

	bool open_clip(const fs::path &path)
	{
		close_clip();
		file = std::fopen(path.c_str(), "rb");
		if (!file) {
			return false;
		}

		uint8_t head[12];
		if (std::fread(head, 1, sizeof head, file) != sizeof head || std::memcmp(head, "SPR1", 4) != 0) {
			close_clip();
			return false;
		}
		const uint32_t count = le16(head + 6);
		fps = std::max(1u, le16(head + 8));

		std::vector<uint8_t> table(static_cast<size_t>(count) * 16);
		if (count == 0 || std::fread(table.data(), 1, table.size(), file) != table.size()) {
			close_clip();
			return false;
		}
		frames.resize(count);
		for (uint32_t i = 0; i < count; i++) {
			const uint8_t *p = table.data() + i * 16;

			frames[i] = { le32(p), le32(p + 4), static_cast<uint16_t>(le16(p + 8)), static_cast<uint16_t>(le16(p + 10)),
				      static_cast<uint16_t>(le16(p + 12)), static_cast<uint16_t>(le16(p + 14)) };
		}
		return true;
	}

	/* Makes `image` the frame `index`. A frame that can not be read is shown as empty. */
	void show_frame(int index)
	{
		const FrameEntry &f = frames[index];

		shown = index;
		image.reset();
		if (f.w == 0 || f.h == 0 || f.size == 0) {
			return;
		}

		packed.resize(f.size);
		if (std::fseek(file, f.offset, SEEK_SET) != 0 || std::fread(packed.data(), 1, f.size, file) != f.size) {
			return;
		}

		auto frame = std::make_unique<grvl::ImageContent>(f.w, f.h, 1, grvl::Format::ARGB4444);
		if (!frame->GetData() ||
		    !lz4_decode(packed.data(), packed.size(), frame->GetData(), static_cast<size_t>(f.w) * f.h * 2)) {
			return;
		}
		image = std::move(frame);
		image_x = f.x;
		image_y = f.y;
	}

	void update(int64_t now)
	{
		if (now - last_draw > AWAY_MS) { /* the screen has just been shown */
			close_clip();
			schedule(now, FIRST_CLIP_DELAY_MS);
		}
		last_draw = now;

		// A tap on the clock plays a clip at once, in place of the one that is playing
		const bool asked = tapped.exchange(false);

		if (asked || (mode == Waiting && now >= next_start)) {
			if (asked) {
				close_clip();
			}
			const fs::path clip = pick_clip();

			if (!clip.empty() && open_clip(clip)) {
				mode = Playing;
				clip_start = now;
				playing = true;
			} else {
				schedule_random(now);
			}
		}

		if (mode == Playing) {
			const int64_t index = (now - clip_start) * fps / 1000;

			if (index >= static_cast<int64_t>(frames.size())) {
				close_clip();
				schedule_random(now);
			} else if (index != shown) {
				show_frame(static_cast<int>(index));
			}
		}
	}
};

namespace {
std::weak_ptr<SnoopySprite::State> active_state;
}

SnoopySprite::SnoopySprite() : state(std::make_shared<State>())
{
	active_state = state;
}

SnoopySprite *SnoopySprite::BuildFromXML(grvl::XmlElement xml)
{
	auto *sprite = new SnoopySprite();

	sprite->InitFromXML(xml);

	return sprite;
}

void SnoopySprite::Draw(grvl::Painter &painter, int32_t ParentX, int32_t ParentY)
{
	if (!Visible) {
		return;
	}

	state->update(now_ms());
	if (state->image) {
		painter.DrawImage(ParentX + X + state->image_x, ParentY + Y + state->image_y, state->image.get());
	}
	if (state->mode == State::Playing) {
		painter.RequestNextFrame();
	}
}

void snoopy_sprite_play()
{
	tapped = true;
}

double snoopy_time_scale()
{
	static const double scale = [] {
		const char *env = std::getenv("CLOCKUI_SNOOPY_TIME_SCALE");
		const double value = env ? std::atof(env) : 1.0;

		return value >= 1.0 ? value : 1.0;
	}();

	return scale;
}

void snoopy_sprite_init(const fs::path &dir)
{
	sprite_dir = dir;
}

bool snoopy_sprite_playing()
{
	return playing;
}

void snoopy_sprite_poll()
{
	if (!playing) {
		return;
	}
	if (auto state = active_state.lock()) {
		state->release_if_away(now_ms());
	}
}
