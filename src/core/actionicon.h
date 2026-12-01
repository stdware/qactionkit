#ifndef ACTIONICON_H
#define ACTIONICON_H

#include <functional>

#include <QtCore/QJsonObject>
#include <QtCore/QMetaType>
#include <QtCore/QSize>
#include <QtCore/QSharedData>
#include <QtCore/QUrl>
#include <QtGui/QColor>
#include <QtGui/QIcon>
#include <QtGui/QImage>

#include <QAKCore/qakglobal.h>

namespace QAK {

    class ActionIconPrivate;
    class ActionIconEngine;

    class QAK_CORE_EXPORT ActionIcon {
    public:
        enum TintMode { Automatic, Original, SourceAlpha, MaskAlpha, ThemeAlpha };
        using ImageResolver = std::function<QImage(const QUrl &, const QSize &, qreal)>;

        ActionIcon();
        inline ActionIcon(const QUrl &url, QSize size = {});
        explicit ActionIcon(const QIcon &icon);
        ~ActionIcon();

        ActionIcon(const ActionIcon &other);
        ActionIcon(ActionIcon &&other) noexcept;
        ActionIcon &operator=(const ActionIcon &other);
        ActionIcon &operator=(ActionIcon &&other) noexcept;

    public:
        QUrl url(bool enabled = true, bool checked = false) const;
        QSize size(bool enabled = true, bool checked = false) const;

        void addUrl(const QUrl &url, QSize size = {}, bool enabled = true, bool checked = false);

        void setIcon(const QIcon &icon, bool enabled = true, bool checked = false);
        QIcon icon(bool enabled = true, bool checked = false) const;
        QImage image(const QSize &size, qreal dpr, bool enabled, bool checked) const;
        bool isNull() const;
        bool operator==(const ActionIcon &other) const;
        bool operator!=(const ActionIcon &other) const;

        TintMode tintMode() const;
        QColor tintColor() const;
        void setTint(const QColor &color);
        void setThemeTint();
        void setTintMask(const QUrl &mask, const QColor &color);
        void setOriginal();
        void clearTint();
        void setImageResolver(ImageResolver resolver);

        QString currentColor() const;
        void setCurrentColor(const QString &color);

        QJsonValue toJson() const;
        static ActionIcon fromJson(const QJsonValue &json);

    protected:
        QSharedDataPointer<ActionIconPrivate> d_ptr;

    private:
        friend class ActionIconEngine;
        QImage tintedImage(const QSize &size, qreal dpr, bool enabled, bool checked, const QColor &themeColor) const;
    };

    inline ActionIcon::ActionIcon(const QUrl &url, QSize size) : ActionIcon() {
        addUrl(url, size);
    }

}

Q_DECLARE_METATYPE(QAK::ActionIcon)

#endif // ACTIONICON_H
