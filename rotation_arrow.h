#pragma once
#include <QPainter>
#include <QPolygonF>
#include <QtMath>
#include <algorithm>
#include <cmath>

// 自転方向を示す円弧矢印（↺ / ↻ 相当）を QPainter で描く。
// ↺ (U+21BA) / ↻ (U+21BB) は Android の Qt フォールバックや WASM 同梱フォントに
// グリフが無く豆腐になるため、文字ではなく図形で描画する。
//   center    : 円弧の中心
//   radius    : 円弧の半径 [px]
//   clockwise : true = 時計回り（逆行）、false = 反時計回り（順行）
inline void drawRotationArrow(QPainter &p, const QPointF &center, double radius,
                              bool clockwise, const QColor &color)
{
    if (radius <= 0.0) return;

    p.save();
    p.setRenderHint(QPainter::Antialiasing);

    // 時計回りは反時計回りを中心で左右反転して描く
    if (clockwise) {
        p.translate(center);
        p.scale(-1.0, 1.0);
        p.translate(-center);
    }

    QPen pen(color, std::max(1.2, radius * 0.22));
    pen.setCapStyle(Qt::RoundCap);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);

    // 上（100°）から反時計回りに 270° 描き、右側（10°）で矢じりを付ける
    const double startDeg = 100.0;
    const double spanDeg  = 270.0;
    const QRectF rect(center.x() - radius, center.y() - radius, 2.0 * radius, 2.0 * radius);
    p.drawArc(rect, qRound(startDeg * 16.0), qRound(spanDeg * 16.0));

    // 終点と反時計回りの接線方向（画面座標は y 下向き）
    const double th = qDegreesToRadians(startDeg + spanDeg);
    const QPointF tip(center.x() + radius * std::cos(th), center.y() - radius * std::sin(th));
    const QPointF dir(-std::sin(th), -std::cos(th));
    const QPointF nrm(-dir.y(), dir.x());
    const double hs = radius * 0.75;

    QPolygonF head;
    head << tip + dir * (hs * 0.6)
         << tip - dir * (hs * 0.4) + nrm * (hs * 0.55)
         << tip - dir * (hs * 0.4) - nrm * (hs * 0.55);
    p.setPen(Qt::NoPen);
    p.setBrush(color);
    p.drawPolygon(head);

    p.restore();
}
