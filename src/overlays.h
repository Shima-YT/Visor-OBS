// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#ifdef _WIN32
#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#else
#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CoreGraphics.h>
#include <CoreText/CoreText.h>
#endif
#include <algorithm>
#include <cstdint>
#include <array>
#include <cstdio>
#include <deque>
#include <string>
#include <vector>

struct OverlayPosition {
	bool enabled = false;
	int x = 0;
	int y = 0;
	int corner = 2;
	int scale = 100;
	bool background = true;
};
using OverlaySettings = std::array<OverlayPosition, 3>;

// Source-over blend of a premultiplied BGRA overlay onto the frame.
inline void blend_overlay(uint8_t *pixels, int width, const uint8_t *surface,
			  int x, int y, int dw, int dh)
{
	for (int row = 0; row < dh; ++row) {
		auto *target = pixels + (static_cast<size_t>(y + row) * width + x) * 4;
		const auto *source = surface + static_cast<size_t>(row) * dw * 4;
		for (int col = 0; col < dw; ++col, target += 4, source += 4) {
			const unsigned alpha = source[3];
			if (!alpha) continue;
			const unsigned retained = (target[3] * (255 - alpha) + 127) / 255;
			const unsigned combined = alpha + retained;
			for (int channel = 0; channel < 3; ++channel)
				target[channel] = static_cast<uint8_t>(
					(source[channel] * 255 + target[channel] * retained + combined / 2) / combined);
			target[3] = static_cast<uint8_t>(combined);
		}
	}
}

#ifdef _WIN32
class OverlayPainter {
	ULONG_PTR token = 0;
	std::vector<uint8_t> surface;

	static void label(Gdiplus::Graphics &canvas, const wchar_t *text, float x, float y, float size)
	{
		using namespace Gdiplus;
		FontFamily family(L"Segoe UI");
		GraphicsPath glyphs;
		glyphs.AddString(text, -1, &family, FontStyleRegular, size, PointF(x, y),
				 StringFormat::GenericTypographic());
		Pen outline(Color(255, 0, 0, 0), 2.0f);
		outline.SetLineJoin(LineJoinRound);
		SolidBrush fill(Color(255, 235, 242, 250));
		canvas.DrawPath(&outline, &glyphs);
		canvas.FillPath(&fill, &glyphs);
	}

public:
	OverlayPainter()
	{
		Gdiplus::GdiplusStartupInput input;
		if (Gdiplus::GdiplusStartup(&token, &input, nullptr) != Gdiplus::Ok)
			token = 0;
	}
	~OverlayPainter()
	{
		if (token) Gdiplus::GdiplusShutdown(token);
	}

	void draw(uint8_t *pixels, int width, int height, const OverlaySettings &settings,
		  bool connected, double bitrate, double fps, const std::deque<double> &times)
	{
		using namespace Gdiplus;
		if (!token) return;
		for (int i = 0; i < 3; ++i) {
			const auto &position = settings[i];
			if (!position.enabled || (!connected && i != 2)) continue;
			const int w = i == 1 ? 160 : i == 0 ? 174 : 24;
			const int h = i == 1 ? 59 : 25;
			const float scale = position.scale / 100.0f;
			const int dw = std::clamp(static_cast<int>(w * scale), 1, width);
			const int dh = std::clamp(static_cast<int>(h * scale), 1, height);
			const int inset_x = std::min(position.x, width - dw);
			const int inset_y = std::min(position.y, height - dh);
			const int x = (position.corner & 1) ? width - dw - inset_x : inset_x;
			const int y = (position.corner & 2) ? height - dh - inset_y : inset_y;

			surface.assign(static_cast<size_t>(dw) * dh * 4, 0);
			{
				Bitmap bitmap(dw, dh, dw * 4, PixelFormat32bppPARGB, surface.data());
				Graphics canvas(&bitmap);
				canvas.SetSmoothingMode(SmoothingModeAntiAlias);
				canvas.SetPixelOffsetMode(PixelOffsetModeHalf);
				if (position.background) canvas.Clear(Color(255, 21, 27, 36));
				wchar_t text[64]{};
				if (i == 0) {
					swprintf_s(text, L"%.1f FPS   %.2f Mbps", fps, bitrate);
					label(canvas, text, 6 * scale, 4 * scale, 12 * scale);
				} else if (i == 1) {
					swprintf_s(text, L"Frame time  %.1f ms", times.empty() ? 0.0 : times.back());
					label(canvas, text, 6 * scale, 2 * scale, 12 * scale);
					if (times.size() >= 2) {
						std::array<PointF, 60> points{};
						int sample = 0;
						for (double ms : times) {
							const float gx = 5.0f + sample * (w - 10.0f) / 59.0f;
							const float gy = h - 4.0f - static_cast<float>(
								std::clamp(ms / 100., 0., 1.) * (h - 23));
							points[sample++] = PointF(gx * scale, gy * scale);
						}
						Pen outline(Color(255, 0, 0, 0), 2.0f + scale);
						Pen line(Color(255, 102, 211, 255), scale);
						canvas.DrawLines(&outline, points.data(), sample);
						canvas.DrawLines(&line, points.data(), sample);
					}
				} else {
					const Color color = connected ? Color(255, 45, 216, 113) : Color(255, 255, 79, 86);
					SolidBrush fill(color);
					SolidBrush outline(Color(255, 0, 0, 0));
					const float diameter = 11 * scale;
					const float left = 7 * scale;
					const float top = 7 * scale;
					canvas.FillEllipse(&outline, left - 1, top - 1, diameter + 2, diameter + 2);
					canvas.FillEllipse(&fill, left, top, diameter, diameter);
				}
				canvas.Flush(FlushIntentionSync);
			}
			for (int row = 0; row < dh; ++row) {
				auto *target = pixels + (static_cast<size_t>(y + row) * width + x) * 4;
				const auto *source = surface.data() + static_cast<size_t>(row) * dw * 4;
				for (int col = 0; col < dw; ++col, target += 4, source += 4) {
					const unsigned alpha = source[3];
					if (!alpha) continue;
					const unsigned retained = (target[3] * (255 - alpha) + 127) / 255;
					const unsigned combined = alpha + retained;
					for (int channel = 0; channel < 3; ++channel)
						target[channel] = static_cast<uint8_t>(
							(source[channel] * 255 + target[channel] * retained + combined / 2) / combined);
					target[3] = static_cast<uint8_t>(combined);
				}
			}
		}
	}
};
#endif // _WIN32

#ifndef _WIN32
// CoreGraphics/CoreText painter. Draws into premultiplied BGRA surfaces with a
// top-left origin, matching the layout of the Windows GDI+ painter.
extern "C" void *objc_autoreleasePoolPush(void);
extern "C" void objc_autoreleasePoolPop(void *);

class OverlayPainter {
	// The worker is a plain thread, so nothing else drains the objects that
	// the system frameworks autorelease while drawing.
	struct AutoreleasePool {
		void *pool = objc_autoreleasePoolPush();
		~AutoreleasePool() { objc_autoreleasePoolPop(pool); }
	};
	// Text is by far the slowest part, so an overlay is only redrawn when
	// something visible in it changes.
	struct Layer {
		std::vector<uint8_t> surface;
		std::string text;
		int width = 0, height = 0, scale = 0;
		bool background = false, connected = false;
	};
	std::array<Layer, 3> layers;
	CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();

	void color(CGContextRef ctx, int r, int g, int b, bool stroke = false)
	{
		const CGFloat c[] = {r / 255., g / 255., b / 255., 1.};
		CGColorRef value = CGColorCreate(rgb, c);
		if (stroke) CGContextSetStrokeColorWithColor(ctx, value);
		else CGContextSetFillColorWithColor(ctx, value);
		CGColorRelease(value);
	}

	void label(CGContextRef ctx, const char *text, float x, float y, float size)
	{
		CTFontRef font = CTFontCreateUIFontForLanguage(kCTFontUIFontSystem, size, nullptr);
		CFStringRef string = CFStringCreateWithCString(nullptr, text, kCFStringEncodingUTF8);
		const void *keys[] = {kCTFontAttributeName, kCTForegroundColorFromContextAttributeName};
		const void *values[] = {font, kCFBooleanTrue};
		CFDictionaryRef attributes = CFDictionaryCreate(nullptr, keys, values, 2,
			&kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
		CFAttributedStringRef attributed = CFAttributedStringCreate(nullptr, string, attributes);
		CTLineRef line = CTLineCreateWithAttributedString(attributed);
		CGContextSaveGState(ctx);
		// The context is flipped (top-left origin); flip text back upright.
		CGContextSetTextMatrix(ctx, CGAffineTransformMake(1, 0, 0, -1, 0, 0));
		CGContextSetLineWidth(ctx, 2.0);
		CGContextSetLineJoin(ctx, kCGLineJoinRound);
		color(ctx, 235, 242, 250);
		color(ctx, 0, 0, 0, true);
		for (const auto mode : {kCGTextStroke, kCGTextFill}) {
			CGContextSetTextPosition(ctx, x, y + CTFontGetAscent(font));
			CGContextSetTextDrawingMode(ctx, mode);
			CTLineDraw(line, ctx);
		}
		CGContextRestoreGState(ctx);
		CFRelease(line);
		CFRelease(attributed);
		CFRelease(attributes);
		CFRelease(string);
		CFRelease(font);
	}

	void graph(CGContextRef ctx, int w, int h, float scale, const std::deque<double> &times)
	{
		std::array<CGPoint, 60> points{};
		size_t count = 0;
		for (double ms : times) {
			if (count == points.size()) break;
			const float gx = 5.0f + count * (w - 10.0f) / 59.0f;
			const float gy = h - 4.0f - static_cast<float>(std::clamp(ms / 100., 0., 1.) * (h - 23));
			points[count++] = CGPointMake(gx * scale, gy * scale);
		}
		CGContextSetLineJoin(ctx, kCGLineJoinRound);
		CGContextSetLineCap(ctx, kCGLineCapRound);
		for (const bool outline : {true, false}) {
			if (outline) color(ctx, 0, 0, 0, true);
			else color(ctx, 102, 211, 255, true);
			CGContextSetLineWidth(ctx, outline ? 2.0f + scale : scale);
			CGContextBeginPath(ctx);
			CGContextAddLines(ctx, points.data(), count);
			CGContextStrokePath(ctx);
		}
	}

public:
	OverlayPainter() = default;
	OverlayPainter(const OverlayPainter &) = delete;
	OverlayPainter &operator=(const OverlayPainter &) = delete;
	~OverlayPainter() { CGColorSpaceRelease(rgb); }

	void draw(uint8_t *pixels, int width, int height, const OverlaySettings &settings,
		  bool connected, double bitrate, double fps, const std::deque<double> &times)
	{
		const AutoreleasePool pool;
		for (int i = 0; i < 3; ++i) {
			const auto &position = settings[i];
			if (!position.enabled || (!connected && i != 2)) continue;
			const int w = i == 1 ? 160 : i == 0 ? 174 : 24;
			const int h = i == 1 ? 59 : 25;
			const float scale = position.scale / 100.0f;
			const int dw = std::clamp(static_cast<int>(w * scale), 1, width);
			const int dh = std::clamp(static_cast<int>(h * scale), 1, height);
			const int inset_x = std::min(position.x, width - dw);
			const int inset_y = std::min(position.y, height - dh);
			const int x = (position.corner & 1) ? width - dw - inset_x : inset_x;
			const int y = (position.corner & 2) ? height - dh - inset_y : inset_y;

			char text[64]{};
			if (i == 0) std::snprintf(text, sizeof text, "%.1f FPS   %.2f Mbps", fps, bitrate);
			else if (i == 1) std::snprintf(text, sizeof text, "Frame time  %.1f ms", times.empty() ? 0.0 : times.back());

			Layer &layer = layers[i];
			const bool unchanged = i != 1 && !layer.surface.empty() && layer.text == text &&
				layer.width == dw && layer.height == dh && layer.scale == position.scale &&
				layer.background == position.background && layer.connected == connected;
			if (!unchanged) {
				layer.surface.assign(static_cast<size_t>(dw) * dh * 4, 0);
				CGContextRef ctx = CGBitmapContextCreate(layer.surface.data(), dw, dh, 8, dw * 4, rgb,
					static_cast<uint32_t>(kCGImageAlphaPremultipliedFirst) | static_cast<uint32_t>(kCGBitmapByteOrder32Little));
				if (!ctx) {
					layer.surface.clear();
					continue;
				}
				CGContextTranslateCTM(ctx, 0, dh);
				CGContextScaleCTM(ctx, 1, -1); // top-left origin
				CGContextSetShouldSmoothFonts(ctx, false);
				if (position.background) {
					color(ctx, 21, 27, 36);
					CGContextFillRect(ctx, CGRectMake(0, 0, dw, dh));
				}
				if (i == 0) {
					label(ctx, text, 6 * scale, 4 * scale, 12 * scale);
				} else if (i == 1) {
					label(ctx, text, 6 * scale, 2 * scale, 12 * scale);
					if (times.size() >= 2) graph(ctx, w, h, scale, times);
				} else {
					const float diameter = 11 * scale;
					const float inset = 7 * scale;
					color(ctx, 0, 0, 0);
					CGContextFillEllipseInRect(ctx, CGRectMake(inset - 1, inset - 1, diameter + 2, diameter + 2));
					if (connected) color(ctx, 45, 216, 113);
					else color(ctx, 255, 79, 86);
					CGContextFillEllipseInRect(ctx, CGRectMake(inset, inset, diameter, diameter));
				}
				CGContextRelease(ctx);
				layer.text = text;
				layer.width = dw;
				layer.height = dh;
				layer.scale = position.scale;
				layer.background = position.background;
				layer.connected = connected;
			}
			blend_overlay(pixels, width, layer.surface.data(), x, y, dw, dh);
		}
	}
};
#endif // !_WIN32
