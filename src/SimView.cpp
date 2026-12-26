#include <cmath>
#include <QLinearGradient>
#include <QPainter>
#include <QTimer>
#include "BarProtocol.h"
#include "SimView.h"

std::vector<SimDevice> MakeSimDevices()
{
    SimController* controllers[] =
    {
        SimController::Bars(),
        // Gaps in the key grid, as on a real keyboard.
        SimController::Matrix("Keyboard", 22, 6, {1, 14, 18, 19, 20, 21, 112, 113, 114, 116, 117, 118, 119}),
        SimController::Strip("LED strip", 60, ZONE_TYPE_LINEAR),
        SimController::Strip("Fan ring", 16, ZONE_TYPE_LINEAR_LOOP),
        SimController::Strip("Logo", 1, ZONE_TYPE_SINGLE),
    };

    std::vector<SimDevice> devices;
    for(SimController* controller : controllers)
    {
        SimDevice device;
        device.controller.reset(controller);
        device.zone = std::make_unique<ControllerZone>(controller, 0, false, 100, true, false);
        devices.push_back(std::move(device));
    }
    return devices;
}

SimView::SimView(std::vector<SimDevice>& devices, QWidget* parent) : QWidget(parent), devices(devices)
{
    setMinimumSize(380, 190);
    QTimer* timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, qOverload<>(&QWidget::update));
    timer->start(16);
}

std::vector<RGBColor> SimView::BarColors() const
{
    return BarProtocol::Limit(devices[0].controller->Snapshot(), max_load);
}

static QColor ToQColor(RGBColor c)
{
    return QColor(RGBGetRValue(c), RGBGetGValue(c), RGBGetBValue(c));
}

// A monitor with a bar on each side, and the light the bars throw on the wall.
void SimView::PaintBars(QPainter& p)
{
    const std::vector<RGBColor> bars = show_limited ? BarColors() : EffectColors();
    const int    count = BarProtocol::LEDS_PER_BAR;
    const qreal  bar = 14, gap = 10, glow = std::max<qreal>(40, width() * 0.13);
    const qreal  w = std::min<qreal>(width() - 2 * (glow + bar + gap), (height() - 44) * 16 / 9.0), h = w * 9 / 16;
    const QRectF monitor((width() - w) / 2, (height() - h) / 2 - 6, w, h);
    const qreal  step = h / count;

    p.setPen(Qt::NoPen);
    for(int side = 0; side < 2; side++)
    {
        bool  left = side == 0;
        qreal x    = left ? monitor.left() - gap - bar : monitor.right() + gap;
        for(int row = 0; row < count; row++)
        {
            // The left bar runs from bottom to top, the right one from top to bottom.
            QColor color = ToQColor(bars[left ? count - 1 - row : count + row]);
            // Whole pixels, so that neighboring glows meet without a seam.
            int    y     = qRound(monitor.top() + row * step), next = qRound(monitor.top() + (row + 1) * step);

            QLinearGradient light(left ? x : x + bar, 0, left ? x - glow : x + bar + glow, 0);
            QColor near_bar = color, far = color;
            near_bar.setAlpha(120 * color.value() / 255);     // dark LEDs throw no light
            far.setAlpha(0);
            light.setColorAt(0, near_bar);
            light.setColorAt(1, far);
            p.setRenderHint(QPainter::Antialiasing, false);
            p.fillRect(QRectF(left ? x - glow : x + bar, y, glow, next - y), light);
            p.setRenderHint(QPainter::Antialiasing);
            p.setBrush(color);
            p.drawRoundedRect(QRectF(x, y, bar, next - y - 1), 2, 2);
        }
    }

    p.setPen(QPen(QColor(70, 70, 80), 2));
    p.setBrush(QColor(14, 14, 17));
    p.drawRoundedRect(monitor, 6, 6);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(50, 50, 58));
    p.drawRect(QRectF(monitor.center().x() - 12, monitor.bottom() + 1, 24, 10));
    p.drawRoundedRect(QRectF(monitor.center().x() - 45, monitor.bottom() + 10, 90, 5), 2, 2);
    p.setPen(QColor(120, 120, 132));
    p.drawText(monitor, Qt::AlignCenter, caption + "\nYour monitor");
}

void SimView::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(), QColor(24, 24, 28));
    if(!all_devices) return PaintBars(p);

    const qreal margin = 12, label = 18, side = 60;
    const qreal full   = width() - 2 * side;

    auto title = [&](const std::string& text, QPointF at)
    {
        p.setPen(QColor(170, 170, 180));
        p.drawText(at + QPointF(0, 12), QString::fromStdString(text));
        p.setPen(Qt::NoPen);
    };

    // The bars stand on both sides, as they do next to a monitor.
    std::vector<RGBColor> bars = show_limited ? BarColors() : EffectColors();
    const qreal           step = (height() - 2 * margin - label) / BarProtocol::LEDS_PER_BAR;
    title("Left", {margin, margin});
    title("Right", {width() - side + margin, margin});
    for(unsigned int i = 0; i < bars.size(); i++)
    {
        bool  left = i < BarProtocol::LEDS_PER_BAR;
        qreal row  = left ? BarProtocol::LEDS_PER_BAR - 1 - i : i - BarProtocol::LEDS_PER_BAR;
        p.setBrush(ToQColor(bars[i]));
        p.drawRoundedRect(QRectF(left ? margin : width() - margin - 26, margin + label + row * step, 26, step - 1), 2, 2);
    }

    qreal y = margin, x = side;
    for(size_t d = 1; d < devices.size(); d++)
    {
        SimDevice& device = devices[d];
        SimController*        c      = device.controller.get();
        std::vector<RGBColor> colors = c->Snapshot();
        zone_type             type   = c->GetZoneType(0);

        if(type == ZONE_TYPE_MATRIX)
        {
            unsigned int w = c->GetZoneMatrixMapWidth(0), h = c->GetZoneMatrixMapHeight(0);
            const unsigned int* map = c->GetZoneMatrixMapData(0);
            qreal cell = std::max<qreal>(4, std::min(full / w, (height() - 150 - 2 * margin) / h));

            title(c->GetName(), {side, y});
            y += label;
            for(unsigned int i = 0; i < w * h; i++)
            {
                if(map[i] >= colors.size()) continue;
                p.setBrush(ToQColor(colors[map[i]]));
                p.drawRoundedRect(QRectF(side + (i % w) * cell, y + (i / w) * cell, cell - 2, cell - 2), 3, 3);
            }
            y += h * cell + 6;
        }
        else if(type == ZONE_TYPE_LINEAR)
        {
            qreal cell = full / colors.size();
            title(c->GetName(), {side, y});
            y += label;
            for(size_t i = 0; i < colors.size(); i++)
            {
                p.setBrush(ToQColor(colors[i]));
                p.drawRect(QRectF(side + i * cell, y, cell - 1, 14));
            }
            y += 14 + 8;
        }
        else
        {
            const qreal size = 70;
            title(c->GetName(), {x, y});
            QPointF center(x + size / 2, y + label + size / 2);
            if(type == ZONE_TYPE_LINEAR_LOOP)
            {
                for(size_t i = 0; i < colors.size(); i++)
                {
                    double a = 2 * 3.14159265 * i / colors.size() - 3.14159265 / 2;
                    p.setBrush(ToQColor(colors[i]));
                    p.drawEllipse(center + QPointF(std::cos(a), std::sin(a)) * 28, 5, 5);
                }
            }
            else
            {
                p.setBrush(ToQColor(colors[0]));
                p.drawEllipse(center, 24, 24);
            }
            x += size + 30;
        }
    }
}
