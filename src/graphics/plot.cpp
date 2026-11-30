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

#include "plot.h"
#include <QResizeEvent>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>
#include <iostream>
#include "config/config.hpp"
#include "mainwindow.h"
#include "util/custom_layouts.h"
#include "wave/scroll.h"

const int ticksize = 5;
const int xticks = 7;
const int yticks = 6;
const int max_legend_chars = 20;

const int MAX_LODS = 20;
const int LOD_THRESHOLD = 16;

// Reduce graphical workload
#ifdef RCV_DISABLE_OPENGL
const float MIN_PIXELS_PER_DOT = 3.0f;
#else
const float MIN_PIXELS_PER_DOT = 1.5f;
#endif

size_t binarySearch(const std::vector<PlotPoint>& vec, float target)
{
    if (vec.back().time < target) return vec.size();

    auto it =
        std::lower_bound(vec.begin(), vec.end(), target, [](const PlotPoint& a, double tg) { return a.time < tg; });

    if (it == vec.begin() || it == vec.end()) return 0;
    return std::distance(vec.begin(), it) - 1;
}

float LODCurve::search(float time) const
{
    if (!data.size()) return 0;

    size_t index = binarySearch(data, time);
    if (index >= data.size()) return 0;

    if (index == 0 && data.at(index).time > time) return 0;

    return data.at(index).value;
}

void PlotCurve::SetData(std::vector<WeightedPoint>&& data)
{
    int n_lods = 0;
    // Non-finite values, such as ratios over zero activity, are shown as 0.
    for (auto& elem : data)
        if (!std::isfinite(elem.value)) elem.value = 0;

    ymax = 1E-3;
    for (auto& elem : data) ymax = std::max(ymax, 1.025 * elem.value);

    if (data.size() < 2) return;

    for (size_t i = 0; i < data.size() - 1; i++) data.at(i).weight = data.at(i + 1).time - data.at(i).time;
    data.back().weight = data.at(data.size() - 2).weight;

    while (n_lods < MAX_LODS && CreateLODs(n_lods, data)) n_lods++;
}

bool PlotCurve::CreateLODs(int mip, std::vector<WeightedPoint>& points)
{
    if (mip == 0)
    {
        lods.emplace_back(LODCurve{}).set(points);
        return true;
    }

    size_t og_size = points.size();
    if (og_size < LOD_THRESHOLD) return false;

    float min_interval = std::numeric_limits<float>::max();

    float cur_time = points.at(0).time;
    for (auto& point : points)
        if (point.time - cur_time >= 1.0f)
        {
            min_interval = std::min(min_interval, point.time - cur_time);
            cur_time = point.time;
        }

    while (points.size() > og_size / 2 + 2)
    {
        min_interval *= 1.42f; // above to sqrt2

        std::vector<WeightedPoint> newdata;
        newdata.reserve(points.size());
        newdata.emplace_back(points.at(0));

        for (size_t i = 1; i < points.size() - 1; i++)
        {
            auto& dplus = points.at(i + 1);
            auto& d0 = points.at(i);

            if (dplus.time - d0.time < min_interval)
            {
                float weight = dplus.weight + d0.weight;
                if (weight < 0.001f) continue;

                float newtime = (dplus.time * dplus.weight + d0.time * d0.weight) / weight;

                newdata.emplace_back(WeightedPoint{
                    newtime, (dplus.value * dplus.weight + d0.value * d0.weight) / weight, weight});
                i += 1;
            }
            else
                newdata.emplace_back(d0);
        }

        newdata.emplace_back(points.back());
        points = std::move(newdata);
    }

    if (points.size() < LOD_THRESHOLD) return false;

    auto& lod = lods.emplace_back(LODCurve{});
    lod.min_interval = min_interval;
    lod.set(points);

    return true;
}

void PlotCurve::UpdateLOD(float range, int width, int bias)
{
    if (lods.size() < 2)
    {
        lod = 0;
        return;
    }

    const float pixel_per_cycle = width / range;
    const float point_density_ratio = MIN_PIXELS_PER_DOT / pixel_per_cycle;
    lod = 1;

    while (lod < lods.size() && lods.at(lod).min_interval < point_density_ratio) lod++;

    lod = std::clamp(lod - 1 + bias, 0, static_cast<int>(lods.size()) - 1);
}

LegendLayoutResult ComputeCenteredLegendLayout(
    const std::vector<LegendLayoutItem>& items,
    const QFontMetrics& fm,
    int total_width,
    int left_x,
    int right_limit,
    int start_y,
    int margin,
    int max_rows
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

    const size_t row_limit = max_rows > 0 ? std::min<size_t>(rows.size(), static_cast<size_t>(max_rows)) : rows.size();
    int y = start_y;
    for (size_t r = 0; r < row_limit; ++r)
    {
        const Row& row = rows[r];
        int x = std::max(left_x, (total_width - row.total_item_width) / 2);
        for (const auto& [idx, item_width] : row.entries)
        {
            result.positions.emplace_back(idx, QPoint(x, y));
            x += item_width;
        }
        result.last_row_y = y;
        if (r + 1 < row_limit) y += font_height + margin;
    }
    return result;
}

PlotGraph::PlotGraph(int _penwidth, QWidget* parent) : BasePlotWidget(parent), penwidth(_penwidth)
{
    setMouseTracking(true);
    setAutoFillBackground(true);
    QPalette pal = QPalette();
    pal.setColor(QPalette::Window, WindowColors::GraphBkg());
    setPalette(pal);
    updateLayoutMetrics();
}

QFont PlotGraph::plotFont() const
{
    QFont font = MainWindow::default_font.isEmpty() ? this->font() : QFont(MainWindow::default_font);
    font.setPointSize(std::max(1, MainWindow::font() - 1));
    return font;
}

LegendLayoutResult PlotGraph::computeLegendForWidth(
    int available_width, const QFontMetrics& fm, int plot_left, int max_rows
) const
{
    std::vector<LegendLayoutItem> items;
    items.reserve(curves.size());
    for (size_t i = 0; i < curves.size(); ++i)
        if (!curves[i].disabled) items.push_back({i, QString::fromStdString(curves[i].shortname)});
    return ComputeCenteredLegendLayout(
        items, fm, available_width, plot_left, available_width - margin, margin, margin, max_rows
    );
}

void PlotGraph::updateLayoutMetrics()
{
    const QFontMetrics fm(plotFont());
    left_space = std::max(50, fm.horizontalAdvance("999.9M") + 2 * margin + ticksize);
    bottom_space = std::max(20, fm.height() + 2 * margin);
    const int available_width = width() > 0 ? width() : 640;
    int max_legend_rows = 0;
    if (height() > 0)
    {
        const int row_step = std::max(1, fm.height() + margin);
        const int min_plot_height = std::max(40, 2 * fm.height());
        const int available_top = height() - bottom_space - min_plot_height;
        max_legend_rows = std::max(1, available_top / row_step - 1);
    }
    const LegendLayoutResult legend = computeLegendForWidth(available_width, fm, left_space, max_legend_rows);
    legend_positions = legend.positions;
    top_space = std::max(35, legend.last_row_y + 2 * fm.height() + margin);
}

void PlotGraph::resizeEvent(QResizeEvent* event)
{
    BasePlotWidget::resizeEvent(event);
    if (event->oldSize() != event->size()) updateLayoutMetrics();
}

void PlotGraph::changeEvent(QEvent* event)
{
    BasePlotWidget::changeEvent(event);
    if (event->type() == QEvent::FontChange) updateLayoutMetrics();
}

void PlotGraph::wheelEvent(QWheelEvent* ev)
{
    double scale = pow(1.001, ev->angleDelta().y());

    if (ev->modifiers() & Qt::ControlModifier) { yscale *= scale; }
    else if (applyAlignedRange()) { return; }
    else
    {
        double midpoint = pixelToPos(mousepos.x());
        xscale *= scale;
        xoffset += pixelToPos(mousepos.x()) - midpoint;
    }

    update();
}

void PlotGraph::mousePressEvent(QMouseEvent* ev)
{
    mousepos = ev->pos();

    if (ev->button() == Qt::LeftButton)
    {
        const bool range_aligned = applyAlignedRange();
        if (ev->modifiers() & Qt::ControlModifier)
        {
            yscale = 1;
            if (!range_aligned)
            {
                xscale = 1;
                xoffset = 1;
            }
        }
        else if (range_aligned) { return; }
        else
        {
            bLClick = true;
            lclickpos = ev->pos();
        }
    }
    else if (ev->button() == Qt::RightButton && !applyAlignedRange())
        setCursor(Qt::ClosedHandCursor);

    update();
}

void PlotGraph::mouseReleaseEvent(QMouseEvent* ev)
{
    if (bLClick)
    {
        bLClick = false;
        int minpos = std::max<int>(std::min<int>(lclickpos.x(), ev->pos().x()), left_space);
        int maxpos = std::min<int>(std::max<int>(lclickpos.x(), ev->pos().x()), width() - margin);

        if (maxpos > minpos)
        {
            xoffset = xmin - pixelToPos(minpos);
            xscale *= smallwidth() / double(maxpos - minpos);
        }
    }
    setCursor(Qt::ArrowCursor);
    update();
}

void PlotGraph::paintEvent(QPaintEvent* ev)
{
    QWidget::paintEvent(ev);
    const QColor bkgcolor = WindowColors::GraphBkg();

    QPainter painter(this);
    painter.setRenderHint(QPainter::TextAntialiasing);
#ifndef RCV_DISABLE_OPENGL
    painter.setRenderHint(QPainter::Antialiasing);
#endif

    const QFont font = plotFont();
    painter.setFont(font);
    const QFontMetrics fm(font);
    const bool range_aligned = applyAlignedRange();

    painter.fillRect(rect(), bkgcolor);

    if (!range_aligned && supportsTraceAlignment())
    {
        if (const auto reference = MainWindow::getCUPlotAlignmentReference())
        {
            Color viewcolor = bkgcolor;
            viewcolor += Color(14, 18, 24);

            int pos_start = posToPixel(reference->clock_at_left);
            int pos_end = posToPixel(reference->clock_at_left + reference->pixel_width * reference->clocks_per_pixel);

            if (pos_start < width() && pos_end > 0)
                painter.fillRect(QRect(pos_start, 0, pos_end - pos_start, height()), viewcolor);
        }
    }

    QPen pen = painter.pen();
    pen.setWidth(penwidth);

    double ymax = 1E-3;
    for (auto& curve : curves)
        if (!curve.disabled) ymax = std::max(ymax, curve.ymax);

    int start_y = height() - bottom_space;
    const bool has_plot_area = start_y > top_space && width() > left_space + margin;
    const int plot_height = std::max(1, start_y - top_space);
    double cvty = plot_height * yscale / ymax;

    if (has_plot_area)
        for (auto& series : curves)
        {
            if (!series.lods.size() || series.disabled) continue;

            series.UpdateLOD(xrange() / xscale, width(), lodBias);
            auto& data = series.get().data;
            if (data.size() < 2) continue;

            float min_interval = series.get().min_interval;

            pen.setColor(series.color);
            painter.setPen(pen);

            QVector<QPoint> points;

            size_t i = binarySearch(data, xmin - xoffset);
            float last_time = data.at(0).time;

            while (i < data.size())
            {
                auto& point = data.at(i);
                if (point.time - last_time > 2.01f * min_interval && !points.empty())
                    points.push_back(QPoint(posToPixel(point.time - 0.1f), points.back().y()));

                last_time = point.time;
                points.push_back(QPoint(posToPixel(point.time), start_y - (point.value + yoffset) * cvty));
                i++;
                if (posToPixel(point.time) > width()) break;
            }

            if (i == data.size())
                points.push_back(
                    QPoint(posToPixel(data.back().time) + 1, start_y - (data.back().value + yoffset) * cvty)
                );

            painter.drawPolyline(points.data(), points.size());
        }

    pen.setColor(WindowColors::textColor());
    painter.setPen(pen);

    painter.fillRect(QRect(0, 0, left_space, height()), bkgcolor);
    painter.fillRect(QRect(0, 0, width(), top_space), bkgcolor);
    painter.fillRect(QRect(width() - margin, 0, margin, height()), bkgcolor);
    NOT_WINDOWS(
        painter.fillRect(QRect(left_space, height() - bottom_space, width() - left_space, bottom_space), bkgcolor)
    );

    if (has_plot_area)
    {
        QPen whitepen = painter.pen();
        whitepen.setColor(WindowColors::reverseTextColor());
        whitepen.setWidth(0);
        painter.setPen(whitepen);

        painter.drawLine(left_space, top_space, left_space, height() - bottom_space);
        painter.drawLine(left_space, height() - bottom_space, width() - margin, height() - bottom_space);
        painter.drawLine(width() - margin, top_space, width() - margin, height() - bottom_space);
        painter.drawLine(left_space, top_space, width() - margin, top_space);

        double xview = smallwidth() / double(xticks + 1);

        int label_end = left_space - margin;
        for (int i = 0; i <= xticks; i++)
        {
            double xpos = left_space + i * xview;

            std::string line = std::to_string(int64_t(pixelToPos(xpos)));

            painter.setPen(pen);
            int label_x = xpos + ticksize;
            int label_width = fm.horizontalAdvance(line.c_str());
            if (label_x >= label_end + margin && label_x + label_width <= width() - margin)
            {
                painter.drawText(label_x, height() - margin - fm.descent(), line.c_str());
                label_end = label_x + label_width;
            }

            painter.setPen(whitepen);
            painter.drawLine(xpos, start_y - ticksize, xpos, start_y + ticksize);
        }

        int divisions = std::max(1, std::min(yticks, plot_height / (2 * fm.height())));
        double yview = double(plot_height) / divisions;

        std::array<char, 5> exp_char = {' ', 'K', 'M', 'G', 'T'};
        std::array<double, 5> exp_value = {1.0, 1E3, 1E6, 1E9, 1E12};

        for (int i = 0; i <= divisions; i++)
        {
            double d_value = i * ymax / yscale / divisions;

            int exp_idx = 0;
            for (int j = 1; j < exp_value.size(); j++) exp_idx += d_value >= exp_value.at(j);

            int precision = (d_value / exp_value.at(exp_idx) < 10.0) ? 1 : 0;
            auto value = QString("%1").arg(d_value / exp_value.at(exp_idx), 0, 'f', precision) + exp_char.at(exp_idx);

            double ypos = height() - bottom_space - i * yview;

            painter.setPen(pen);
            painter.drawText(left_space - margin - ticksize - fm.horizontalAdvance(value), ypos - 3, value);

            painter.setPen(whitepen);
            painter.drawLine(left_space - ticksize, ypos, left_space + ticksize, ypos);
        }
    }

    painter.setPen(pen);
    int font_height = fm.height();

    for (const auto& [idx, pos] : legend_positions)
    {
        if (idx >= curves.size()) continue;
        const auto& data = curves[idx];
        painter.fillRect(
            QRectF(pos.x() + font_height / 4, pos.y() + font_height / 4, font_height / 2, font_height / 2), data.color
        );
        painter.drawText(pos.x() + font_height, pos.y() + fm.ascent(), data.shortname.c_str());
    }

    if (has_plot_area)
    {
        pen.setStyle(Qt::DotLine);

        if (mousepos.x() >= left_space && mousepos.x() < width() - margin)
        {
            pen.setColor(Qt::lightGray);
            painter.setPen(pen);
            painter.drawLine(mousepos.x(), top_space - margin, mousepos.x(), height() - bottom_space / 2);
        }

        int barpixelpos = posToPixel(barpos);

        if (barpos >= 0 && barpixelpos >= left_space && barpixelpos < width() - margin)
        {
            pen.setColor(Qt::cyan);
            painter.setPen(pen);
            painter.drawLine(barpixelpos, top_space - margin, barpixelpos, height() - bottom_space / 2);
        }

        if (bLClick)
        {
            pen.setColor(Qt::cyan);
            painter.setPen(pen);
            int minpos = std::max<int>(std::min<int>(lclickpos.x(), mousepos.x()), left_space);
            int maxpos = std::min<int>(std::max<int>(lclickpos.x(), mousepos.x()), width() - margin);

            if (minpos < maxpos) painter.drawRect(QRect(minpos, top_space, maxpos - minpos, start_y - top_space));
        }
    }
}

void PlotGraph::AddData(std::string name, QColor color, std::vector<WeightedPoint>&& data)
{
    for (const auto& point : data)
    {
        xmin = std::min(xmin, (double) point.time);
        xmax = std::max(xmax, (double) point.time);
    }

    PlotCurve& curve = curves.emplace_back(PlotCurve{});
    curve.fullname = name;
    curve.shortname = name.substr(0, max_legend_chars);
    curve.color = color;
    curve.SetData(std::move(data));

    updateLayoutMetrics();
    updateGeometry();
    update();
};

void PlotGraph::mouseMoveEvent(QMouseEvent* event)
{
    BasePlotWidget::mouseMoveEvent(event);

    if ((event->buttons() & Qt::RightButton) && !applyAlignedRange())
    {
        double cvt = xrange() / scaledwidth();
        xoffset += cvt * (event->pos().x() - mousepos.x());
    }
    mousepos = event->pos();

    IMPLEMENT_FPS_LIMITER();

    if (!bLClick)
        if (mousepos.x() < left_space || mousepos.x() > width() - margin) return;

    UpdateGraphTable(pixelToPos(mousepos.x()));
    update();
}

bool PlotGraph::applyAlignedRange()
{
    if (!supportsTraceAlignment()) return false;
    const auto reference = MainWindow::getPlotAlignmentReference();
    if (!reference || reference->clocks_per_pixel <= 0 || xmax <= 0) return false;

    const int plot_global_left = mapToGlobal(QPoint(left_space, 0)).x();
    const auto range = alignedPlotRange(*reference, plot_global_left, smallwidth());
    if (range.end <= range.start) return false;

    xoffset = xmin - range.start;
    xscale = xrange() / (range.end - range.start);
    return true;
}
