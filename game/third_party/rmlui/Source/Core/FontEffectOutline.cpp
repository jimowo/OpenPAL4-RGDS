#include "FontEffectOutline.h"
#ifdef PAL4_RGDS_OUTLINE
	#include <algorithm>
	#include <array>
	#include <cstring>
#endif
#include "../../Include/RmlUi/Core/PropertyDefinition.h"

namespace Rml {

FontEffectOutline::FontEffectOutline()
{
	width = 0;
	SetLayer(Layer::Back);
}

FontEffectOutline::~FontEffectOutline() {}

bool FontEffectOutline::HasUniqueTexture() const
{
	return true;
}

bool FontEffectOutline::Initialise(int _width)
{
	if (_width <= 0)
		return false;

	width = _width;

	filter.Initialise(width, FilterOperation::Dilation);
	for (int x = -width; x <= width; ++x)
	{
		for (int y = -width; y <= width; ++y)
		{
			float weight = 1;

			float distance = Math::SquareRoot(float(x * x + y * y));
			if (distance > width)
			{
				weight = (width + 1) - distance;
				weight = Math::Max(weight, 0.0f);
			}

			filter[x + width][y + width] = weight;
		}
	}

	return true;
}

bool FontEffectOutline::GetGlyphMetrics(Vector2i& origin, Vector2i& dimensions, const FontGlyph& /*glyph*/) const
{
	if (dimensions.x * dimensions.y > 0)
	{
		origin.x -= width;
		origin.y -= width;

		dimensions.x += 2 * width;
		dimensions.y += 2 * width;

		return true;
	}

	return false;
}

void FontEffectOutline::GenerateGlyphTexture(byte* destination_data, const Vector2i destination_dimensions, int destination_stride,
	const FontGlyph& glyph) const
{
#ifdef PAL4_RGDS_OUTLINE
	// The radius-one kernel has five unit weights and four equal diagonal weights.
	// Take the maximum before scaling so the original float-to-byte rounding is preserved.
	const int w = glyph.bitmap_dimensions.x, h = glyph.bitmap_dimensions.y;
	if (width == 1 && glyph.color_format == ColorFormat::A8 && w > 0 && h > 0 && w <= 64 && h <= 64 &&
		destination_dimensions == Vector2i(w + 2, h + 2))
	{
		static const auto diagonal = [] {
			std::array<byte, 256> values{};
			const float weight = 2.f - Math::SquareRoot(2.f);
			for (int i = 0; i < 256; ++i)
				values[i] = byte(float(i) * weight);
			return values;
		}();
		byte padded[68 * 68];
		const int pitch = w + 4;
		std::memset(padded, 0, pitch * (h + 4));
		for (int y = 0; y < h; ++y)
			std::memcpy(padded + (y + 2) * pitch + 2, glyph.bitmap_data + y * w, w);
		for (int y = 0; y < h + 2; ++y)
		{
			const byte* a = padded + y * pitch;
			const byte* b = a + pitch;
			const byte* c = b + pitch;
			byte* out = destination_data + y * destination_stride;
			for (int x = 0; x < w + 2; ++x)
			{
				const byte corner = std::max(std::max(a[x], a[x + 2]), std::max(c[x], c[x + 2]));
				const byte cross = std::max(std::max(a[x + 1], c[x + 1]), std::max(b[x], b[x + 2]));
				out[4 * x + 3] = std::max(std::max(cross, b[x + 1]), diagonal[corner]);
			}
		}
		FillColorValuesFromAlpha(destination_data, destination_dimensions, destination_stride);
		return;
	}
#endif
	filter.Run(destination_data, destination_dimensions, destination_stride, ColorFormat::RGBA8, glyph.bitmap_data, glyph.bitmap_dimensions,
		Vector2i(width), glyph.color_format);

	FillColorValuesFromAlpha(destination_data, destination_dimensions, destination_stride);
}

FontEffectOutlineInstancer::FontEffectOutlineInstancer() : id_width(PropertyId::Invalid), id_color(PropertyId::Invalid)
{
	id_width = RegisterProperty("width", "1px", true).AddParser("length").GetId();
	id_color = RegisterProperty("color", "white", false).AddParser("color").GetId();
	RegisterShorthand("font-effect", "width, color", ShorthandType::FallThrough);
}

FontEffectOutlineInstancer::~FontEffectOutlineInstancer() {}

SharedPtr<FontEffect> FontEffectOutlineInstancer::InstanceFontEffect(const String& /*name*/, const PropertyDictionary& properties)
{
	float width = properties.GetProperty(id_width)->Get<float>();
	Colourb color = properties.GetProperty(id_color)->Get<Colourb>();

	auto font_effect = MakeShared<FontEffectOutline>();
	if (font_effect->Initialise(int(width)))
	{
		font_effect->SetColour(color);
		return font_effect;
	}

	return nullptr;
}

} // namespace Rml
