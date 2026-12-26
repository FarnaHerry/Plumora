#pragma once

#include <huxerui/huxerui.h>

namespace plumora {

inline huxerui::View Brand(const huxerui::ThemeSpec& theme) {
  using namespace huxerui;
  return Canvas([c = theme.colors](PaintContext& paint, Size) {
    Path feather;
    feather.MoveTo({2, 26}).CubicTo({6, 18}, {14, 10}, {22, 4})
        .CubicTo({16, 7}, {10, 12}, {6, 18}).CubicTo({7, 8}, {15, 3}, {27, 1})
        .QuadraticTo({26, 5}, {24, 8}).LineTo({18, 11}).LineTo({23, 10})
        .QuadraticTo({21, 13}, {18, 14}).LineTo({12, 16}).LineTo({17, 16})
        .QuadraticTo({14, 19}, {8, 20}).LineTo({3, 27}).Close();
    paint.FillPath(std::move(feather), c.primary);
    paint.DrawRect({19, 19, 6, 7}, c.secondary, 1.0F);
  }).With(Frame{.width = 28.0F, .height = 28.0F});
}

} // namespace plumora
