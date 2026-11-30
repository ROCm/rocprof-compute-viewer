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

#include <QPainter>
#include <QtWidgets/QWidget>
#include <algorithm>
#include "graphics/legend_layout.h"

#ifdef RCV_DISABLE_OPENGL
typedef QWidget BasePlotWidget;
#else
#    include <QOpenGLWidget>
typedef QOpenGLWidget BasePlotWidget;
#endif

struct PlotPoint
{
    float time;
    float value;
};

struct WeightedPoint
{
    float time;
    float value;
    float weight;
};

struct LODCurve
{
    std::vector<PlotPoint> data{};
    float min_interval = 1;

    void set(const std::vector<WeightedPoint>& points)
    {
        for (auto& point : points) data.emplace_back(PlotPoint{point.time, point.value});
    }
    float search(float time) const;
};

struct PlotCurve
{
    std::string fullname;
    std::string shortname;
    QColor color;
    std::vector<LODCurve> lods = {};
    int lod = 0;
    bool disabled = false;
    double ymax = 1E-3;

    const LODCurve& get() const { return lods.at(lod); }
    void SetData(std::vector<WeightedPoint>&& data);
    bool CreateLODs(int mip, std::vector<WeightedPoint>& points);
    void UpdateLOD(float range, int width, int bias);
};

class PlotGraph : public BasePlotWidget
{
    Q_OBJECT

public:
    explicit PlotGraph(int _penwidth, QWidget* parent = nullptr);
    ~PlotGraph(){};

    void AddData(std::string name, QColor color, std::vector<WeightedPoint>&& data);
    inline int smallwidth() const { return std::max(1, width() - left_space - margin); }
    inline double scaledwidth() const { return smallwidth() * xscale; }
    // The view spans [xmin, xmax] unless panned or zoomed; never an empty range.
    inline double xrange() const { return xmax > xmin ? xmax - xmin : 1; }
    inline double posToPixel(double x) const { return left_space + (x - xmin + xoffset) * scaledwidth() / xrange(); }
    inline double pixelToPos(double x) const { return (x - left_space) * xrange() / scaledwidth() - xoffset + xmin; }

    void SetBarPos(double x)
    {
        barpos = supportsTraceAlignment() ? x : -1;
        update();
    };

    void setLodBias(int bias)
    {
        lodBias = bias;
        update();
    };
    void syncAlignedRange() { applyAlignedRange(); }

    void setDisabled(const std::string& name, bool disable)
    {
        for (auto& curve : curves)
            if (curve.fullname == name) curve.disabled = disable;
        updateLayoutMetrics();
        updateGeometry();
    }

    void setDisabled(const std::vector<std::pair<std::string, bool>>& names)
    {
        for (const auto& name : names)
            for (auto& curve : curves)
                if (curve.fullname == name.first) curve.disabled = name.second;
        updateLayoutMetrics();
        updateGeometry();
        update();
    }

    void updateLayoutMetrics();
    QSize sizeHint() const override;

    std::vector<std::pair<std::string, bool>> getDisabled() const
    {
        std::vector<std::pair<std::string, bool>> ret;
        for (auto& curve : curves) ret.push_back({curve.fullname, curve.disabled});
        return ret;
    }

private slots:
    void wheelEvent(QWheelEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;

protected:
    virtual bool supportsTraceAlignment() const { return true; }
    void paintEvent(QPaintEvent*) override;
    void resizeEvent(QResizeEvent*) override;
    void changeEvent(QEvent*) override;
    virtual void UpdateGraphTable(float timepos) = 0;
    bool applyAlignedRange();
    int lodBias = 0;

    double xmin = 0;
    double xmax = 1;

    double xscale = 1;
    double xoffset = 0;
    double yscale = 1;
    double yoffset = 0;

    float barpos = -1;
    QPoint mousepos{0, 0};
    QPoint lclickpos{0, 0};
    bool bLClick = false;
    std::vector<PlotCurve> curves;

private:
    QFont plotFont() const;
    LegendLayoutResult computeLegendForWidth(int available_width, const QFontMetrics& fm, int plot_left) const;
    std::vector<std::pair<size_t, QPoint>> legend_positions;
    int bottom_space = 20;
    int top_space = 35;
    int left_space = 50;
    const int margin = 6;
    const int penwidth;
};
