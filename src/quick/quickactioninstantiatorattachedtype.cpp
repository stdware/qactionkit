#include "quickactioninstantiatorattachedtype_p.h"

#include <QGuiApplication>
#include <QMutex>
#include <QWindow>
#include <QQuickImageProvider>
#include <QtQml/qqml.h>

#include <QAKCore/actioncontext.h>
#include <QAKCore/actionextension.h>
#include <QAKQuick/private/quickactioninstantiator_p.h>
#include <QAKQuick/quickpresentation.h>

namespace QAK {

    namespace {

        const QString imageProviderId = QStringLiteral("qactionkit-icons");

        bool usesThemeColor(ActionIcon::TintMode mode) {
            return mode == ActionIcon::Automatic || mode == ActionIcon::ThemeAlpha;
        }

        class ActionIconProvider : public QQuickImageProvider {
        public:
            ActionIconProvider() : QQuickImageProvider(QQuickImageProvider::Image) {
            }

            QString add(const QImage &image) {
                QMutexLocker lock(&m_mutex);
                const auto id = QString::number(++m_lastId);
                m_images.insert(id, image);
                return id;
            }

            void remove(const QString &id) {
                QMutexLocker lock(&m_mutex);
                m_images.remove(id);
            }

            QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override {
                QImage result;
                {
                    QMutexLocker lock(&m_mutex);
                    result = m_images.value(id);
                }
                if (size) {
                    *size = result.size();
                }
                if (requestedSize.isValid() && requestedSize != result.size()) {
                    result = result.scaled(requestedSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
                }
                return result;
            }

        private:
            QMutex m_mutex;
            QHash<QString, QImage> m_images;
            quint64 m_lastId = 0;
        };

        ActionIconProvider *provider(QQmlEngine *engine) {
            return engine ? dynamic_cast<ActionIconProvider *>(engine->imageProvider(imageProviderId)) : nullptr;
        }

    }

    QuickActionInstantiatorAttachedType::QuickActionInstantiatorAttachedType(QObject *parent) : QObject(parent) {
    }

    QuickActionInstantiatorAttachedType::~QuickActionInstantiatorAttachedType() {
        releaseImage();
    }

    QString QuickActionInstantiatorAttachedType::id() const {
        return m_entry.actionId;
    }

    QString QuickActionInstantiatorAttachedType::text() const {
        return m_entry.presentation.shortText;
    }

    QString QuickActionInstantiatorAttachedType::description() const {
        return m_entry.presentation.description;
    }

    QString QuickActionInstantiatorAttachedType::toolTip() const {
        return ActionText{m_entry.presentation.text, std::nullopt}.strippedText();
    }

    QQuickIcon QuickActionInstantiatorAttachedType::icon() const {
        auto icon = m_icon;
        if (usesThemeColor(m_entry.presentation.icon.tintMode())) {
            icon.setColor(QColor());
        }
        return icon;
    }

    QQuickIcon QuickActionInstantiatorAttachedType::controlIcon() const {
        return m_icon;
    }

    QList<QKeySequence> QuickActionInstantiatorAttachedType::shortcuts() const {
        return m_entry.presentation.shortcuts;
    }

    QVariantList QuickActionInstantiatorAttachedType::attributes() const {
        return m_entry.presentation.attributes;
    }

    RuntimeAction *QuickActionInstantiatorAttachedType::runtimeAction() const {
        return m_entry.action;
    }

    QObject *QuickActionInstantiatorAttachedType::instantiator() const {
        return m_instantiator;
    }

    void QuickActionInstantiatorAttachedType::releaseImage() {
        if (!m_imageId.isEmpty()) {
            if (auto *source = provider(m_engine)) {
                source->remove(m_imageId);
            }
            m_imageId.clear();
        }
        m_engine.clear();
    }

    void QuickActionInstantiatorAttachedType::updateIcon(QQmlEngine *engine, const ActionMenuModel::Entry &entry) {
        releaseImage();
        m_icon = QQuickIcon();
        const auto &icon = entry.presentation.icon;
        if (icon.isNull()) {
            return;
        }
        auto size = icon.size(entry.enabled, entry.checked);
        const auto url = icon.url(entry.enabled, entry.checked);
        const auto mode = icon.tintMode();
        if (!url.isEmpty() && mode != ActionIcon::MaskAlpha) {
            m_icon.setSource(url);
            if (!usesThemeColor(mode)) {
                m_icon.setColor(mode == ActionIcon::SourceAlpha ? icon.tintColor() : Qt::transparent);
            }
        } else if (engine) {
            auto *images = provider(engine);
            if (!images) {
                images = new ActionIconProvider;
                engine->addImageProvider(imageProviderId, images);
            }
            const auto *window = QGuiApplication::focusWindow();
            const qreal dpr = window ? window->devicePixelRatio() : qGuiApp->devicePixelRatio();
            const auto image = icon.image(size, dpr, entry.enabled, entry.checked);
            if (!image.isNull()) {
                m_engine = engine;
                m_imageId = images->add(image);
                m_icon.setSource(QUrl(QStringLiteral("image://") + imageProviderId + QLatin1Char('/') + m_imageId));
                if (!usesThemeColor(mode)) {
                    m_icon.setColor(Qt::transparent);
                }
            }
        }
        if (size.isValid()) {
            m_icon.setWidth(size.width());
            m_icon.setHeight(size.height());
        }
    }

    void QuickActionInstantiatorAttachedType::setEntry(const ActionMenuModel::Entry &entry,
                                                       QuickActionInstantiator *instantiator, QQmlEngine *engine) {
        const bool iconChanged = !m_initialized || m_entry.presentation.icon != entry.presentation.icon ||
                                 m_entry.enabled != entry.enabled || m_entry.checked != entry.checked;
        const bool changed = !m_initialized || m_entry.presentation != entry.presentation ||
                             m_entry.action != entry.action || m_entry.actionId != entry.actionId ||
                             m_instantiator != instantiator || iconChanged;
        m_entry = entry;
        m_instantiator = instantiator;
        m_initialized = true;
        if (iconChanged) {
            updateIcon(engine, entry);
        }
        if (changed) {
            Q_EMIT this->changed();
        }
    }

    void QuickActionInstantiatorAttachedType::bindComponentInfo(ActionContext *context, const QString &id) {
        disconnect(m_componentInfoConnection);
        const auto update = [this, context, id] {
            ActionMenuModel::Entry entry;
            entry.kind = ActionMenuModel::Component;
            entry.actionId = id;
            entry.presentation = context->presentation(id);
            setEntry(entry, nullptr, qmlEngine(parent()));
        };
        m_componentInfoConnection = connect(context, &ActionContext::presentationChanged, this, update);
        update();
    }

    void attachQuickComponentInfo(ActionContext *context, const QString &id, QObject *object) {
        if (context && object) {
            auto *attached = qobject_cast<QuickActionInstantiatorAttachedType *>(
                qmlAttachedPropertiesObject<QuickActionInstantiator>(object));
            attached->bindComponentInfo(context, id);
        }
    }

}
