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

#include "hotspot_view.h"
#include <wave/token.h>
#include <QMouseEvent>
#include <QPainter>
#include <QResizeEvent>
#include <sstream>
#include <unordered_map>
#include <vector>
#include "code/asmcode.h"
#include "code/qcodelist.h"
#include "config/config.hpp"
#include "data/wavemanager.h"
#include "mainwindow.h"
#include "util/memtracker.h"

#define MIN_HEIGHT 2

using namespace std;

HotspotView::HotspotView(int _begin, int _end, int n_bins, double _max_value) :
code_begin(_begin), code_end(_end), max_value(_max_value)
{
    this->step = std::max(1, (code_end - code_begin + n_bins - 1) / n_bins);

    bins = std::vector<HotspotBin>(n_bins);
    for (int i = 0; i < bins.size(); i++) bins.at(i).center_line = code_begin + i * step + step / 2;

    QPalette pal = QPalette();
    pal.setColor(QPalette::Window, WindowColors::HotspotBkg());
    this->setAutoFillBackground(true);
    this->setPalette(pal);

    setMouseTracking(true);
    setAttribute(Qt::WA_AlwaysShowToolTips, true);
    updateLayoutMetrics();
}

void HotspotView::Add(const TokenMap& tokens)
{
    try
    {
        for (const auto& tok : tokens)
        {
            int code_bin = getBin(tok.code_line);
            if (code_bin >= 0 && code_bin < bins.size()) bins.at(code_bin).cycles.at(tok.type) += tok.cycles;
        }
    }
    catch (std::exception& e)
    {
        QWARNING(false, e.what(), return );
    }
}

void HotspotView::Compile()
{
    if (max_value <= 1)
        for (auto& bin : bins)
        {
            int64_t acc = 0;
            for (int64_t value : bin.cycles) acc += value;
            max_value = std::max(max_value, 1.04 * acc);
        }
    updateLayoutMetrics();
    updateGeometry();
}

LegendLayoutResult HotspotView::computeLegendForWidth(int available_width, const QFontMetrics& legend_metrics) const
{
    const int margin = 8;
    std::vector<LegendLayoutItem> items;
    for (size_t i = 0; i < Config::TokenColors().size(); i++)
    {
        bool enabled = false;
        for (const auto& bin : bins)
            if (i < bin.cycles.size() && bin.cycles.at(i) > 0) enabled = true;
        if (enabled) items.push_back({i, QString::fromStdString(Config::TokenColors().at(i).name)});
    }
    return ComputeCenteredLegendLayout(
        items, legend_metrics, available_width, margin, available_width - margin, margin, margin
    );
}

void HotspotView::updateLayoutMetrics()
{
    const int margin = 8;
    const int top_font_value = std::max(1, MainWindow::font() + IF_QT6_ELSE(1, 0));
    const int bottom_font_value = std::max(1, MainWindow::font() - IF_QT6_ELSE(0, 2));
    QFont font = MainWindow::default_font.isEmpty() ? this->font() : QFont(MainWindow::default_font);
    font.setPointSize(top_font_value);
    const QFontMetrics legend_metrics(font);
    const int available_width = width() > 0 ? width() : 640;
    const LegendLayoutResult legend = computeLegendForWidth(available_width, legend_metrics);
    legend_positions = legend.positions;

    font.setPointSize(bottom_font_value);
    const QFontMetrics label_metrics(font);
    bottom_space = margin * 3 + 2 * label_metrics.height();
    top_space = legend.last_row_y + legend_metrics.height() + label_metrics.height() + margin;
    left_side_x = std::max(40, label_metrics.horizontalAdvance("999.9M") + 2 * margin);
}

QSize HotspotView::sizeHint() const
{
    const QSize base = BaseHistogramWidget::sizeHint();
    return QSize(std::max(base.width(), 300), std::max(base.height(), top_space + bottom_space + 120));
}

void HotspotView::resizeEvent(QResizeEvent* event)
{
    BaseHistogramWidget::resizeEvent(event);
    if (event->oldSize() != event->size()) updateLayoutMetrics();
}

void HotspotView::changeEvent(QEvent* event)
{
    BaseHistogramWidget::changeEvent(event);
    if (event->type() == QEvent::FontChange) updateLayoutMetrics();
}

// Highlights first and last line
void HotspotView::mousePressEvent(QMouseEvent* ev)
{
    for (auto& bin : bins)
    {
        if (ev->pos().x() < bin.draw_start_x || ev->pos().x() > bin.draw_end_x) continue;

        int begin = bin.center_line - step / 2;
        int end = bin.center_line + step / 2;

        try
        {
            begin = ASMCodeline::line_map.at(begin)->line_index;
            end = ASMCodeline::line_map.at(end)->line_index;
        }
        catch (...)
        {
            RCV_LOG();
        }

        QASSERT(QCodelist::singleton, "Invalid codelist");
        QCodelist::singleton->Highlight(begin, end, true);

        return;
    }
}

void HotspotView::mouseMoveEvent(QMouseEvent* ev)
{
    for (auto& bin : bins)
    {
        if (ev->pos().x() < bin.draw_start_x || ev->pos().x() > bin.draw_end_x) continue;

        int begin = bin.center_line - step / 2;
        int end = bin.center_line + step / 2;

        std::stringstream tooltip;
        tooltip << "Lines:  " << begin << " - " << end << '\n';

        for (int type = 0; type < Token::GetNumColors() && type < bin.cycles.size(); type++)
            if (bin.cycles.at(type) != 0) tooltip << Token::GetName(type) << ":\t" << bin.cycles.at(type) << '\n';
        this->setToolTip(tooltip.str().c_str());
    }
}

void HotspotView::paintEvent(QPaintEvent* event)
{
    int margin = 8;
    const int top_font_value = std::max(1, MainWindow::font() + IF_QT6_ELSE(1, 0));
    const int bottom_font_value = std::max(1, MainWindow::font() - IF_QT6_ELSE(0, 2));

    QPainter painter(this);
    painter.setRenderHint(QPainter::TextAntialiasing);
#ifndef RCV_DISABLE_OPENGL
    painter.setRenderHint(QPainter::Antialiasing);
#endif

    QFont font = MainWindow::default_font.isEmpty() ? painter.font() : QFont(MainWindow::default_font);
    font.setPointSize(top_font_value);
    painter.setFont(font);

    const QFontMetrics legendMetrics(font);
    const int font_height = legendMetrics.height();
    font.setPointSize(bottom_font_value);
    const QFontMetrics labelMetrics(font);

    int start_y = height() - bottom_space;
    int width_x = std::max(0, width() - left_side_x - margin);
    const bool has_plot_area = start_y > top_space && width_x > 0;
    const int plot_height = std::max(1, start_y - top_space);
    int num_divs = std::max(1, plot_height / std::max(80, 2 * labelMetrics.height()));
    double bar_width = width_x / (2 * bins.size() + 1.0);
    double bar_wid_multiplier = 1.25;

    QPen pen = painter.pen();
    pen.setWidth(0);
    font.setPointSize(bottom_font_value);
    painter.setFont(font);

    painter.fillRect(QRect(0, 0, width(), height()), WindowColors::HotspotBkg());

    // Draw axes
    if (has_plot_area)
    {
        pen.setColor(Qt::lightGray);
        painter.setPen(pen);

        double ystep = double(plot_height) / num_divs;

        for (int y = 0; y <= num_divs; y++)
            painter.drawLine(
                left_side_x + bar_width / 2,
                start_y - ystep * y,
                width() - margin - bar_width / 2,
                start_y - ystep * y
            );

        pen.setColor(WindowColors::textColor());
        painter.setPen(pen);

        char letter = ' ';
        double cvt_val = 1.0;

        std::array<std::pair<char, double>, 5> exps = {
            {{' ', 1.0}, {'K', 1E3}, {'M', 1E6}, {'G', 1E9}, {'T', 1E12}}
        };
        for (auto& [ch, exp_val] : exps)
            if (max_value >= exp_val)
            {
                letter = ch;
                cvt_val = exp_val * num_divs / max_value;
            }

        for (int y = 0; y <= num_divs; y++)
        {
            double value = y / cvt_val;
            auto str = QString("%1").arg(value, 0, 'f', value < 10 ? 2 : (value < 100 ? 1 : 0)) + letter;
            painter.drawText(left_side_x - margin - labelMetrics.horizontalAdvance(str), start_y - ystep * y, str);
        }
    }

    font.setPointSize(bottom_font_value);
    painter.setFont(font);
    pen.setColor(WindowColors::textColor());
    painter.setPen(pen);

    if (has_plot_area)
    {
        QFontMetrics fm(font);

        double scaling = std::max(0, start_y - top_space) / double(max_value);
        double xpos = left_side_x;
        int label_end = left_side_x - margin;

        for (auto& bin : bins)
        {
            xpos += bar_width;
            bin.draw_start_x = xpos + (1 - bar_wid_multiplier) * bar_width / 2;
            bin.draw_end_x = xpos + bar_wid_multiplier * bar_width;

            int64_t acc_value = 0;
            double scaled_value = 0.0;
            for (int c = 0; c < bin.cycles.size(); c++)
            {
                acc_value += bin.cycles.at(c);
                double fheight = acc_value * scaling - scaled_value;

                if (fheight < MIN_HEIGHT) continue;

                auto& color = Token::GetColor(c).qcolor;
                bin.draw_y = start_y - scaling * acc_value;
                painter.fillRect(QRectF(bin.draw_start_x, bin.draw_y, bar_width * bar_wid_multiplier, fheight), color);

                pen.setColor(WindowColors::HotspotOutline());
                painter.setPen(pen);
                painter.drawRect(QRectF(bin.draw_start_x, bin.draw_y, bar_width * bar_wid_multiplier, fheight + 0.5f));
                pen.setColor(WindowColors::textColor());
                painter.setPen(pen);
                scaled_value = scaling * acc_value;
            }
            // Draw codeline number
            auto line = std::to_string(bin.center_line);
            int font_wid = fm.horizontalAdvance(line.c_str());

            int label_x = xpos + bar_width / 2 - font_wid / 2;
            if (label_x >= label_end + margin && label_x + font_wid <= width() - margin)
            {
                painter.drawText(label_x, start_y + margin + fm.ascent(), line.c_str());
                label_end = label_x + font_wid;
            }
            xpos += bar_width;
        }

        // Draw code_line mid label
        std::string_view linen = "Code line number";
        painter.drawText(
            width() / 2 - fm.horizontalAdvance(linen.data()) / 2, height() - margin - fm.descent(), linen.data()
        );
    }
    else
    {
        for (auto& bin : bins)
        {
            bin.draw_start_x = -1;
            bin.draw_end_x = -1;
            bin.draw_y = -1;
        }
    }

    font.setPointSize(top_font_value);
    painter.setFont(font);
    pen.setColor(WindowColors::textColor());
    painter.setPen(pen);

    for (const auto& [index, pos] : legend_positions)
    {
        if (index >= Config::TokenColors().size()) continue;
        const auto& color = Config::TokenColors().at(index);
        painter.fillRect(
            QRectF(pos.x() + font_height / 4, pos.y() + font_height / 4, font_height / 2, font_height / 2), color.qcolor
        );
        painter.drawText(pos.x() + font_height, pos.y() + legendMetrics.ascent(), color.name.c_str());
    }
}
