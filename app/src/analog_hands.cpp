#include "analog_hands.h"

#include <cmath>

#include "wall_clock.h"

namespace {

constexpr float PI = 3.14159265f;
constexpr uint32_t HAND_COLOR = 0xFFF2F2F3;
constexpr uint32_t ACCENT_COLOR = 0xFFFF8F3F;
constexpr uint32_t CAP_HOLE_COLOR = 0xFF050506;

struct Vec {
	float x;
	float y;
};

/*
 * A hand is a capsule: a bar with round ends, from `back` to `front`. It is drawn by scanlines.
 * Each scanline of the shape is one interval, which is filled with a fast span fill, and
 * the partly covered pixels at the two ends of the interval are blended in with
 * DrawAntialiasedPixel(). Scanning along the major axis keeps the edges steep to the
 * scanlines, so the anti-aliasing is good at every angle.
 */

/* Intersection of the capsule a-b with the line v = vc, in the (u, v) coordinates */
bool capsule_span(Vec a, Vec b, float r, float vc, float *lo, float *hi)
{
	bool found = false;
	float min_u = 0.0f;
	float max_u = 0.0f;

	auto add = [&](float u0, float u1) {
		if (!found) {
			min_u = u0;
			max_u = u1;
			found = true;
		} else {
			min_u = fminf(min_u, u0);
			max_u = fmaxf(max_u, u1);
		}
	};
	auto disc = [&](Vec c) {
		const float dv = vc - c.y;
		if (fabsf(dv) <= r) {
			const float half = sqrtf(r * r - dv * dv);
			add(c.x - half, c.x + half);
		}
	};

	disc(a);
	disc(b);

	const float len = hypotf(b.x - a.x, b.y - a.y);
	if (len > 1e-4f) {
		const float du = (b.x - a.x) / len;
		const float dv = (b.y - a.y) / len;
		/* Both constraints are of the form lo <= k * u + c <= hi */
		float u_lo = -1e9f;
		float u_hi = 1e9f;
		bool inside = true;
		auto limit = [&](float k, float c, float lo_v, float hi_v) {
			if (fabsf(k) < 1e-6f) {
				inside = inside && c >= lo_v && c <= hi_v;
				return;
			}
			float x0 = (lo_v - c) / k;
			float x1 = (hi_v - c) / k;
			if (x0 > x1) {
				const float t = x0;
				x0 = x1;
				x1 = t;
			}
			u_lo = fmaxf(u_lo, x0);
			u_hi = fminf(u_hi, x1);
		};

		/* Distance from the line a-b is dv * (u - a.x) ... as the normal is (-dv, du) */
		limit(-dv, (vc - a.y) * du + dv * a.x, -r, r);
		/* Position along the line a-b */
		limit(du, (vc - a.y) * dv - du * a.x, 0.0f, len);

		if (inside && u_lo <= u_hi) {
			add(u_lo, u_hi);
		}
	}

	*lo = min_u;
	*hi = max_u;
	return found;
}

void draw_capsule(const grvl::Painter &painter, Vec a, Vec b, float r, uint32_t color)
{
	/* Scan rows when the shape is taller than wide, columns otherwise */
	const bool rows = fabsf(b.y - a.y) >= fabsf(b.x - a.x);

	/* (u, v): u runs along the scanline, v is the scanline */
	const Vec au = rows ? a : Vec { a.y, a.x };
	const Vec bu = rows ? b : Vec { b.y, b.x };

	const int v_first = static_cast<int>(floorf(fminf(au.y, bu.y) - r));
	const int v_last = static_cast<int>(ceilf(fmaxf(au.y, bu.y) + r));

	for (int v = v_first; v <= v_last; v++) {
		float lo;
		float hi;

		if (v < 0 || !capsule_span(au, bu, r, v + 0.5f, &lo, &hi)) {
			continue;
		}

		const int first_full = static_cast<int>(ceilf(lo));
		const int end_full = static_cast<int>(floorf(hi));

		if (end_full > first_full) {
			if (rows) {
				painter.DrawHLine(first_full, v, end_full - first_full, color);
			} else {
				painter.DrawVLine(v, first_full, end_full - first_full, color);
			}
		}

		/*
		 * The partial pixel before the span has the coverage 1 - frac(lo), which is the
		 * weight a sample at lo puts on it. The partial pixel after the span has the coverage
		 * frac(hi), the weight of a sample at (pixel - 1) + coverage. Both samples put the
		 * remaining weight on a neighbour that the span fill covers already.
		 */
		const float lo_frac = lo - floorf(lo);
		const float hi_frac = hi - floorf(hi);

		if (lo_frac > 0.01f && floorf(lo) < first_full) {
			rows ? painter.DrawAntialiasedPixel(lo, static_cast<float>(v), color)
			     : painter.DrawAntialiasedPixel(static_cast<float>(v), lo, color);
		}
		if (hi_frac > 0.01f && floorf(hi) >= end_full) {
			const float pos = floorf(hi) - 1.0f + hi_frac;

			rows ? painter.DrawAntialiasedPixel(pos, static_cast<float>(v), color)
			     : painter.DrawAntialiasedPixel(static_cast<float>(v), pos, color);
		}
	}
}

/* Distance from the centre to the border of a rectangle of half sizes hw x hh, along dir */
float reach(Vec dir, float hw, float hh)
{
	const float tx = fabsf(dir.x) > 1e-4f ? hw / fabsf(dir.x) : 1e9f;
	const float ty = fabsf(dir.y) > 1e-4f ? hh / fabsf(dir.y) : 1e9f;

	return fminf(tx, ty);
}

/*
 * A hand sticks out of the pivot by `tail` at the back. At the front it reaches the border of
 * the face, less `inset`: the face is not round, so the hands get longer towards the sides.
 */
void draw_hand(const grvl::Painter &painter, Vec center, float half_w, float half_h, float angle_deg,
	       float inset, float tail, float half_width, uint32_t color)
{
	const float a = angle_deg * PI / 180.0f;
	const Vec dir = { sinf(a), -cosf(a) };
	const float length = reach(dir, half_w - inset, half_h - inset);

	draw_capsule(painter, { center.x - dir.x * tail, center.y - dir.y * tail },
		     { center.x + dir.x * length, center.y + dir.y * length }, half_width, color);
}

} /* namespace */

AnalogHands *AnalogHands::BuildFromXML(grvl::XmlElement xml)
{
	auto *hands = new AnalogHands();

	hands->InitFromXML(xml);

	return hands;
}

void AnalogHands::Draw(grvl::Painter &painter, int32_t ParentX, int32_t ParentY)
{
	if (!Visible || Width <= 0 || Height <= 0) {
		return;
	}

	const Vec center = { ParentX + X + Width / 2.0f, ParentY + Y + Height / 2.0f };
	const double seconds_of_day = wall_clock_seconds_of_day();

	const float second = fmod(seconds_of_day, 60.0);
	const float minute = fmod(seconds_of_day / 60.0, 60.0);
	const float hour = fmod(seconds_of_day / 3600.0, 12.0);

	const float half_w = Width / 2.0f;
	const float half_h = Height / 2.0f;

	draw_hand(painter, center, half_w, half_h, hour * 30.0f, 190.0f, 34.0f, 8.5f, HAND_COLOR);
	draw_hand(painter, center, half_w, half_h, minute * 6.0f, 100.0f, 40.0f, 5.5f, HAND_COLOR);
	draw_hand(painter, center, half_w, half_h, second * 6.0f, 38.0f, 62.0f, 1.8f, ACCENT_COLOR);

	draw_capsule(painter, center, center, 14.0f, ACCENT_COLOR);
	draw_capsule(painter, center, center, 5.0f, CAP_HOLE_COLOR);

	/* The second hand sweeps, so keep the frames coming when the UI is otherwise idle */
	painter.RequestNextFrame();
}
