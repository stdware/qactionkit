#include "runtimeaction.h"
#include "runtimeaction_p.h"

namespace QAK {

    RuntimeAction::RuntimeAction(QObject *parent) : QObject(parent), d_ptr(new RuntimeActionPrivate) {
    }

    RuntimeAction::~RuntimeAction() = default;

    static void setValue(RuntimeAction *action, QVariant &current, const QVariant &value) {
        const QVariant overrideValue = value.isNull() ? QVariant() : value;
        if (current == overrideValue) {
            return;
        }
        current = overrideValue;
        Q_EMIT action->changed();
    }

    QString RuntimeAction::actionId() const {
        return d_ptr->id;
    }

    void RuntimeAction::setActionId(const QString &id) {
        if (d_ptr->registrations == 0 && d_ptr->id != id) {
            d_ptr->id = id;
            Q_EMIT changed();
        }
    }

    bool RuntimeAction::isEnabled() const {
        return d_ptr->enabled;
    }

    void RuntimeAction::setEnabled(bool enabled) {
        if (d_ptr->enabled != enabled) {
            d_ptr->enabled = enabled;
            Q_EMIT changed();
        }
    }

    bool RuntimeAction::isVisible() const {
        return d_ptr->visible;
    }

    void RuntimeAction::setVisible(bool visible) {
        if (d_ptr->visible != visible) {
            d_ptr->visible = visible;
            Q_EMIT changed();
        }
    }

    bool RuntimeAction::isCheckable() const {
        return d_ptr->checkable;
    }

    void RuntimeAction::setCheckable(bool checkable) {
        if (d_ptr->checkable != checkable) {
            d_ptr->checkable = checkable;
            Q_EMIT changed();
        }
    }

    bool RuntimeAction::isChecked() const {
        return d_ptr->checkable && d_ptr->checked;
    }

    void RuntimeAction::setChecked(bool checked) {
        if (d_ptr->checked != checked) {
            d_ptr->checked = checked;
            Q_EMIT changed();
        }
    }

    QVariant RuntimeAction::textOverride() const {
        return d_ptr->text;
    }

    void RuntimeAction::setTextOverride(const QVariant &text) {
        setValue(this, d_ptr->text, text);
    }

    QVariant RuntimeAction::shortTextOverride() const {
        return d_ptr->shortText;
    }

    void RuntimeAction::setShortTextOverride(const QVariant &text) {
        setValue(this, d_ptr->shortText, text);
    }

    QVariant RuntimeAction::descriptionOverride() const {
        return d_ptr->description;
    }

    void RuntimeAction::setDescriptionOverride(const QVariant &text) {
        setValue(this, d_ptr->description, text);
    }

    QVariant RuntimeAction::categoryOverride() const {
        return d_ptr->category;
    }

    void RuntimeAction::setCategoryOverride(const QVariant &text) {
        setValue(this, d_ptr->category, text);
    }

    QStringList RuntimeAction::keywords() const {
        return d_ptr->keywords;
    }

    void RuntimeAction::setKeywords(const QStringList &keywords) {
        if (d_ptr->keywords != keywords) {
            d_ptr->keywords = keywords;
            Q_EMIT changed();
        }
    }

    QVariant RuntimeAction::iconOverride() const {
        return d_ptr->icon;
    }

    void RuntimeAction::setIconOverride(const ActionIcon &icon) {
        setIconOverrideValue(QVariant::fromValue(icon));
    }

    void RuntimeAction::resetIconOverride() {
        setIconOverrideValue({});
    }

    void RuntimeAction::setIconOverrideValue(const QVariant &icon) {
        setValue(this, d_ptr->icon, icon);
    }

    std::optional<QAction::MenuRole> RuntimeAction::menuRoleOverride() const {
        return d_ptr->menuRoleOverride;
    }

    void RuntimeAction::setMenuRoleOverride(std::optional<QAction::MenuRole> role) {
        if (d_ptr->menuRoleOverride != role) {
            d_ptr->menuRoleOverride = role;
            Q_EMIT changed();
        }
    }

    void RuntimeAction::resetMenuRoleOverride() {
        setMenuRoleOverride(std::nullopt);
    }

    QVariant RuntimeAction::menuRoleOverrideValue() const {
        const auto role = menuRoleOverride();
        return role ? QVariant::fromValue(*role) : QVariant();
    }

    void RuntimeAction::setMenuRoleOverrideValue(const QVariant &role) {
        if (role.isNull()) {
            resetMenuRoleOverride();
            return;
        }
        bool ok = false;
        const auto value = role.toInt(&ok);
        if (ok && value >= QAction::NoRole && value <= QAction::QuitRole) {
            setMenuRoleOverride(static_cast<QAction::MenuRole>(value));
        }
    }

    bool RuntimeAction::trigger(QObject *source) {
        if (!isEnabled()) {
            return false;
        }
        Q_EMIT triggered(source, isCheckable() && !isChecked());
        return true;
    }

    void RuntimeAction::setRegistered(bool registered) {
        d_ptr->registrations += registered ? 1 : -1;
    }

}
