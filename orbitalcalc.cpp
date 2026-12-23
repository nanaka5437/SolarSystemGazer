#include "orbitalcalc.h"
#include <QtMath>
#include <algorithm>
#include <cmath>
#include <limits>

static constexpr double kPi     = 3.14159265358979323846;
static constexpr double DEG2RAD = kPi / 180.0;

// ユリウス日への変換
double dateTimeToJD(const QDateTime &dt)
{
    if (!dt.isValid())
        return std::numeric_limits<double>::quiet_NaN();
    // QDateTimeのmsSinceEpoch (Unix epoch = JD 2440587.5) を利用
    qint64 ms = dt.toMSecsSinceEpoch();
    return ms / 86400000.0 + 2440587.5;
}

double currentJD()
{
    return dateTimeToJD(QDateTime::currentDateTimeUtc());
}

// ニュートン法でケプラー方程式を解く
double solveKepler(double M_rad, double e)
{
    if (!std::isfinite(M_rad) || !std::isfinite(e))
        return 0.0;
    // 楕円軌道範囲 [0, 1) にクランプしてゼロ除算・NaNを防止
    e = std::clamp(e, 0.0, 1.0 - 1e-12);

    // 高離心率時の収束安定化のため初期値を選択
    double E = (e > 0.8) ? kPi : M_rad;
    for (int i = 0; i < 100; ++i) {
        const double denom = 1.0 - e * std::cos(E);
        if (std::abs(denom) < 1e-15) break;
        const double dE = (M_rad - E + e * std::sin(E)) / denom;
        E += dE;
        if (std::abs(dE) < 1e-12) break;
    }
    return E;
}

// 角度を [-180, 180] 度に正規化
static double normalizeDeg(double deg)
{
    deg = std::fmod(deg, 360.0);
    if (deg > 180.0)  deg -= 360.0;
    if (deg < -180.0) deg += 360.0;
    return deg;
}

// 太陽中心黄道座標を計算
EclipticPos calcHelioEclipticPrecise(const OrbitalElements &elem, double jd)
{
    if (!std::isfinite(jd))
        return {};

    // J2000.0 からのユリウス世紀数
    const double T = (jd - 2451545.0) / 36525.0;

    // 軌道要素を時刻に応じて補間（離心率・軌道長半径の異常値をクランプ）
    const double a     = std::max(1e-6, elem.a0 + elem.da * T);
    const double e     = std::clamp(elem.e0 + elem.de * T, 0.0, 1.0 - 1e-12);
    const double I     = elem.I0     + elem.dI     * T;
    const double L     = elem.L0     + elem.dL     * T;
    const double wbar  = elem.wbar0  + elem.dwbar  * T;
    const double Omega = elem.Omega0 + elem.dOmega * T;

    // 近点引数 ω = w̄ - Ω
    const double omega = wbar - Omega;

    // 平均近点角 M = L - w̄, [-180, 180] に正規化
    const double M_deg = normalizeDeg(L - wbar);
    const double M_rad = M_deg * DEG2RAD;

    // ケプラー方程式を解いて離心近点角 E を得る
    const double E = solveKepler(M_rad, e);

    // 軌道面内座標
    const double xOrb = a * (std::cos(E) - e);
    const double yOrb = a * std::sqrt(std::max(0.0, 1.0 - e * e)) * std::sin(E);

    // 黄道座標系への回転
    // R_z(-Ω) * R_x(-I) * R_z(-ω) の逆を適用
    const double cosO = std::cos(Omega * DEG2RAD);
    const double sinO = std::sin(Omega * DEG2RAD);
    const double cosI = std::cos(I     * DEG2RAD);
    const double sinI = std::sin(I     * DEG2RAD);
    const double cosw = std::cos(omega * DEG2RAD);
    const double sinw = std::sin(omega * DEG2RAD);

    // 変換行列の各成分
    const double Px =  cosO * cosw - sinO * sinw * cosI;
    const double Py = -cosO * sinw - sinO * cosw * cosI;
    const double Qx =  sinO * cosw + cosO * sinw * cosI;
    const double Qy = -sinO * sinw + cosO * cosw * cosI;
    const double Rx =  sinw * sinI;
    const double Ry =  cosw * sinI;

    return {Px * xOrb + Py * yOrb,
            Qx * xOrb + Qy * yOrb,
            Rx * xOrb + Ry * yOrb};
}

QVector3D calcHelioEcliptic(const OrbitalElements &elem, double jd)
{
    const EclipticPos p = calcHelioEclipticPrecise(elem, jd);
    return QVector3D(static_cast<float>(p.x),
                     static_cast<float>(p.y),
                     static_cast<float>(p.z));
}
