#include "round_widgets.h"

#include <cmath>

#include <grvl/JSEngine.h>
#include <grvl/Manager.h>

namespace {

/* A bar, rounded at both ends. A bar can not be rounder than a half circle of its own height. */
void fill_round_bar(const grvl::Painter &painter, int32_t x, int32_t y, int32_t width, int32_t height,
		    uint32_t color)
{
	if (width <= 0 || height <= 0 || (color & 0xFF000000) == 0) {
		return;
	}

	painter.FillRoundRectangle(x, y, width, height, color, fminf(height, width) / 2.0f);
}

} /* namespace */

RoundProgressBar *RoundProgressBar::BuildFromXML(grvl::XmlElement xml)
{
	auto *bar = new RoundProgressBar();

	bar->InitFromXML(xml);
	bar->SetForegroundColor(xml.Attribute("progressBarColor").ElseStyle().ParseColor().GetOr(COLOR_ARGB8888_WHITE));

	return bar;
}

void RoundProgressBar::Draw(grvl::Painter &painter, int32_t ParentRenderX, int32_t ParentRenderY)
{
	if (!Visible || Width <= 0 || Height <= 0) {
		return;
	}

	const int32_t x = ParentRenderX + X;
	const int32_t y = ParentRenderY + Y;

	fill_round_bar(painter, x, y, Width, Height, BackgroundColor);
	fill_round_bar(painter, x, y, static_cast<int32_t>(Width * (ProgressValue / 100.0f)), Height, ForegroundColor);
}

/* The same as grvl::Slider::BuildFromXML(), which can only make a plain Slider */
RoundSlider *RoundSlider::BuildFromXML(grvl::XmlElement xml)
{
	grvl::Manager &man = grvl::Manager::GetInstance();
	auto *result = new RoundSlider();

	result->InitFromXML(xml);

	result->SetFrameColor(xml.Attribute("frameColor").ElseStyle().ParseColor().GetOr(COLOR_ARGB8888_TRANSPARENT));
	result->SetSelectedFrameColor(
		xml.Attribute("selectedFrameColor").ElseStyle().ParseColor().GetOr(result->GetFrameColor()));
	result->SetBarColor(xml.Attribute("barColor").ElseStyle().ParseColor().GetOr(COLOR_ARGB8888_WHITE));
	result->SetActiveBarColor(
		xml.Attribute("activeBarColor").ElseStyle().ParseColor().GetOr(result->GetBarColor()));
	result->SetScrollColor(xml.Attribute("scrollColor").ElseStyle().ParseColor().GetOr(COLOR_ARGB8888_BLUE));
	result->SetActiveScrollColor(
		xml.Attribute("activeScrollColor").ElseStyle().ParseColor().GetOr(result->GetScrollColor()));

	result->SetValueRange(xml.Attribute("minValue").ElseStyle().Parse<uint32_t>().GetOr(0),
			      xml.Attribute("maxValue").ElseStyle().Parse<uint32_t>().GetOr(100));

	result->SetKeepBoundaries(xml.Attribute("keepBoundaries").ElseStyle().Parse<bool>().GetOr(false));

	const SliderScaleType type = xml.Attribute("type").ElseStyle().ParseEnum(SLIDER_SCALE_TYPE_ENUM).GetOr(
		SliderScaleType::CONTINUOUS);
	if (type == SliderScaleType::DISCRETE) {
		result->SetDivision(xml.Attribute("division").ElseStyle().Parse<uint32_t>().GetOr(1));
	}
	result->SetSliderType(type);

	result->SetTextFont(man.GetFontPointer(xml.Attribute("font").ElseStyle().GetOr("normal")));

	if (auto image = xml.Attribute("image").ElseStyle()) {
		const std::string id = image.Get();

		result->SetScrollImage(grvl::Image());
		man.BindImageContentToImage(id.c_str(), result->GetScrollImagePointer());
	}

	result->SetOnValueChangeEvent(
		man.GetOrCreateCallback(xml.Attribute("onValueChange").ParseCallback().GetOr({})));

	return result;
}

void RoundSlider::Draw(grvl::Painter &painter, int32_t ParentRenderX, int32_t ParentRenderY)
{
	if (!Visible || Width <= 0 || Height <= 0) {
		return;
	}

	if (ScaleType != SliderScaleType::CONTINUOUS || Width <= Height || ScrollImage.IsEmpty()) {
		Slider::Draw(painter, ParentRenderX, ParentRenderY);
		return;
	}

	const int32_t x = ParentRenderX + X;
	const int32_t y = ParentRenderY + Y;

	fill_round_bar(painter, x, y, Width, Height, BarColor);
	fill_round_bar(painter, x, y, static_cast<int32_t>(Width * Position), Height, ActiveBarColor);

	if (KeepBoundaries) { /* the knob stays inside the slider */
		ScrollImage.SetPosition((Width - ScrollImage.GetWidth()) * Position,
					(Height / 2) - (ScrollImage.GetWidth() / 2));
	} else {
		ScrollImage.SetPosition(Width * Position - ScrollImage.GetWidth() / 2,
					(Height / 2) - (ScrollImage.GetWidth() / 2));
	}
	ScrollImage.Draw(painter, x, y);
}

void RoundSlider::PopulateJavaScriptObject(grvl::JSObjectBuilder &builder)
{
	/* The slider the JavaScript object `this` stands for */
	static auto self = [](duk_context *ctx) {
		duk_push_this(ctx);
		duk_get_prop_string(ctx, -1, grvl::JSEngine::C_OBJECT_POINTER_KEY);
		return static_cast<RoundSlider *>(duk_to_pointer(ctx, -1));
	};

	Slider::PopulateJavaScriptObject(builder);
	builder.AddProperty(
		"value",
		[](duk_context *ctx) -> duk_ret_t {
			duk_push_number(ctx, self(ctx)->GetValue());
			return 1;
		},
		[](duk_context *ctx) -> duk_ret_t {
			self(ctx)->SetValue(duk_to_number(ctx, 0));
			return 0;
		});
}
