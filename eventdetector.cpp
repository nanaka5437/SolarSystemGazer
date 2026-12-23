#include "eventdetector.h"
#include "planetdata.h"
#include "orbitalcalc.h"
#include <QtMath>
#include <cmath>
#include <algorithm>
#include <utility>

static constexpr double kRadToDeg = 180.0 / 3.14159265358979323846;

// 角度差を (−180, 180] 度に正規化
static double wrapDeg(double deg)
{
    while (deg >  180.0) deg -= 360.0;
    while (deg <= -180.0) deg += 360.0;
    return deg;
}

// 地球から見た太陽の黄経 [度]
static double sunLongitude(const EclipticPos &earth)
{
    return std::atan2(-earth.y, -earth.x) * kRadToDeg;
}

// 事前に計算した地球位置・太陽黄経を使って地心黄経差を返す (−180, 180] 度
static double calcElongWithEarth(const OrbitalElements &elem, double jd,
                                 const EclipticPos &earth, double lSun)
{
    const EclipticPos body = calcHelioEclipticPrecise(elem, jd);
    return wrapDeg(std::atan2(body.y - earth.y, body.x - earth.x) * kRadToDeg - lSun);
}

// 3次元地心角距離（太陽方向ベクトルと天体方向ベクトルのなす角）を返す [0, 180] 度
// 最大離角の付近は変化がごく小さく、単精度では頂点の時刻が数時間ずれるため倍精度で計算する
static double calcElong3D(const OrbitalElements &elem, double jd)
{
    const EclipticPos earth = calcHelioEclipticPrecise(getPlanets()[2].elem, jd);
    const EclipticPos body  = calcHelioEclipticPrecise(elem, jd);

    const double ex = -earth.x;
    const double ey = -earth.y;
    const double ez = -earth.z;
    const double gx = body.x - earth.x;
    const double gy = body.y - earth.y;
    const double gz = body.z - earth.z;

    const double cx = ey * gz - ez * gy;
    const double cy = ez * gx - ex * gz;
    const double cz = ex * gy - ey * gx;

    return std::atan2(std::sqrt(cx * cx + cy * cy + cz * cz),
                      ex * gx + ey * gy + ez * gz) * kRadToDeg;
}

// 黄金分割探索で区間 [jdA, jdB] 上の 3次元最大離角時刻と離角を求める
static std::pair<double, double> refineGreatestElong3D(const OrbitalElements &elem,
                                                       double jdA, double jdB)
{
    static constexpr double kInvPhi = 0.6180339887498948482; // (sqrt(5)-1)/2
    double a = jdA;
    double b = jdB;
    double c = b - kInvPhi * (b - a);
    double d = a + kInvPhi * (b - a);
    double fc = calcElong3D(elem, c);
    double fd = calcElong3D(elem, d);

    for (int iter = 0; iter < 40 && (b - a) > 1e-4; ++iter) {
        if (fc < fd) {
            a  = c;
            c  = d;
            fc = fd;
            d  = a + kInvPhi * (b - a);
            fd = calcElong3D(elem, d);
        } else {
            b  = d;
            d  = c;
            fd = fc;
            c  = b - kInvPhi * (b - a);
            fc = calcElong3D(elem, c);
        }
    }
    const double jdBest = 0.5 * (a + b);
    return {jdBest, calcElong3D(elem, jdBest)};
}

static bool isInner(int idx) { return idx == 0 || idx == 1; }  // 水星・金星

// 合・衝の境界を区別するしきい値
// 0° 通過 (合) ならば |prev|+|curr| が小さく、±180° 通過 (衝) なら大きい
static constexpr double CROSS_THRESH = 45.0;

// 二分探索で区間 [jdA, jdB] 内の黄経差が targetDeg（合: 0°、衝: 180°）になる時刻を求める
static double refineCrossing(const OrbitalElements &elem, double targetDeg,
                             double jdA, double jdB)
{
    const auto offset = [&](double jd) {
        const EclipticPos earth = calcHelioEclipticPrecise(getPlanets()[2].elem, jd);
        return wrapDeg(calcElongWithEarth(elem, jd, earth, sunLongitude(earth)) - targetDeg);
    };

    const bool startsNegative = offset(jdA) < 0.0;
    while (jdB - jdA > 1e-5) {
        const double mid = 0.5 * (jdA + jdB);
        if ((offset(mid) < 0.0) == startsNegative)
            jdA = mid;
        else
            jdB = mid;
    }
    return 0.5 * (jdA + jdB);
}

// 1ステップ間の 0° / ±180° 通過を判定し、正確な通過時刻を求める
static bool detectCrossing(const OrbitalElements &elem, double prev, double curr,
                           double prevJD, double jd,
                           double &jdOut, bool &isConjunctionOut)
{
    const bool crossed = (prev < 0.0 && curr >= 0.0) || (prev > 0.0 && curr <= 0.0);
    if (!crossed) return false;

    isConjunctionOut = std::abs(prev) + std::abs(curr) < CROSS_THRESH;
    jdOut = refineCrossing(elem, isConjunctionOut ? 0.0 : 180.0, prevJD, jd);
    return true;
}

QVector<AstroEvent> detectEvents(double startJD, double endJD, bool includeDwarfs)
{
    QVector<AstroEvent> events;
    if (!std::isfinite(startJD) || !std::isfinite(endJD) || endJD <= startJD)
        return events;
    // 異常な巨大スパンによる UI フリーズを防止（最大1000年）
    static constexpr double kMaxSpanDays = 365250.0;
    if (endJD - startJD > kMaxSpanDays)
        return events;

    const auto &planets = getPlanets();
    const auto &dwarfs  = getDwarfPlanets();
    const int N         = planets.size();
    const int M         = includeDwarfs ? dwarfs.size() : 0;

    auto evalEarth = [&](double jd, EclipticPos &earthOut, double &lSunOut) {
        earthOut = calcHelioEclipticPrecise(planets[2].elem, jd);
        lSunOut  = sunLongitude(earthOut);
    };

    EclipticPos earth;
    double lSun = 0.0;
    evalEarth(startJD, earth, lSun);

    // 各惑星の直前ステップの黄経差を保持
    QVector<double> prev1(N, 0.0);
    for (int i = 0; i < N; ++i) {
        if (i == 2) continue;
        prev1[i] = calcElongWithEarth(planets[i].elem, startJD, earth, lSun);
    }

    // 内惑星の直前2ステップの3次元離角
    double elong2[2] = {}, elong1[2] = {};
    for (int i = 0; i < 2; ++i)
        elong2[i] = elong1[i] = calcElong3D(planets[i].elem, startJD);

    QVector<double> dp1(M, 0.0);
    for (int i = 0; i < M; ++i)
        dp1[i] = calcElongWithEarth(dwarfs[i].elem, startJD, earth, lSun);

    double prev2JD = startJD;
    double prev1JD = startJD;
    int stepCount  = 0;

    auto processStep = [&](double jd) {
        if (jd <= prev1JD) return;

        evalEarth(jd, earth, lSun);

        for (int i = 0; i < N; ++i) {
            if (i == 2) continue;

            const double curr = calcElongWithEarth(planets[i].elem, jd, earth, lSun);
            const double prev = prev1[i];

            // ─── 合・衝の検出（0° または ±180° の通過） ───────────────
            double jd_ev = 0.0;
            bool isConj  = false;
            if (detectCrossing(planets[i].elem, prev, curr, prev1JD, jd, jd_ev, isConj)) {
                if (isConj) {
                    if (isInner(i)) {
                        const QVector3D eEv = calcHelioEcliptic(planets[2].elem, jd_ev);
                        const QVector3D pEv = calcHelioEcliptic(planets[i].elem, jd_ev);
                        const bool inferior = (pEv - eEv).length() < eEv.length();
                        events.append({jd_ev, i,
                            inferior ? EventType::InferiorConjunction
                                     : EventType::SuperiorConjunction,
                            0.0});
                    } else {
                        events.append({jd_ev, i, EventType::Conjunction, 0.0});
                    }
                } else if (!isInner(i)) {
                    events.append({jd_ev, i, EventType::Opposition, 0.0});
                }
            }

            // ─── 内惑星の最大離角検出（3次元角距離で1日未満を精密探索） ──
            // 探索区間に頂点が必ず入るよう、精密探索と同じ3次元離角の増減で判定する
            if (isInner(i)) {
                const double elong = calcElong3D(planets[i].elem, jd);
                if (stepCount >= 1 && elong1[i] > elong2[i] && elong <= elong1[i]) {
                    const auto [jdBest, degBest] = refineGreatestElong3D(planets[i].elem, prev2JD, jd);
                    events.append({jdBest, i,
                        prev > 0.0 ? EventType::GreatestElongEast
                                   : EventType::GreatestElongWest,
                        degBest});
                }
                elong2[i] = elong1[i];
                elong1[i] = elong;
            }

            prev1[i] = curr;
        }

        // ── 矮小惑星（外惑星扱い: 合・衝のみ）────────────────────────
        for (int i = 0; i < M; ++i) {
            const double curr = calcElongWithEarth(dwarfs[i].elem, jd, earth, lSun);
            const double prev = dp1[i];

            double jd_ev = 0.0;
            bool isConj  = false;
            if (detectCrossing(dwarfs[i].elem, prev, curr, prev1JD, jd, jd_ev, isConj)) {
                events.append({jd_ev, N + i,
                    isConj ? EventType::Conjunction : EventType::Opposition,
                    0.0});
            }
            dp1[i] = curr;
        }

        prev2JD = prev1JD;
        prev1JD = jd;
        ++stepCount;
    };

    for (double jd = startJD + 1.0; jd <= endJD; jd += 1.0)
        processStep(jd);

    // 末尾の1日未満の端数区間も漏れなく評価
    if (prev1JD < endJD)
        processStep(endJD);

    std::sort(events.begin(), events.end(), [](const AstroEvent &a, const AstroEvent &b) {
        return a.jd < b.jd;
    });

    return events;
}

QString eventTypeName(EventType t)
{
    switch (t) {
    case EventType::Conjunction:         return "合";
    case EventType::SuperiorConjunction: return "外合";
    case EventType::Opposition:          return "衝";
    case EventType::InferiorConjunction: return "内合";
    case EventType::GreatestElongEast:   return "東方最大離角";
    case EventType::GreatestElongWest:   return "西方最大離角";
    }
    return "";
}
