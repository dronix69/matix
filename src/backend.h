#pragma once

#include <QColor>
#include <QHash>
#include <QImage>
#include <QObject>
#include <QStringList>
#include <QTimer>
#include <QUrl>
#include <QVariantList>
#include <QVector>

struct ExtractedColor {
    QColor color;
    double share = 0.0; // 0..1 of the opaque pixels
};

struct PaletteRole {
    QString key;
    QColor color;
    bool overridden = false;
};

class Backend : public QObject {
    Q_OBJECT

    Q_PROPERTY(QString imagePath READ imagePath NOTIFY imageChanged)
    Q_PROPERTY(QUrl imageUrl READ imageUrl NOTIFY imageChanged)
    Q_PROPERTY(QString imageName READ imageName NOTIFY imageChanged)
    Q_PROPERTY(bool hasImage READ hasImage NOTIFY imageChanged)
    Q_PROPERTY(QVariantList sourceColors READ sourceColors NOTIFY sourceChanged)
    Q_PROPERTY(QVariantList roles READ roles NOTIFY paletteChanged)
    Q_PROPERTY(QStringList overriddenRoles READ overriddenRoles NOTIFY paletteChanged)
    Q_PROPERTY(bool darkMode READ darkMode WRITE setDarkMode NOTIFY modeChanged)
    Q_PROPERTY(QString selectedRole READ selectedRole WRITE setSelectedRole NOTIFY selectedRoleChanged)
    Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY statusChanged)

public:
    explicit Backend(QObject *parent = nullptr);
    ~Backend() override = default;

    QString imagePath() const { return m_imagePath; }
    QUrl imageUrl() const;
    QString imageName() const;
    bool hasImage() const { return !m_imagePath.isEmpty(); }
    QVariantList sourceColors() const;
    QVariantList roles() const;
    QStringList overriddenRoles() const;

    bool darkMode() const { return m_darkMode; }
    void setDarkMode(bool dark);

    QString selectedRole() const { return m_selectedRole; }
    void setSelectedRole(const QString &role);

    QString statusMessage() const { return m_statusMessage; }

    Q_INVOKABLE bool loadImage(const QString &pathOrUrl);
    Q_INVOKABLE void clearImage();
    Q_INVOKABLE void assignRole(const QString &roleKey, const QString &hex);
    Q_INVOKABLE void resetRole(const QString &roleKey);
    Q_INVOKABLE void resetAll();
    Q_INVOKABLE bool exportPdf(const QString &pathOrUrl);
    Q_INVOKABLE bool copyCss();
    Q_INVOKABLE void copyText(const QString &text);

    // Pure helpers, also exercised by the test suite.
    static QImage loadImageFile(const QString &path, QString *error = nullptr);
    static QVector<ExtractedColor> extractColors(const QImage &image, int maxColors = 8);
    static QVector<PaletteRole> buildPalette(const QVector<ExtractedColor> &source,
                                             const QHash<QString, QColor> &overrides,
                                             bool darkMode);
    static QString cssVariableName(const QString &roleKey);
    static QString paletteCss(const QVector<PaletteRole> &lightRoles,
                              const QVector<PaletteRole> &darkRoles);
    static double contrastRatio(const QColor &a, const QColor &b);
    static QString colorHex(const QColor &color);
    static QString roleKeyAt(int index);
    static int roleCount();
    static QString roleLabel(const QString &key);

signals:
    void imageChanged();
    void sourceChanged();
    void paletteChanged();
    void modeChanged();
    void selectedRoleChanged();
    void statusChanged();

private:
    void rebuildPalette();
    void setStatus(const QString &message);
    static QString normalizeLocalPath(const QString &pathOrUrl);

    QImage m_image;
    QString m_imagePath;
    QVector<ExtractedColor> m_source;
    QVector<PaletteRole> m_roles;
    QHash<QString, QColor> m_overrides;
    bool m_darkMode = false;
    QString m_selectedRole;
    QString m_statusMessage;
    QTimer m_statusTimer;
};
