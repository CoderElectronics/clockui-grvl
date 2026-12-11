#include "snoopy_background.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <random>
#include <string>
#include <vector>

#include <grvl/ImageContent.h>

#include "snoopy_sprite.h"

namespace fs = std::filesystem;

namespace {

constexpr int64_t CHANGE_MIN_MS = 55LL * 60 * 1000;
constexpr int64_t CHANGE_MAX_MS = 65LL * 60 * 1000;
constexpr int64_t FADE_MS = 2500;
// The screen was not drawn for this long: it was left and has been shown again
constexpr int64_t AWAY_MS = 600;

fs::path background_dir;
std::atomic<bool> fading { false };

int64_t now_ms()
{
	using namespace std::chrono;

	return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

} /* namespace */

struct SnoopyBackground::State {
	bool started = false;
	bool fade = false;
	int64_t last_draw = 0;
	int64_t next_change = 0;
	int64_t fade_start = 0;

	std::vector<fs::path> all;
	std::vector<fs::path> bag; /* the pictures that have not been shown in this round */
	std::string last_picture;
	std::mt19937 rng { std::random_device {}() };

	std::unique_ptr<grvl::ImageContent> current;
	std::unique_ptr<grvl::ImageContent> next; /* only during a fade */
	std::unique_ptr<grvl::ImageContent> mix;  /* only during a fade */

	fs::path pick()
	{
		if (all.empty()) {
			std::error_code ec;

			for (fs::directory_iterator it(background_dir, ec), end; !ec && it != end; it.increment(ec)) {
				if (it->path().extension() == ".png") {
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
			// the first of a new round is not the one that was shown last
			if (bag.size() > 1 && bag.back().string() == last_picture) {
				std::swap(bag.front(), bag.back());
			}
		}
		fs::path picture = bag.back();

		bag.pop_back();
		last_picture = picture.string();
		return picture;
	}

	/* Opaque XRGB8888, so that drawing it is a copy of rows. Null if there is no such picture. */
	static std::unique_ptr<grvl::ImageContent> load(const fs::path &path)
	{
		if (path.empty()) {
			return nullptr;
		}
		auto image = std::make_unique<grvl::ImageContent>(path.c_str(), grvl::Format::XRGB8888);

		if (image->IsEmpty() || image->GetColorFormat() != grvl::Format::XRGB8888) {
			return nullptr;
		}
		return image;
	}

	void schedule(int64_t now)
	{
		std::uniform_int_distribution<int64_t> wait(CHANGE_MIN_MS, CHANGE_MAX_MS);

		next_change = now + static_cast<int64_t>(wait(rng) / snoopy_time_scale());
	}

	void finish_fade()
	{
		if (fade && next) {
			current = std::move(next);
		}
		next.reset();
		mix.reset();
		fade = false;
		fading = false;
	}

	void release_if_away(int64_t now)
	{
		if (fade && now - last_draw > AWAY_MS) {
			finish_fade();
		}
	}

	void begin_fade()
	{
		auto picture = load(pick());

		schedule(now_ms()); /* also when the picture could not be loaded, so that it is not tried on every frame */
		if (!picture) {
			return;
		}
		if (!current || current->GetWidth() != picture->GetWidth() || current->GetHeight() != picture->GetHeight()) {
			current = std::move(picture); /* nothing to fade from */
			return;
		}
		mix = std::make_unique<grvl::ImageContent>(current->GetWidth(), current->GetHeight(), 1,
							    grvl::Format::XRGB8888);
		if (!mix->GetData()) {
			mix.reset();
			current = std::move(picture);
			return;
		}
		next = std::move(picture);
		fade = true;
		fading = true;
		fade_start = now_ms(); /* after the load, which takes a moment on a slow device */
	}

	/* mix = current * (1 - k / 256) + next * (k / 256). Red and blue are done in one multiplication, as are green. */
	void blend(uint32_t k)
	{
		const size_t count = static_cast<size_t>(current->GetWidth()) * current->GetHeight();
		const uint8_t *a = current->GetData();
		const uint8_t *b = next->GetData();
		uint8_t *o = mix->GetData();
		const uint32_t j = 256 - k;

		for (size_t i = 0; i < count; i++) {
			uint32_t pa, pb;

			std::memcpy(&pa, a + i * 4, 4);
			std::memcpy(&pb, b + i * 4, 4);
			const uint32_t rb = (((pa & 0x00FF00FF) * j + (pb & 0x00FF00FF) * k) >> 8) & 0x00FF00FF;
			const uint32_t g = (((pa & 0x0000FF00) * j + (pb & 0x0000FF00) * k) >> 8) & 0x0000FF00;
			const uint32_t out = 0xFF000000 | rb | g;

			std::memcpy(o + i * 4, &out, 4);
		}
	}

	void update(int64_t now)
	{
		const bool shown_again = started && now - last_draw > AWAY_MS;

		release_if_away(now);
		last_draw = now;

		if (!started) {
			started = true;
			current = load(pick());
			schedule(now);
		} else if (shown_again) {
			// Every time the tab is opened it has another colour. There is nothing to fade from, the
			// last picture was not on the screen.
			auto picture = load(pick());

			if (picture) {
				current = std::move(picture);
			}
			schedule(now);
		}
		if (!fade && now >= next_change) {
			begin_fade();
		}
		if (fade) {
			const double t = static_cast<double>(now_ms() - fade_start) / FADE_MS;

			if (t >= 1.0) {
				finish_fade();
				schedule(now_ms());
			} else {
				const double s = t <= 0.0 ? 0.0 : t * t * (3.0 - 2.0 * t); /* smoothstep */

				blend(static_cast<uint32_t>(s * 256.0));
			}
		}
	}
};

namespace {
std::weak_ptr<SnoopyBackground::State> active_state;
}

SnoopyBackground::SnoopyBackground() : state(std::make_shared<State>())
{
	active_state = state;
}

SnoopyBackground *SnoopyBackground::BuildFromXML(grvl::XmlElement xml)
{
	auto *background = new SnoopyBackground();

	background->InitFromXML(xml);

	return background;
}

void SnoopyBackground::Draw(grvl::Painter &painter, int32_t ParentX, int32_t ParentY)
{
	if (!Visible) {
		return;
	}

	state->update(now_ms());

	const grvl::ImageContent *image = state->mix ? state->mix.get() : state->current.get();

	if (image) {
		painter.DrawImage(ParentX + X, ParentY + Y, image);
	}
	if (state->fade) {
		painter.RequestNextFrame();
	}
}

void snoopy_background_init(const fs::path &dir)
{
	background_dir = dir;
}

bool snoopy_background_fading()
{
	return fading;
}

void snoopy_background_poll()
{
	if (!fading) {
		return;
	}
	if (auto state = active_state.lock()) {
		state->release_if_away(now_ms());
	}
}
