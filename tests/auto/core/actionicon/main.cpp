#include <QGuiApplication>
#include <QPalette>
#include <QScopeGuard>
#include <QtTest/QtTest>

#include <QAKCore/actionicon.h>

static QJsonObject sizeToJson(const QSize &size) {
    QJsonObject obj;
    obj.insert("width", size.width());
    obj.insert("height", size.height());
    return obj;
}

class Test : public QObject {
    Q_OBJECT
public:
    explicit Test(QObject *parent = nullptr) : QObject(parent) {
    }

private:
private Q_SLOTS:
    void initTestCase() {
    }

    void init() {
    }

    void cleanup() {
    }

    void nativeIconIsForwarded() {
        QPixmap pixmap(16, 16);
        pixmap.fill(Qt::red);
        QIcon original(pixmap);
        QAK::ActionIcon icon(original);
        QCOMPARE(icon.icon().cacheKey(), original.cacheKey());
        QCOMPARE(icon.icon(false, true).cacheKey(), original.cacheKey());
        icon.setOriginal();
        QCOMPARE(icon.icon().cacheKey(), original.cacheKey());

        original.setIsMask(true);
        icon.setIcon(original);
        QVERIFY(!icon.icon().isMask());
        QVERIFY(original.isMask());
    }

    void originalTintIsExplicit() {
        const QUrl url(QStringLiteral("qrc:/icon.svg"));
        QAK::ActionIcon icon(url);
        QCOMPARE(icon.tintMode(), QAK::ActionIcon::Automatic);

        icon.setOriginal();
        QCOMPARE(icon.tintMode(), QAK::ActionIcon::Original);
        QCOMPARE(QAK::ActionIcon::fromJson(icon.toJson()).tintMode(), QAK::ActionIcon::Original);

        icon.clearTint();
        QCOMPARE(icon.tintMode(), QAK::ActionIcon::Automatic);
        QCOMPARE(QAK::ActionIcon::fromJson(icon.toJson()).tintMode(), QAK::ActionIcon::Automatic);
    }

    void independentMaskKeepsUncoveredPixels() {
        const QUrl source(QStringLiteral("image://test/source"));
        const QUrl mask(QStringLiteral("image://test/mask"));
        QAK::ActionIcon icon(source);
        icon.setImageResolver([mask](const QUrl &url, const QSize &, qreal) {
            QImage image(2, 1, QImage::Format_ARGB32);
            image.fill(url == mask ? QColor(Qt::transparent) : QColor(Qt::blue));
            if (url == mask) {
                image.setPixelColor(0, 0, Qt::white);
            }
            return image;
        });
        icon.setTintMask(mask, Qt::red);
        const auto image = icon.image(QSize(2, 1), 1, true, false);
        QCOMPARE(image.pixelColor(0, 0), QColor(Qt::red));
        QCOMPARE(image.pixelColor(1, 0), QColor(Qt::blue));
        const auto restored = QAK::ActionIcon::fromJson(icon.toJson());
        QCOMPARE(restored.tintMode(), QAK::ActionIcon::MaskAlpha);
        QCOMPARE(restored.tintColor(), QColor(Qt::red));
    }

    void themeTintFollowsPalette() {
        const auto originalPalette = QGuiApplication::palette();
        const auto restorePalette = qScopeGuard([&] { QGuiApplication::setPalette(originalPalette); });
        auto palette = originalPalette;
        palette.setColor(QPalette::Active, QPalette::Text, Qt::red);
        palette.setColor(QPalette::Disabled, QPalette::Text, Qt::green);
        palette.setColor(QPalette::Active, QPalette::HighlightedText, Qt::yellow);
        QGuiApplication::setPalette(palette);

        QAK::ActionIcon icon(QUrl(QStringLiteral("image://test/monochrome")));
        icon.setImageResolver([](const QUrl &, const QSize &size, qreal dpr) {
            QImage image(size * dpr, QImage::Format_ARGB32);
            image.setDevicePixelRatio(dpr);
            image.fill(QColor(0, 0, 0, 128));
            return image;
        });
        icon.setThemeTint();
        QCOMPARE(QAK::ActionIcon::fromJson(icon.toJson()).tintMode(), QAK::ActionIcon::ThemeAlpha);
        QVERIFY(!icon.tintColor().isValid());

        const auto nativeIcon = icon.icon();
        const QSize size(8, 8);
        const auto color = [&](QIcon::Mode mode) { return nativeIcon.pixmap(size, 1, mode).toImage().pixelColor(0, 0); };
        QCOMPARE(color(QIcon::Normal), QColor(255, 0, 0, 128));
        QCOMPARE(color(QIcon::Disabled), QColor(0, 255, 0, 128));
        QCOMPARE(color(QIcon::Selected), QColor(255, 255, 0, 128));

        palette.setColor(QPalette::Active, QPalette::Text, Qt::blue);
        QGuiApplication::setPalette(palette);
        QCOMPARE(color(QIcon::Normal), QColor(0, 0, 255, 128));
    }

    void stateSelectionUsesExplicitVariant() {
        const QUrl off(QStringLiteral("qrc:/off.svg"));
        const QUrl on(QStringLiteral("qrc:/on.svg"));
        QAK::ActionIcon icon;
        icon.addUrl(on, {}, true, true);
        icon.addUrl(off);
        QCOMPARE(icon.url(true, true), on);
        QCOMPARE(icon.url(false, true), off);
    }

    void test() {
        static QPair<QJsonValue, QAK::ActionIcon> testData[] = {
            // 1: string
            {
             "file:///1", //
                []() {
                    QAK::ActionIcon icon;
                    icon.addUrl(QUrl("file:///1"));
                    return icon;
                }(),
             },
            // 2: path-size object
            {
             []() {
                    QJsonObject obj;
                    obj.insert("url", "file:///2");
                    obj.insert("size", sizeToJson(QSize(2, 2)));
                    obj.insert("currentColor", "c2");
                    return obj;
                }(),
             []() {
                    QAK::ActionIcon icon;
                    icon.addUrl(QUrl("file:///2"), QSize(2, 2));
                    icon.setCurrentColor("c2");
                    return icon;
                }(),
             },
            // 3: unchecked object > string
            {
             []() {
                    QJsonObject obj;
                    obj.insert("unchecked", "file:///2.5");
                    obj.insert("currentColor", "c2.5");
                    return obj;
                }(),
             []() {
                    QAK::ActionIcon icon;
                    icon.addUrl(QUrl("file:///2.5"));
                    icon.setCurrentColor("c2.5");
                    return icon;
                }(),
             },
            // 4. unchecked object > path-size object
            {
             []() {
                    QJsonObject obj;
                    {
                        QJsonObject uncheckedObj;
                        uncheckedObj.insert("url", "file:///3");
                        uncheckedObj.insert("size", sizeToJson(QSize(3, 3)));
                        obj.insert("unchecked", uncheckedObj);
                    }
                    obj.insert("currentColor", "c3");
                    return obj;
                }(),
             []() {
                    QAK::ActionIcon icon;
                    icon.addUrl(QUrl("file:///3"), QSize(3, 3), true, false);
                    icon.setCurrentColor("c3");
                    return icon;
                }(),
             },
            // 5. unchecked object > enabled object + disabled object
            {
             []() {
                    QJsonObject obj;
                    {
                        QJsonObject uncheckedObj;
                        {
                            QJsonObject enabledObj;
                            enabledObj.insert("url", "file:///4");
                            enabledObj.insert("size", sizeToJson(QSize(4, 4)));
                            uncheckedObj.insert("enabled", enabledObj);
                        }
                        {
                            QJsonObject disabledObj;
                            disabledObj.insert("url", "file:///5");
                            disabledObj.insert("size", sizeToJson(QSize(5, 5)));
                            uncheckedObj.insert("disabled", disabledObj);
                        }
                        obj.insert("unchecked", uncheckedObj);
                    }
                    obj.insert("currentColor", "c4");
                    return obj;
                }(),
             []() {
                    QAK::ActionIcon icon;
                    icon.addUrl(QUrl("file:///4"), QSize(4, 4), true, false);
                    icon.addUrl(QUrl("file:///5"), QSize(5, 5), false, false);
                    icon.setCurrentColor("c4");
                    return icon;
                }(),
             },
            // 6. unchecked object + checked object > enabled object + disabled object
            {
             []() {
                    QJsonObject obj;
                    {
                        QJsonObject uncheckedObj;
                        {
                            QJsonObject enabledObj;
                            enabledObj.insert("url", "file:///6");
                            enabledObj.insert("size", sizeToJson(QSize(6, 6)));
                            uncheckedObj.insert("enabled", enabledObj);
                        }
                        {
                            QJsonObject disabledObj;
                            disabledObj.insert("url", "file:///7");
                            disabledObj.insert("size", sizeToJson(QSize(7, 7)));
                            uncheckedObj.insert("disabled", disabledObj);
                        }
                        obj.insert("unchecked", uncheckedObj);
                    }
                    {
                        QJsonObject checkedObj;
                        {
                            QJsonObject enabledObj;
                            enabledObj.insert("url", "file:///8");
                            enabledObj.insert("size", sizeToJson(QSize(8, 8)));
                            checkedObj.insert("enabled", enabledObj);
                        }
                        {
                            QJsonObject disabledObj;
                            disabledObj.insert("url", "file:///9");
                            disabledObj.insert("size", sizeToJson(QSize(9, 9)));
                            checkedObj.insert("disabled", disabledObj);
                        }
                        obj.insert("checked", checkedObj);
                    }
                    obj.insert("currentColor", "c5");
                    return obj;
                }(),
             []() {
                    QAK::ActionIcon icon;
                    icon.addUrl(QUrl("file:///6"), QSize(6, 6), true, false);
                    icon.addUrl(QUrl("file:///7"), QSize(7, 7), false, false);
                    icon.addUrl(QUrl("file:///8"), QSize(8, 8), true, true);
                    icon.addUrl(QUrl("file:///9"), QSize(9, 9), false, true);
                    icon.setCurrentColor("c5");
                    return icon;
                }(),
             },
        };

        for (auto &data : testData) {
            QJsonValue json = data.first;
            QAK::ActionIcon expected = data.second;
            QAK::ActionIcon actual = QAK::ActionIcon::fromJson(json);
            QCOMPARE(actual.url(true, false), expected.url(true, false));
            QCOMPARE(actual.url(false, false), expected.url(false, false));
            QCOMPARE(actual.url(true, true), expected.url(true, true));
            QCOMPARE(actual.url(false, true), expected.url(false, true));

            QCOMPARE(actual.size(true, false), expected.size(true, false));
            QCOMPARE(actual.size(false, false), expected.size(false, false));
            QCOMPARE(actual.size(true, true), expected.size(true, true));
            QCOMPARE(actual.size(false, true), expected.size(false, true));

            QCOMPARE(actual.currentColor(), expected.currentColor());

            QCOMPARE(actual.toJson(), expected.toJson());
        }
    }
};

QTEST_MAIN(Test)

#include "main.moc"
