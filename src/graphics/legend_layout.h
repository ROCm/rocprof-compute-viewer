// MIT License
//
// Copyright (c) 2024-2026 Advanced Micro Devices, Inc. All rights reserved.
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in all
// copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
// SOFTWARE.

#pragma once

#include <QFontMetrics>
#include <QPoint>
#include <QString>
#include <algorithm>
#include <cstddef>
#include <utility>
#include <vector>

struct LegendLayoutItem
{
    size_t index;
    QString label;
};

struct LegendLayoutResult
{
    std::vector<std::pair<size_t, QPoint>> positions;
    int last_row_y = 0;
};

inline LegendLayoutResult ComputeCenteredLegendLayout(
    const std::vector<LegendLayoutItem>& items,
    const QFontMetrics& fm,
    int total_width,
    int left_x,
    int right_limit,
    int start_y,
    int margin
)
{
    LegendLayoutResult result;
    result.last_row_y = start_y;
    if (items.empty()) return result;

    const int font_height = fm.height();
    struct Row
    {
        std::vector<std::pair<size_t, int>> entries;
        int total_item_width = 0;
    };
    std::vector<Row> rows(1);

    for (const auto& item : items)
    {
        const int item_width = font_height * 3 / 2 + fm.horizontalAdvance(item.label);
        Row& cur = rows.back();
        if (!cur.entries.empty() && left_x + cur.total_item_width + item_width > right_limit)
        {
            rows.emplace_back();
        }
        rows.back().entries.emplace_back(item.index, item_width);
        rows.back().total_item_width += item_width;
    }

    int y = start_y;
    for (size_t r = 0; r < rows.size(); ++r)
    {
        const Row& row = rows[r];
        int x = std::max(left_x, (total_width - row.total_item_width) / 2);
        for (const auto& [idx, item_width] : row.entries)
        {
            result.positions.emplace_back(idx, QPoint(x, y));
            x += item_width;
        }
        result.last_row_y = y;
        if (r + 1 < rows.size()) y += font_height + margin;
    }
    return result;
}
