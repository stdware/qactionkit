#include "actionicon.h"

#include <utility>

#include <QtCore/QAtomicInteger>
#include <QtCore/QJsonArray>
#include <QtGui/QGuiApplication>
#include <QtGui/QIconEngine>
#include <QtGui/QImageReader>
#include <QtGui/QPainter>
#include <QtGui/QPalette>
#include <QtGui/QPixmap>
#include <QtGui/QPixmapCache>

#include <util/util.h>

namespace QAK {

    static inline bool isEffectiveUrl(const QUrl &url) {
        return url.isValid() && !url.isEmpty();
    }

    class ActionIconPrivate : public QSharedData {
    public:
        QString currentColor;
        ActionIcon::TintMode tintMode = ActionIcon::Automatic;
        QUrl mask;
        ActionIcon::ImageResolver resolver;

        struct AddFileInfo {
            QUrl url;
            QSize size;
            QIcon icon;

            bool empty() const {
                return !isEffectiveUrl(url) && icon.isNull();
            }
        };

        AddFileInfo files[2][2];

        const AddFileInfo &source(bool enabled, bool checked) const {
            if (!files[enabled][checked].empty()) {
                return files[enabled][checked];
            }
            for (bool on : {false, true}) {
                for (bool active : {true, false}) {
                    if (!files[active][on].empty()) {
                        return files[active][on];
                    }
                }
            }
            return files[true][false];
        }
    };

    ActionIcon::ActionIcon() : d_ptr(new ActionIconPrivate()) {
    }

    ActionIcon::ActionIcon(const QIcon &icon) : ActionIcon() {
        setIcon(icon);
    }

    ActionIcon::~ActionIcon() = default;
    ActionIcon::ActionIcon(const ActionIcon &other) = default;
    ActionIcon::ActionIcon(ActionIcon &&other) noexcept = default;
    ActionIcon &ActionIcon::operator=(const ActionIcon &other) = default;
    ActionIcon &ActionIcon::operator=(ActionIcon &&other) noexcept = default;

    QUrl ActionIcon::url(bool enabled, bool checked) const {
        return d_ptr->source(enabled, checked).url;
    }

    QSize ActionIcon::size(bool enabled, bool checked) const {
        return d_ptr->source(enabled, checked).size;
    }

    void ActionIcon::addUrl(const QUrl &url, QSize size, bool enabled, bool checked) {
        d_ptr->files[enabled][checked] = {url, size, {}};
    }

    void ActionIcon::setIcon(const QIcon &icon, bool enabled, bool checked) {
        d_ptr->files[enabled][checked] = {{}, {}, icon};
    }

    static QString imageFileName(const QUrl &url) {
        if (url.scheme() == QStringLiteral("qrc")) {
            return QStringLiteral(":") + url.path();
        }
        if (url.isLocalFile()) {
            return url.toLocalFile();
        }
        return url.isRelative() ? url.path() : QString();
    }

    static QImage readImage(const QUrl &url, const QSize &size, qreal dpr,
                            const ActionIcon::ImageResolver &resolver) {
        const auto path = imageFileName(url);
        if (path.isEmpty()) {
            return resolver ? resolver(url, size, dpr) : QImage();
        }
        QImageReader reader(path);
        const QSize originalSize = reader.size();
        if (originalSize.isValid()) {
            reader.setScaledSize(originalSize.scaled(size * dpr, Qt::KeepAspectRatio));
        }
        auto image = reader.read();
        image.setDevicePixelRatio(dpr);
        return image;
    }

    static QColor themeTintColor(bool enabled, QIcon::Mode mode = QIcon::Normal) {
        const auto palette = QGuiApplication::palette();
        if (!enabled) {
            return palette.color(QPalette::Disabled, QPalette::Text);
        }
        const auto role = mode == QIcon::Selected ? QPalette::HighlightedText : QPalette::Text;
        return palette.color(QPalette::Active, role);
    }

    QImage ActionIcon::image(const QSize &size, qreal dpr, bool enabled, bool checked) const {
        const auto color = tintMode() == ThemeAlpha ? themeTintColor(enabled) : QColor();
        return tintedImage(size, dpr, enabled, checked, color);
    }

    QImage ActionIcon::tintedImage(const QSize &size, qreal dpr, bool enabled, bool checked, const QColor &themeColor) const {
        const auto &source = d_ptr->source(enabled, checked);
        const QSize request = size.isEmpty() ? (source.size.isEmpty() ? QSize(16, 16) : source.size) : size;
        QImage image = source.icon.isNull()
            ? readImage(source.url, request, dpr, d_ptr->resolver)
            : source.icon.pixmap(request, dpr, enabled ? QIcon::Normal : QIcon::Disabled,
                                 checked ? QIcon::On : QIcon::Off).toImage();
        const auto mode = tintMode();
        if (image.isNull() || mode == Automatic || mode == Original) {
            return image;
        }

        image = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        const auto color = mode == ThemeAlpha ? themeColor : tintColor();
        if (mode == SourceAlpha || mode == ThemeAlpha) {
            QPainter painter(&image);
            painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
            painter.fillRect(QRectF(QPointF(), image.deviceIndependentSize()), color);
        } else {
            auto mask = readImage(d_ptr->mask, request, dpr, d_ptr->resolver);
            if (!mask.isNull()) {
                mask = mask.scaled(image.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                           .convertToFormat(QImage::Format_ARGB32_Premultiplied);
                mask.setDevicePixelRatio(image.devicePixelRatio());
                {
                    QPainter painter(&mask);
                    painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
                    painter.fillRect(QRectF(QPointF(), mask.deviceIndependentSize()), color);
                }
                QPainter painter(&image);
                painter.setCompositionMode(QPainter::CompositionMode_SourceAtop);
                painter.drawImage(QPointF(), mask);
            }
        }
        return image;
    }

    class ActionIconEngine : public QIconEngine {
    public:
        ActionIconEngine(const ActionIcon &icon, bool enabled, bool checked)
            : ActionIconEngine(icon, enabled, checked, s_nextId.fetchAndAddRelaxed(1)) {
        }

        QIconEngine *clone() const override {
            return new ActionIconEngine(m_icon, m_enabled, m_checked, m_id);
        }

        void paint(QPainter *painter, const QRect &rect, QIcon::Mode mode, QIcon::State state) override {
            painter->drawPixmap(rect, scaledPixmap(rect.size(), mode, state, painter->device()->devicePixelRatioF()));
        }

        QPixmap pixmap(const QSize &size, QIcon::Mode mode, QIcon::State state) override {
            return scaledPixmap(size, mode, state, 1);
        }

        QPixmap scaledPixmap(const QSize &size, QIcon::Mode mode, QIcon::State, qreal scale) override {
            const bool themeTint = m_icon.tintMode() == ActionIcon::ThemeAlpha;
            const bool enabled = m_enabled && (!themeTint || mode != QIcon::Disabled);
            const auto color = themeTint ? themeTintColor(enabled, mode) : QColor();
            auto key = QStringLiteral("QActionKit/%1/%2x%3/%4")
                .arg(m_id).arg(size.width()).arg(size.height()).arg(scale, 0, 'g', 17);
            if (themeTint) {
                key += QStringLiteral("/%1/%2").arg(enabled).arg(color.name(QColor::HexArgb));
            }
            QPixmap pixmap;
            if (!QPixmapCache::find(key, &pixmap)) {
                pixmap = QPixmap::fromImage(m_icon.tintedImage(size, scale, enabled, m_checked, color));
                if (!pixmap.isNull()) {
                    QPixmapCache::insert(key, pixmap);
                }
            }
            return pixmap;
        }

    private:
        ActionIconEngine(const ActionIcon &icon, bool enabled, bool checked, quint64 id)
            : m_icon(icon), m_enabled(enabled), m_checked(checked), m_id(id) {
        }

        static inline QAtomicInteger<quint64> s_nextId{0};
        ActionIcon m_icon;
        bool m_enabled;
        bool m_checked;
        quint64 m_id;
    };

    QIcon ActionIcon::icon(bool enabled, bool checked) const {
        const auto &source = d_ptr->source(enabled, checked);
        if (source.empty()) {
            return {};
        }
        const auto mode = tintMode();
        if (mode == Automatic || mode == Original) {
            if (!source.icon.isNull()) {
                auto icon = source.icon;
                if (mode == Original && icon.isMask()) {
                    icon.setIsMask(false);
                }
                return icon;
            }
            if (const auto path = imageFileName(source.url); !path.isEmpty()) {
                QIcon icon;
                icon.addFile(path, source.size);
                if (!enabled && !d_ptr->files[false][checked].empty()) {
                    icon.addFile(path, source.size, QIcon::Disabled);
                }
                return icon;
            }
        }
        return QIcon(new ActionIconEngine(*this, enabled, checked));
    }

    bool ActionIcon::isNull() const {
        return !d_ptr || d_ptr->source(true, false).empty();
    }

    bool ActionIcon::operator==(const ActionIcon &other) const {
        if (d_ptr.constData() == other.d_ptr.constData()) {
            return true;
        }
        if (!d_ptr || !other.d_ptr) {
            return isNull() && other.isNull();
        }
        if (d_ptr->resolver || other.d_ptr->resolver || d_ptr->tintMode != other.d_ptr->tintMode ||
            d_ptr->currentColor != other.d_ptr->currentColor || d_ptr->mask != other.d_ptr->mask) {
            return false;
        }
        for (bool enabled : {false, true}) {
            for (bool checked : {false, true}) {
                const auto &left = d_ptr->files[enabled][checked];
                const auto &right = other.d_ptr->files[enabled][checked];
                if (left.url != right.url || left.size != right.size || left.icon.cacheKey() != right.icon.cacheKey()) {
                    return false;
                }
            }
        }
        return true;
    }

    bool ActionIcon::operator!=(const ActionIcon &other) const {
        return !(*this == other);
    }

    ActionIcon::TintMode ActionIcon::tintMode() const {
        return d_ptr->tintMode;
    }

    QColor ActionIcon::tintColor() const {
        return QColor::fromString(d_ptr->currentColor);
    }

    void ActionIcon::setTint(const QColor &color) {
        setCurrentColor(color.isValid() ? color.name(QColor::HexArgb) : QString());
    }

    void ActionIcon::setThemeTint() {
        d_ptr->currentColor.clear();
        d_ptr->mask.clear();
        d_ptr->tintMode = ThemeAlpha;
    }

    void ActionIcon::setTintMask(const QUrl &mask, const QColor &color) {
        setTint(color);
        d_ptr->mask = mask;
        d_ptr->tintMode = MaskAlpha;
    }

    void ActionIcon::setOriginal() {
        setTint(Qt::transparent);
    }

    void ActionIcon::clearTint() {
        setCurrentColor({});
    }

    void ActionIcon::setImageResolver(ImageResolver resolver) {
        d_ptr->resolver = std::move(resolver);
    }

    QString ActionIcon::currentColor() const {
        return d_ptr->currentColor;
    }

    void ActionIcon::setCurrentColor(const QString &color) {
        d_ptr->currentColor = color;
        const auto tint = QColor::fromString(color);
        d_ptr->tintMode = tint.isValid() ? (tint.alpha() > 0 ? SourceAlpha : Original) : Automatic;
        d_ptr->mask.clear();
    }

    QJsonValue ActionIcon::toJson() const {
        auto &d = *d_ptr;

        QJsonObject obj;
        if (!d.currentColor.isEmpty()) {
            obj["currentColor"] = d.currentColor;
        }
        if (d.tintMode == MaskAlpha) {
            obj["mask"] = d.mask.toString();
        }
        if (d.tintMode == ThemeAlpha) {
            obj["themeTint"] = true;
        }

        const auto &toObject = [](const ActionIconPrivate::AddFileInfo &info) {
            QJsonObject obj;
            obj["url"] = info.url.toString();
            if (!info.size.isEmpty()) {
                QJsonObject sizeObj;
                sizeObj["width"] = info.size.width();
                sizeObj["height"] = info.size.height();
                obj["size"] = sizeObj;
            }
            return obj;
        };

        QJsonObject uncheckedObj;
        if (auto &item = d.files[true][false]; isEffectiveUrl(item.url)) {
            uncheckedObj["enabled"] = toObject(item);
        }
        if (auto &item = d.files[false][false]; isEffectiveUrl(item.url)) {
            uncheckedObj["disabled"] = toObject(item);
        }
        if (!uncheckedObj.isEmpty()) {
            obj["unchecked"] = uncheckedObj;
        }

        QJsonObject checkedObj;
        if (auto &item = d.files[true][true]; isEffectiveUrl(item.url)) {
            checkedObj["enabled"] = toObject(item);
        }
        if (auto &item = d.files[false][true]; isEffectiveUrl(item.url)) {
            checkedObj["disabled"] = toObject(item);
        }
        if (!checkedObj.isEmpty()) {
            obj["checked"] = checkedObj;
        }
        return obj;
    }

    static QSize sizeFromJson(const QJsonValue &json) {
        if (json.isObject()) {
            const auto &obj = json.toObject();
            if (auto it = obj.find("width"); it != obj.end() && it.value().isDouble()) {
                if (auto it2 = obj.find("height"); it2 != obj.end() && it2.value().isDouble()) {
                    return {it.value().toInt(), it2.value().toInt()};
                }
            }
        }
        return {};
    }

    ActionIcon ActionIconFromJson(const QJsonValue &json, const QUrl &baseUrl) {
        if (json.isString()) {
            return ActionIcon(Util::absoluteUrl(json.toString(), baseUrl));
        }

        if (json.isObject()) {
            ActionIcon ai;

            /*
                {
                    "url": "file://C:/path/to/file.png",
                    "size": {
                        "width": 16,
                        "height": 16
                    }
                }
            */
            const auto testOne = [&](const QJsonObject &obj, bool enabled, bool checked) {
                if (auto it = obj.find("url"); it != obj.end() && it->isString()) {
                    QUrl url = Util::absoluteUrl(it.value().toString(), baseUrl);
                    QSize size;
                    if (it = obj.find("size"); it != obj.end()) {
                        size = sizeFromJson(it.value());
                    }
                    ai.addUrl(url, size, enabled, checked);
                    return true;
                }
                return false;
            };

            const auto &obj = json.toObject();
            if (auto it = obj.find("currentColor"); it != obj.end() && it->isString()) {
                ai.setCurrentColor(it.value().toString());
            }
            if (auto it = obj.find("mask"); it != obj.end() && it->isString()) {
                ai.setTintMask(Util::absoluteUrl(it.value().toString(), baseUrl), ai.tintColor());
            }
            if (obj.value(QStringLiteral("themeTint")).toBool()) {
                ai.setThemeTint();
            }

            // only a path and size
            if (testOne(obj, true, false)) {
                return ai;
            }

            const auto &testState = [&](const QJsonValue &value, bool checked) {
                if (value.isString()) {
                    ai.addUrl(Util::absoluteUrl(value.toString(), baseUrl), {}, true, checked);
                    return;
                }

                if (value.isObject()) {
                    const auto &obj2 = value.toObject();
                    if (testOne(obj2, true, checked)) {
                        return;
                    }

                    if (auto it = obj2.find("enabled"); it != obj2.end()) {
                        if (it->isString()) {
                            ai.addUrl(Util::absoluteUrl(it.value().toString(), baseUrl), {}, true,
                                      checked);
                        } else if (it->isObject()) {
                            const auto &obj3 = it->toObject();
                            std::ignore = testOne(obj3, true, checked);
                        }
                    }

                    if (auto it = obj2.find("disabled"); it != obj2.end()) {
                        if (it->isString()) {
                            ai.addUrl(Util::absoluteUrl(it.value().toString(), baseUrl), {}, false,
                                      checked);
                        } else if (it->isObject()) {
                            const auto &obj3 = it->toObject();
                            std::ignore = testOne(obj3, false, checked);
                        }
                    }
                }
            };

            // checked
            if (auto it = obj.find("unchecked"); it != obj.end()) {
                testState(it.value(), false);
            }

            // checked
            if (auto it = obj.find("checked"); it != obj.end()) {
                testState(it.value(), true);
            }
            return ai;
        }
        return {};
    }

    ActionIcon ActionIcon::fromJson(const QJsonValue &json) {
        return ActionIconFromJson(json, {});
    }

}
