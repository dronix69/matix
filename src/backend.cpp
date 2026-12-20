#include "backend.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFont>
#include <QGuiApplication>
#include <QImageReader>
#include <QPageLayout>
#include <QPageSize>
#include <QPainter>
#include <QPdfWriter>
#include <QPen>
#include <QSvgRenderer>
#include <QVariantMap>
#include <algorithm>
#include <cmath>

namespace {

constexpr double kPi = 3.14159265358979323846;

struct Oklab {
    double L = 0.0, a = 0.0, b = 0.0;
};

struct Oklch {
    double L = 0.0, C = 0.0, h = 0.0;
};

double srgbToLinear(double c) {
    return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4);
}

double linearToSrgb(double c) {
    c = qBound(0.0, c, 1.0);
    return c <= 0.0031308 ? 12.92 * c : 1.055 * std::pow(c, 1.0 / 2.4) - 0.055;
}

double relativeLuminance(const QColor &color) {
    return 0.2126 * srgbToLinear(color.redF()) + 0.7152 * srgbToLinear(color.greenF()) +
           0.0722 * srgbToLinear(color.blueF());
}

Oklab rgbToOklab(const QColor &color) {
    const double r = srgbToLinear(color.redF());
    const double g = srgbToLinear(color.greenF());
    const double b = srgbToLinear(color.blueF());
    const double l = 0.4122214708 * r + 0.5363325363 * g + 0.0514459929 * b;
    const double m = 0.2119034982 * r + 0.6806995451 * g + 0.1073969566 * b;
    const double s = 0.0883024619 * r + 0.2817188376 * g + 0.6299787005 * b;
    const double l_ = std::cbrt(l), m_ = std::cbrt(m), s_ = std::cbrt(s);
    return {0.2104542553 * l_ + 0.7936177850 * m_ - 0.0040720468 * s_,
            1.9779984951 * l_ - 2.4285922050 * m_ + 0.4505937099 * s_,
            0.0259040371 * l_ + 0.7827717662 * m_ - 0.8086757660 * s_};
}

bool oklabToLinearRgb(const Oklab &lab, double &r, double &g, double &b) {
    const double l_ = lab.L + 0.3963377774 * lab.a + 0.2158037573 * lab.b;
    const double m_ = lab.L - 0.1055613458 * lab.a - 0.0638541728 * lab.b;
    const double s_ = lab.L - 0.0894841775 * lab.a - 1.2914855480 * lab.b;
    const double l = l_ * l_ * l_, m = m_ * m_ * m_, s = s_ * s_ * s_;
    r = +4.0767416621 * l - 3.3077115913 * m + 0.2309699292 * s;
    g = -1.2684380046 * l + 2.6097574011 * m - 0.3413193965 * s;
    b = -0.0041960863 * l - 0.7034186147 * m + 1.7076147010 * s;
    const double eps = 1e-5;
    return r >= -eps && r <= 1.0 + eps && g >= -eps && g <= 1.0 + eps && b >= -eps && b <= 1.0 + eps;
}

QColor oklabToColor(const Oklab &lab) {
    double r = 0.0, g = 0.0, b = 0.0;
    if (!oklabToLinearRgb(lab, r, g, b)) {
        Oklab candidate = lab;
        for (int i = 0; i < 40; ++i) {
            candidate.a *= 0.92;
            candidate.b *= 0.92;
            if (oklabToLinearRgb(candidate, r, g, b))
                break;
        }
    }
    return QColor::fromRgbF(linearToSrgb(qBound(0.0, r, 1.0)), linearToSrgb(qBound(0.0, g, 1.0)),
                            linearToSrgb(qBound(0.0, b, 1.0)));
}

Oklch toOklch(const QColor &color) {
    const Oklab lab = rgbToOklab(color);
    Oklch result;
    result.L = lab.L;
    result.C = std::hypot(lab.a, lab.b);
    result.h = result.C > 1e-9 ? std::atan2(lab.b, lab.a) * 180.0 / kPi : 0.0;
    if (result.h < 0.0)
        result.h += 360.0;
    return result;
}

QColor fromOklch(double L, double C, double hueDegrees) {
    const double rad = hueDegrees * kPi / 180.0;
    return oklabToColor({qBound(0.0, L, 1.0), C * std::cos(rad), C * std::sin(rad)});
}

double hueDistance(double a, double b) {
    double d = std::fmod(std::fabs(a - b), 360.0);
    if (d > 180.0)
        d = 360.0 - d;
    return d;
}

QColor bestForeground(const QColor &background) {
    const QColor white("#FFFFFF"), black("#000000");
    return Backend::contrastRatio(white, background) >= Backend::contrastRatio(black, background) ? white : black;
}

// Moves lightness in OKLCH until the color meets minRatio against background.
QColor adjustForContrast(const QColor &base, const QColor &background, double minRatio, bool goDarker) {
    if (Backend::contrastRatio(base, background) >= minRatio - 1e-6)
        return base;
    const Oklch lch = toOklch(base);
    for (int i = 1; i <= 160; ++i) {
        const double L = lch.L + (goDarker ? -1.0 : 1.0) * 0.006 * i;
        if (L < 0.02 || L > 0.995)
            break;
        const QColor candidate = fromOklch(L, lch.C, lch.h);
        if (Backend::contrastRatio(candidate, background) >= minRatio - 1e-6)
            return candidate;
    }
    return goDarker ? QColor("#000000") : QColor("#FFFFFF");
}

struct RawBrand {
    QColor primary, secondary, accent;
};

RawBrand computeAutoBrand(const QVector<ExtractedColor> &source) {
    struct Item {
        QColor color;
        double share;
        Oklch lch;
    };
    QVector<Item> items;
    double maxChroma = 0.0;
    for (const auto &entry : source) {
        const Oklch lch = toOklch(entry.color);
        items.append({entry.color, entry.share, lch});
        maxChroma = std::max(maxChroma, lch.C);
    }

    // Monochrome logo: use its darkest meaningful tone as the brand base.
    if (maxChroma < 0.04) {
        int pick = -1;
        double bestL = 2.0;
        for (int i = 0; i < items.size(); ++i) {
            if (items[i].share < 0.02)
                continue;
            if (items[i].lch.L < bestL) {
                bestL = items[i].lch.L;
                pick = i;
            }
        }
        if (pick < 0)
            pick = 0;
        const double L = qBound(0.18, items[pick].lch.L, 0.34);
        const double C = qMin(items[pick].lch.C, 0.015);
        const double h = items[pick].lch.C > 0.003 ? items[pick].lch.h : 0.0;
        RawBrand brand;
        brand.primary = fromOklch(L, C, h);
        brand.secondary = fromOklch(0.50, qMin(C + 0.004, 0.015), h);
        brand.accent = fromOklch(0.63, qMin(C + 0.006, 0.018), h);
        return brand;
    }

    // Primary: frequent, chromatic, with a usable mid lightness.
    int primaryIndex = 0;
    double bestScore = -1.0;
    for (int i = 0; i < items.size(); ++i) {
        const Item &it = items[i];
        const double chromaScore = it.lch.C > 0.035 ? 0.35 + it.lch.C * 3.0 : 0.12;
        const double lightnessScore =
            1.0 - 0.85 * std::pow(qMin(1.0, std::fabs(it.lch.L - 0.56) / 0.44), 1.5);
        const double score = std::sqrt(qMax(0.0001, it.share)) * chromaScore * qMax(0.05, lightnessScore);
        if (score > bestScore) {
            bestScore = score;
            primaryIndex = i;
        }
    }
    const Item primary = items[primaryIndex];
    RawBrand brand;
    brand.primary = primary.color;

    // Secondary: another distinct hue found in the image, else analogous.
    int secondaryIndex = -1;
    double secondaryScore = -1.0;
    for (int i = 0; i < items.size(); ++i) {
        if (i == primaryIndex)
            continue;
        const Item &it = items[i];
        if (it.lch.C < 0.045)
            continue;
        if (hueDistance(it.lch.h, primary.lch.h) < 28.0)
            continue;
        const double score = it.share * it.lch.C;
        if (score > secondaryScore) {
            secondaryScore = score;
            secondaryIndex = i;
        }
    }
    if (secondaryIndex >= 0) {
        brand.secondary = items[secondaryIndex].color;
    } else {
        brand.secondary = fromOklch(primary.lch.L, qBound(0.05, primary.lch.C * 0.7, 0.15),
                                     std::fmod(primary.lch.h + 38.0, 360.0));
    }

    // Accent: another vivid, hue-distinct color, else derived.
    const double secondaryHue = toOklch(brand.secondary).h;
    int accentIndex = -1;
    double accentScore = -1.0;
    for (int i = 0; i < items.size(); ++i) {
        if (i == primaryIndex || i == secondaryIndex)
            continue;
        const Item &it = items[i];
        if (it.lch.C < 0.05)
            continue;
        if (it.lch.L < 0.12 || it.lch.L > 0.94)
            continue;
        if (hueDistance(it.lch.h, primary.lch.h) < 42.0)
            continue;
        if (hueDistance(it.lch.h, secondaryHue) < 28.0)
            continue;
        const double score = it.share * it.lch.C;
        if (score > accentScore) {
            accentScore = score;
            accentIndex = i;
        }
    }
    if (accentIndex >= 0) {
        brand.accent = items[accentIndex].color;
    } else {
        double accentHue = std::fmod(primary.lch.h + 180.0, 360.0);
        if (hueDistance(accentHue, secondaryHue) < 30.0)
            accentHue = std::fmod(primary.lch.h + 120.0, 360.0);
        brand.accent = fromOklch(primary.lch.L < 0.62 ? 0.64 : 0.52,
                                 qBound(0.07, primary.lch.C * 0.95, 0.20), accentHue);
    }
    return brand;
}

struct RoleName {
    const char *key;
    const char *label;
};

const RoleName kRoleNames[] = {
    {"primary", "Primary"},
    {"primaryHover", "Primary hover"},
    {"onPrimary", "Text on primary"},
    {"secondary", "Secondary"},
    {"accent", "Accent"},
    {"background", "Background"},
    {"surface", "Surface"},
    {"border", "Border"},
    {"text", "Text"},
    {"textMuted", "Muted text"},
    {"success", "Success"},
    {"warning", "Warning"},
    {"error", "Error"},
    {"info", "Info"},
};

bool isKnownRole(const QString &key) {
    for (const auto &name : kRoleNames)
        if (key == QLatin1String(name.key))
            return true;
    return false;
}

} // namespace

Backend::Backend(QObject *parent) : QObject(parent) {
    m_statusTimer.setSingleShot(true);
    m_statusTimer.setInterval(4000);
    connect(&m_statusTimer, &QTimer::timeout, this, [this] {
        if (m_statusMessage.isEmpty())
            return;
        m_statusMessage.clear();
        emit statusChanged();
    });
}

QUrl Backend::imageUrl() const {
    return m_imagePath.isEmpty() ? QUrl() : QUrl::fromLocalFile(m_imagePath);
}

QString Backend::imageName() const {
    return m_imagePath.isEmpty() ? QString() : QFileInfo(m_imagePath).fileName();
}

QString Backend::colorHex(const QColor &color) {
    return color.name(QColor::HexRgb).toUpper();
}

QString Backend::roleKeyAt(int index) {
    if (index < 0 || index >= roleCount())
        return {};
    return QString::fromLatin1(kRoleNames[index].key);
}

int Backend::roleCount() {
    return static_cast<int>(sizeof(kRoleNames) / sizeof(kRoleNames[0]));
}

QString Backend::roleLabel(const QString &key) {
    for (const auto &name : kRoleNames)
        if (key == QLatin1String(name.key))
            return QCoreApplication::translate("Backend", name.label);
    return key;
}

double Backend::contrastRatio(const QColor &a, const QColor &b) {
    const double la = relativeLuminance(a);
    const double lb = relativeLuminance(b);
    return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}

QVariantList Backend::sourceColors() const {
    QVariantList list;
    for (const auto &entry : m_source) {
        QVariantMap map;
        map.insert("hex", colorHex(entry.color));
        map.insert("share", std::round(entry.share * 1000.0) / 10.0); // percentage
        map.insert("r", entry.color.red());
        map.insert("g", entry.color.green());
        map.insert("b", entry.color.blue());
        list.append(map);
    }
    return list;
}

QVariantList Backend::roles() const {
    QVariantList list;
    for (const auto &role : m_roles) {
        QVariantMap map;
        map.insert("key", role.key);
        map.insert("hex", colorHex(role.color));
        map.insert("rgb", QStringLiteral("%1, %2, %3")
                               .arg(role.color.red())
                               .arg(role.color.green())
                               .arg(role.color.blue()));
        map.insert("r", role.color.red());
        map.insert("g", role.color.green());
        map.insert("b", role.color.blue());
        map.insert("foreground", colorHex(bestForeground(role.color)));
        map.insert("overridden", role.overridden);
        list.append(map);
    }
    return list;
}

QStringList Backend::overriddenRoles() const {
    QStringList list;
    for (const auto &name : kRoleNames) {
        const QString key = QString::fromLatin1(name.key);
        if (m_overrides.contains(key) && !m_source.isEmpty())
            list.append(key);
    }
    return list;
}

void Backend::setStatus(const QString &message) {
    m_statusMessage = message;
    emit statusChanged();
    if (!message.isEmpty())
        m_statusTimer.start();
}

void Backend::setSelectedRole(const QString &role) {
    if (role == m_selectedRole)
        return;
    m_selectedRole = role;
    emit selectedRoleChanged();
}

void Backend::setDarkMode(bool dark) {
    if (m_darkMode == dark)
        return;
    m_darkMode = dark;
    if (!m_source.isEmpty())
        rebuildPalette();
    emit modeChanged();
}

void Backend::rebuildPalette() {
    m_roles = buildPalette(m_source, m_overrides, m_darkMode);
    emit paletteChanged();
}

QString Backend::normalizeLocalPath(const QString &pathOrUrl) {
    QString path = pathOrUrl.trimmed();
    if (path.startsWith("file:", Qt::CaseInsensitive)) {
        const QUrl url(path);
        if (url.isLocalFile())
            return url.toLocalFile();
    }
    if (path.startsWith('~'))
        path = QDir::homePath() + path.mid(1);
    return path;
}

QImage Backend::loadImageFile(const QString &path, QString *error) {
    const QFileInfo info(path);
    if (path.isEmpty() || !info.exists() || !info.isFile()) {
        if (error)
            *error = QCoreApplication::translate("Backend", "File not found");
        return {};
    }

    if (path.endsWith(".svg", Qt::CaseInsensitive) || path.endsWith(".svgz", Qt::CaseInsensitive)) {
        QSvgRenderer renderer(path);
        if (!renderer.isValid()) {
            if (error)
                *error = QCoreApplication::translate("Backend", "Invalid SVG image");
            return {};
        }
        QSize size = renderer.defaultSize();
        if (!size.isValid() || size.isEmpty())
            size = QSize(512, 512);
        size.scale(512, 512, Qt::KeepAspectRatio);
        if (size.isEmpty())
            size = QSize(512, 512);
        QImage image(size, QImage::Format_ARGB32);
        image.fill(Qt::transparent);
        QPainter painter(&image);
        renderer.render(&painter);
        painter.end();
        return image.convertToFormat(QImage::Format_ARGB32);
    }

    QImageReader reader(path);
    reader.setAutoTransform(true);
    const QSize size = reader.size();
    if (size.isValid() && (size.width() > 1024 || size.height() > 1024))
        reader.setScaledSize(size.scaled(1024, 1024, Qt::KeepAspectRatio));
    QImage image = reader.read();
    if (image.isNull()) {
        if (error)
            *error = reader.errorString();
        return {};
    }
    return image;
}

QVector<ExtractedColor> Backend::extractColors(const QImage &image, int maxColors) {
    QVector<ExtractedColor> result;
    if (image.isNull() || maxColors < 1)
        return result;

    QImage img = image;
    if (img.width() > 160 || img.height() > 160)
        img = img.scaled(160, 160, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    img = img.convertToFormat(QImage::Format_RGBA8888);

    // Coarse 5-bit/channel histogram (32768 bins) accumulating exact color sums.
    struct Bin {
        double r = 0.0, g = 0.0, b = 0.0, w = 0.0;
    };
    QHash<quint32, Bin> histogram;
    double totalWeight = 0.0;
    for (int y = 0; y < img.height(); ++y) {
        const uchar *line = img.constScanLine(y);
        for (int x = 0; x < img.width(); ++x) {
            const int r = line[x * 4], g = line[x * 4 + 1], b = line[x * 4 + 2], a = line[x * 4 + 3];
            if (a < 128)
                continue;
            const double w = a / 255.0;
            const quint32 key = (static_cast<quint32>(r >> 3) << 10) |
                                (static_cast<quint32>(g >> 3) << 5) | static_cast<quint32>(b >> 3);
            Bin &bin = histogram[key];
            bin.r += r * w;
            bin.g += g * w;
            bin.b += b * w;
            bin.w += w;
            totalWeight += w;
        }
    }
    if (totalWeight <= 0.0)
        return result;

    struct Entry {
        QColor color;
        Oklab lab;
        double w = 0.0;
    };
    QVector<Entry> entries;
    entries.reserve(histogram.size());
    for (auto it = histogram.constBegin(); it != histogram.constEnd(); ++it) {
        const Bin &bin = it.value();
        if (bin.w <= 0.0)
            continue;
        const QColor mean(qBound(0, qRound(bin.r / bin.w), 255), qBound(0, qRound(bin.g / bin.w), 255),
                          qBound(0, qRound(bin.b / bin.w), 255));
        entries.append({mean, rgbToOklab(mean), bin.w});
    }
    if (entries.isEmpty())
        return result;

    if (entries.size() <= maxColors) {
        std::sort(entries.begin(), entries.end(), [](const Entry &a, const Entry &b) { return a.w > b.w; });
        for (const Entry &entry : entries)
            result.append({entry.color, entry.w / totalWeight});
        return result;
    }

    const int k = qMin(maxColors, entries.size());
    QVector<Oklab> centers;
    centers.reserve(k);

    // Deterministic seeding: most frequent color, then farthest weighted color.
    int first = 0;
    for (int i = 1; i < entries.size(); ++i)
        if (entries[i].w > entries[first].w)
            first = i;
    centers.append(entries[first].lab);
    QVector<bool> seeded(entries.size(), false);
    seeded[first] = true;
    while (centers.size() < k) {
        int best = -1;
        double bestScore = 0.0;
        for (int i = 0; i < entries.size(); ++i) {
            if (seeded[i])
                continue;
            double minDist = 1e9;
            for (const Oklab &center : centers) {
                const double dL = entries[i].lab.L - center.L;
                const double da = entries[i].lab.a - center.a;
                const double db = entries[i].lab.b - center.b;
                minDist = std::min(minDist, dL * dL + da * da + db * db);
            }
            const double score = entries[i].w * minDist;
            if (score > bestScore) {
                bestScore = score;
                best = i;
            }
        }
        if (best < 0 || bestScore <= 1e-14)
            break;
        centers.append(entries[best].lab);
        seeded[best] = true;
    }

    const int clusterCount = centers.size();
    QVector<double> clusterWeight(clusterCount, 0.0);
    QVector<Oklab> sums(clusterCount);
    for (int iteration = 0; iteration < 30; ++iteration) {
        std::fill(clusterWeight.begin(), clusterWeight.end(), 0.0);
        std::fill(sums.begin(), sums.end(), Oklab{});
        for (const Entry &entry : entries) {
            int nearest = 0;
            double bestDist = 1e9;
            for (int c = 0; c < clusterCount; ++c) {
                const double dL = entry.lab.L - centers[c].L;
                const double da = entry.lab.a - centers[c].a;
                const double db = entry.lab.b - centers[c].b;
                const double dist = dL * dL + da * da + db * db;
                if (dist < bestDist) {
                    bestDist = dist;
                    nearest = c;
                }
            }
            clusterWeight[nearest] += entry.w;
            sums[nearest].L += entry.lab.L * entry.w;
            sums[nearest].a += entry.lab.a * entry.w;
            sums[nearest].b += entry.lab.b * entry.w;
        }
        double maxShift = 0.0;
        for (int c = 0; c < clusterCount; ++c) {
            if (clusterWeight[c] <= 0.0)
                continue;
            Oklab next{sums[c].L / clusterWeight[c], sums[c].a / clusterWeight[c],
                       sums[c].b / clusterWeight[c]};
            const double shift = std::fabs(next.L - centers[c].L) + std::fabs(next.a - centers[c].a) +
                                 std::fabs(next.b - centers[c].b);
            maxShift = std::max(maxShift, shift);
            centers[c] = next;
        }
        if (maxShift < 1e-5)
            break;
    }

    for (int c = 0; c < clusterCount; ++c) {
        if (clusterWeight[c] <= 0.0)
            continue;
        QColor color = oklabToColor(centers[c]);
        color.setAlpha(255);
        result.append({color, clusterWeight[c] / totalWeight});
    }
    std::sort(result.begin(), result.end(),
              [](const ExtractedColor &a, const ExtractedColor &b) { return a.share > b.share; });

    // K-means on real images leaves tiny clusters from anti-aliased edges and
    // near-duplicate clusters; drop the noise, merge close colors, renormalize.
    QVector<ExtractedColor> cleaned;
    for (const auto &entry : result) {
        if (entry.share < 0.02)
            continue;
        bool merged = false;
        for (auto &kept : cleaned) {
            const Oklab a = rgbToOklab(kept.color);
            const Oklab b = rgbToOklab(entry.color);
            const double dL = a.L - b.L, da = a.a - b.a, db = a.b - b.b;
            if (std::sqrt(dL * dL + da * da + db * db) < 0.045) {
                kept.share += entry.share;
                merged = true;
                break;
            }
        }
        if (!merged)
            cleaned.append(entry);
    }
    if (cleaned.isEmpty())
        cleaned = result;
    double cleanedTotal = 0.0;
    for (const auto &entry : cleaned)
        cleanedTotal += entry.share;
    if (cleanedTotal <= 0.0)
        return result;
    for (auto &entry : cleaned)
        entry.share /= cleanedTotal;
    if (cleaned.size() > maxColors)
        cleaned.resize(maxColors);
    return cleaned;
}

QVector<PaletteRole> Backend::buildPalette(const QVector<ExtractedColor> &source,
                                           const QHash<QString, QColor> &overrides, bool darkMode) {
    QVector<PaletteRole> roles;
    if (source.isEmpty())
        return roles;

    const RawBrand raw = computeAutoBrand(source);
    const QColor basePrimary = overrides.value("primary", raw.primary);
    const Oklch p = toOklch(basePrimary);

    const QColor autoBg = fromOklch(darkMode ? 0.16 : 0.985, darkMode ? 0.012 : 0.006, p.h);
    const QColor bg = overrides.value("background", autoBg);
    const bool bgIsLight = relativeLuminance(bg) > 0.30;
    const QColor autoSurface =
        fromOklch(bgIsLight ? 0.962 : 0.215, bgIsLight ? 0.009 : 0.014, p.h);
    const QColor autoBorder = fromOklch(bgIsLight ? 0.885 : 0.335, bgIsLight ? 0.012 : 0.018, p.h);
    const QColor surface = overrides.value("surface", autoSurface);
    const bool surfaceIsLight = relativeLuminance(surface) > 0.30;

    QColor autoText = fromOklch(bgIsLight ? 0.22 : 0.96, bgIsLight ? 0.018 : 0.007, p.h);
    autoText = adjustForContrast(autoText, bg, 7.0, bgIsLight);
    if (surfaceIsLight == bgIsLight && contrastRatio(autoText, surface) < 7.0)
        autoText = adjustForContrast(autoText, surface, 7.0, surfaceIsLight);
    QColor autoMuted = fromOklch(bgIsLight ? 0.46 : 0.74, bgIsLight ? 0.022 : 0.020, p.h);
    autoMuted = adjustForContrast(autoMuted, bg, 4.5, bgIsLight);
    if (surfaceIsLight == bgIsLight && contrastRatio(autoMuted, surface) < 4.5)
        autoMuted = adjustForContrast(autoMuted, surface, 4.5, surfaceIsLight);

    // Keep brand colors faithful; move lightness only when needed to reach the
    // 3:1 non-text UI contrast on the active background.
    const QColor adjustedPrimary =
        adjustForContrast(raw.primary, bg, 3.0, relativeLuminance(bg) > relativeLuminance(raw.primary));
    const QColor adjustedSecondary =
        adjustForContrast(raw.secondary, bg, 3.0, relativeLuminance(bg) > relativeLuminance(raw.secondary));
    const QColor adjustedAccent =
        adjustForContrast(raw.accent, bg, 3.0, relativeLuminance(bg) > relativeLuminance(raw.accent));
    const QColor finalPrimary = overrides.value("primary", adjustedPrimary);

    const Oklch finalPrimaryLch = toOklch(finalPrimary);
    const bool darkenHover = relativeLuminance(bg) > relativeLuminance(finalPrimary);
    const QColor autoHover = fromOklch(qBound(0.0, finalPrimaryLch.L + (darkenHover ? -0.06 : 0.06), 1.0),
                                       finalPrimaryLch.C, finalPrimaryLch.h);
    const QColor autoOnPrimary = bestForeground(finalPrimary);

    struct SemanticSpec {
        const char *key;
        double hue;
        double chroma;
    };
    static const SemanticSpec semanticSpecs[] = {
        {"success", 145.0, 0.15},
        {"warning", 75.0, 0.16},
        {"error", 27.0, 0.19},
        {"info", 245.0, 0.14},
    };
    QHash<QString, QColor> autoSemantic;
    for (const auto &spec : semanticSpecs) {
        const double startL = bgIsLight ? 0.58 : 0.74;
        QColor candidate = fromOklch(startL, spec.chroma, spec.hue);
        candidate = adjustForContrast(candidate, bg, 4.5, relativeLuminance(bg) > relativeLuminance(candidate));
        autoSemantic.insert(QString::fromLatin1(spec.key), candidate);
    }

    auto add = [&](const QString &key, const QColor &autoColor) {
        const bool overridden = overrides.contains(key);
        QColor color = overridden ? overrides.value(key) : autoColor;
        color.setAlpha(255);
        roles.append({key, color, overridden});
    };
    add("primary", adjustedPrimary);
    add("primaryHover", autoHover);
    add("onPrimary", autoOnPrimary);
    add("secondary", adjustedSecondary);
    add("accent", adjustedAccent);
    add("background", autoBg);
    add("surface", autoSurface);
    add("border", autoBorder);
    add("text", autoText);
    add("textMuted", autoMuted);
    add("success", autoSemantic.value("success"));
    add("warning", autoSemantic.value("warning"));
    add("error", autoSemantic.value("error"));
    add("info", autoSemantic.value("info"));
    return roles;
}

bool Backend::loadImage(const QString &pathOrUrl) {
    const QString path = normalizeLocalPath(pathOrUrl);
    QString error;
    const QImage image = loadImageFile(path, &error);
    if (image.isNull()) {
        setStatus(error.isEmpty() ? tr("Could not load image") : tr("Could not load image: %1").arg(error));
        return false;
    }
    const QVector<ExtractedColor> colors = extractColors(image, 8);
    if (colors.isEmpty()) {
        setStatus(tr("No colors found in image"));
        return false;
    }

    m_image = image;
    m_imagePath = QFileInfo(path).absoluteFilePath();
    m_source = colors;
    m_overrides.clear();
    m_selectedRole = QStringLiteral("primary");
    rebuildPalette();
    emit imageChanged();
    emit sourceChanged();
    emit selectedRoleChanged();
    setStatus(tr("Detected colors: %1").arg(colors.size()));
    return true;
}

void Backend::clearImage() {
    m_image = QImage();
    m_imagePath.clear();
    m_source.clear();
    m_roles.clear();
    m_overrides.clear();
    m_selectedRole.clear();
    emit imageChanged();
    emit sourceChanged();
    emit paletteChanged();
    emit selectedRoleChanged();
}

void Backend::assignRole(const QString &roleKey, const QString &hex) {
    if (m_source.isEmpty()) {
        setStatus(tr("Load an image first"));
        return;
    }
    if (!isKnownRole(roleKey))
        return;
    QString cleaned = hex.trimmed();
    if (!cleaned.startsWith('#'))
        cleaned.prepend('#');
    QColor color(cleaned);
    if (!color.isValid()) {
        setStatus(tr("Invalid color: %1").arg(hex));
        return;
    }
    color.setAlpha(255);
    m_overrides.insert(roleKey, color);
    rebuildPalette();
    setStatus(tr("Palette adjusted: %1 = %2").arg(roleLabel(roleKey), colorHex(color)));
}

void Backend::resetRole(const QString &roleKey) {
    if (!m_overrides.remove(roleKey))
        return;
    rebuildPalette();
    setStatus(tr("Role reset to automatic"));
}

void Backend::resetAll() {
    if (m_overrides.isEmpty())
        return;
    m_overrides.clear();
    rebuildPalette();
    setStatus(tr("Palette reset to automatic"));
}

QString Backend::cssVariableName(const QString &roleKey) {
    QString name;
    for (int i = 0; i < roleKey.size(); ++i) {
        const QChar ch = roleKey.at(i);
        if (ch.isUpper()) {
            if (i > 0)
                name.append('-');
            name.append(ch.toLower());
        } else {
            name.append(ch);
        }
    }
    return QStringLiteral("--matix-") + name;
}

QString Backend::paletteCss(const QVector<PaletteRole> &lightRoles,
                            const QVector<PaletteRole> &darkRoles) {
    const auto block = [](const QVector<PaletteRole> &roles, const QString &indent) {
        QString out;
        for (const auto &role : roles)
            out += QStringLiteral("%1%2: %3;\n")
                       .arg(indent, cssVariableName(role.key), colorHex(role.color));
        return out;
    };

    // Plain CSS with custom properties so it can be pasted as-is into a
    // stylesheet or a Moodle theme's Raw SCSS field.
    QString css = QStringLiteral("/* Matix palette */\n:root {\n");
    css += block(lightRoles, QStringLiteral("  "));
    css += QStringLiteral("}\n");
    if (!darkRoles.isEmpty()) {
        css += QStringLiteral("\n@media (prefers-color-scheme: dark) {\n  :root {\n");
        css += block(darkRoles, QStringLiteral("    "));
        css += QStringLiteral("  }\n}\n");
    }
    return css;
}

bool Backend::copyCss() {
    if (m_source.isEmpty()) {
        setStatus(tr("Load an image first"));
        return false;
    }
    const QVector<PaletteRole> lightRoles = buildPalette(m_source, m_overrides, false);
    const QVector<PaletteRole> darkRoles = buildPalette(m_source, m_overrides, true);
    const QString css = paletteCss(lightRoles, darkRoles);
    if (QClipboard *clipboard = QGuiApplication::clipboard())
        clipboard->setText(css);
    setStatus(tr("CSS copied to clipboard"));
    return true;
}

void Backend::copyText(const QString &text) {
    if (QClipboard *clipboard = QGuiApplication::clipboard())
        clipboard->setText(text);
    setStatus(tr("Copied %1").arg(text));
}

bool Backend::exportPdf(const QString &pathOrUrl) {
    if (m_source.isEmpty()) {
        setStatus(tr("Load an image first"));
        return false;
    }
    const QString path = normalizeLocalPath(pathOrUrl);
    if (path.isEmpty()) {
        setStatus(tr("Could not export PDF"));
        return false;
    }

    const QVector<PaletteRole> lightRoles = buildPalette(m_source, m_overrides, false);
    const QVector<PaletteRole> darkRoles = buildPalette(m_source, m_overrides, true);

    QPdfWriter writer(path);
    writer.setPageSize(QPageSize(QPageSize::A4));
    writer.setPageMargins(QMarginsF(0, 0, 0, 0));
    writer.setResolution(96);
    writer.setTitle(tr("Brand palette"));
    writer.setCreator("Matix");

    QPainter painter;
    if (!painter.begin(&writer)) {
        setStatus(tr("Could not export PDF: %1").arg(path));
        return false;
    }
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::TextAntialiasing, true);

    const double pageW = writer.width();
    const double pageH = writer.height();
    const double margin = 48.0;
    const double contentW = pageW - 2.0 * margin;
    const QColor ink("#1B1A20"), mutedInk("#62606B"), line("#DAD8E0");
    QFont sans("Sans Serif");
    QFont mono("Monospace");

    const auto colorOf = [](const QVector<PaletteRole> &roles, const QString &key, const QColor &fallback) {
        for (const auto &role : roles)
            if (role.key == key)
                return role.color;
        return fallback;
    };
    const QColor lightPrimary = colorOf(lightRoles, "primary", QColor("#FF610D"));
    const QColor darkPrimary = colorOf(darkRoles, "primary", lightPrimary);

    const auto drawCard = [&](const QRectF &rect, const PaletteRole &role) {
        const double swatchH = 42.0;
        const QRectF swatch(rect.left(), rect.top(), rect.width(), swatchH);
        painter.setPen(QPen(line, 1.0));
        painter.setBrush(role.color);
        painter.drawRoundedRect(swatch, 6.0, 6.0);

        QFont font = sans;
        font.setPixelSize(14);
        font.setBold(true);
        painter.setFont(font);
        painter.setPen(bestForeground(role.color));
        painter.drawText(swatch.adjusted(10, 0, -10, 0), Qt::AlignLeft | Qt::AlignVCenter, "Aa");
        if (role.overridden) {
            QFont tagFont = sans;
            tagFont.setPixelSize(8);
            painter.setFont(tagFont);
            painter.drawText(swatch.adjusted(10, 0, -10, 0), Qt::AlignRight | Qt::AlignVCenter,
                             tr("Adjusted"));
        }

        font = sans;
        font.setPixelSize(11);
        font.setBold(true);
        painter.setFont(font);
        painter.setPen(ink);
        painter.drawText(QRectF(rect.left(), rect.top() + swatchH + 5, rect.width() - 78, 16),
                         Qt::AlignLeft | Qt::AlignVCenter, roleLabel(role.key));
        font = mono;
        font.setPixelSize(11);
        font.setBold(true);
        painter.setFont(font);
        painter.drawText(QRectF(rect.left() + rect.width() - 88, rect.top() + swatchH + 5, 88, 16),
                         Qt::AlignRight | Qt::AlignVCenter, colorHex(role.color));

        font = sans;
        font.setPixelSize(9);
        font.setBold(false);
        painter.setFont(font);
        painter.setPen(mutedInk);
        painter.drawText(QRectF(rect.left(), rect.top() + swatchH + 22, rect.width(), 14),
                         Qt::AlignLeft | Qt::AlignVCenter,
                         QStringLiteral("RGB %1, %2, %3")
                             .arg(role.color.red())
                             .arg(role.color.green())
                             .arg(role.color.blue()));
    };

    const auto drawSection = [&](const QVector<PaletteRole> &roles, const QString &title, double topY) {
        QFont font = sans;
        font.setPixelSize(15);
        font.setBold(true);
        painter.setFont(font);
        painter.setPen(ink);
        painter.drawText(QRectF(margin, topY, contentW, 22), Qt::AlignLeft | Qt::AlignVCenter, title);
        const double gridTop = topY + 30.0;
        const double gap = 14.0;
        const double cardW = (contentW - gap) / 2.0;
        const double cardH = 86.0;
        const double rowGap = 10.0;
        for (int i = 0; i < roles.size(); ++i) {
            const int col = i % 2;
            const int row = i / 2;
            drawCard(QRectF(margin + col * (cardW + gap), gridTop + row * (cardH + rowGap), cardW, cardH),
                     roles[i]);
        }
        const int rows = (roles.size() + 1) / 2;
        return gridTop + rows * cardH + qMax(0, rows - 1) * rowGap;
    };

    const auto drawFooter = [&](int page) {
        QFont font = sans;
        font.setPixelSize(9);
        painter.setFont(font);
        painter.setPen(mutedInk);
        painter.drawText(QRectF(margin, pageH - 38.0, contentW / 2.0, 14.0),
                         Qt::AlignLeft | Qt::AlignVCenter, tr("Generated with Matix"));
        painter.drawText(QRectF(margin + contentW / 2.0, pageH - 38.0, contentW / 2.0, 14.0),
                         Qt::AlignRight | Qt::AlignVCenter, QString::number(page));
    };

    // ---- Page 1: header, light palette, detected colors ----
    painter.fillRect(QRectF(0, 0, pageW, 8), lightPrimary);
    QFont titleFont = sans;
    titleFont.setPixelSize(26);
    titleFont.setBold(true);
    painter.setFont(titleFont);
    painter.setPen(ink);
    painter.drawText(QRectF(margin, 56.0, contentW - 164.0, 38.0), Qt::AlignLeft | Qt::AlignVCenter,
                     tr("Brand palette"));
    QFont subFont = sans;
    subFont.setPixelSize(10);
    painter.setFont(subFont);
    painter.setPen(mutedInk);
    painter.drawText(QRectF(margin, 96.0, contentW - 164.0, 16.0), Qt::AlignLeft | Qt::AlignVCenter,
                     tr("Source: %1").arg(imageName()));
    if (!m_image.isNull()) {
        const QRectF box(pageW - margin - 150.0, 46.0, 150.0, 82.0);
        const QSizeF scaled = QSizeF(m_image.size()).scaled(box.size(), Qt::KeepAspectRatio);
        const QRectF target(box.center().x() - scaled.width() / 2.0,
                            box.center().y() - scaled.height() / 2.0, scaled.width(), scaled.height());
        painter.drawImage(target, m_image);
    }
    painter.setPen(QPen(line, 1.0));
    painter.drawLine(QPointF(margin, 136.0), QPointF(pageW - margin, 136.0));

    const double lightEnd = drawSection(lightRoles, tr("Light theme"), 154.0);

    const double detectedTop = lightEnd + 26.0;
    if (detectedTop + 86.0 < pageH - 46.0) {
        QFont font = sans;
        font.setPixelSize(13);
        font.setBold(true);
        painter.setFont(font);
        painter.setPen(ink);
        painter.drawText(QRectF(margin, detectedTop, contentW, 20.0), Qt::AlignLeft | Qt::AlignVCenter,
                         tr("Detected colors"));
        const int count = m_source.size();
        const double gap = 8.0;
        const double chipW = count > 0 ? qMin(110.0, (contentW - (count - 1) * gap) / count) : 0.0;
        const double chipTop = detectedTop + 26.0;
        for (int i = 0; i < count; ++i) {
            const double left = margin + i * (chipW + gap);
            const QRectF chip(left, chipTop, chipW, 34.0);
            painter.setPen(QPen(line, 1.0));
            painter.setBrush(m_source[i].color);
            painter.drawRoundedRect(chip, 5.0, 5.0);
            font = mono;
            font.setPixelSize(9);
            font.setBold(true);
            painter.setFont(font);
            painter.setPen(ink);
            painter.drawText(QRectF(left, chipTop + 38.0, chipW, 14.0),
                             Qt::AlignHCenter | Qt::AlignTop, colorHex(m_source[i].color));
            font = sans;
            font.setPixelSize(8);
            font.setBold(false);
            painter.setFont(font);
            painter.setPen(mutedInk);
            painter.drawText(QRectF(left, chipTop + 52.0, chipW, 12.0), Qt::AlignHCenter | Qt::AlignTop,
                             QStringLiteral("%1%").arg(qRound(m_source[i].share * 100.0)));
        }
    }
    drawFooter(1);

    // ---- Page 2: dark palette ----
    writer.newPage();
    painter.fillRect(QRectF(0, 0, pageW, 8), darkPrimary);
    drawSection(darkRoles, tr("Dark theme"), 58.0);
    drawFooter(2);

    if (!painter.end()) {
        setStatus(tr("Could not export PDF: %1").arg(path));
        return false;
    }
    setStatus(tr("PDF exported: %1").arg(QFileInfo(path).fileName()));
    return true;
}
