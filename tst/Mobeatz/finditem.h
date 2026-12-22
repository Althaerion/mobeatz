#ifndef MOBEATZ_FINDITEM_H
#define MOBEATZ_FINDITEM_H

#include <QQuickItem>

// Also finds items that a Repeater or Loader has created. Two pages may have a button of the same name: a visible one
// comes first, else the first of all
inline QQuickItem *findItem(QQuickItem *parent, const QString &name) {
    if (!parent || (parent->objectName() == name && parent->isVisible()))
        return parent;
    QQuickItem *hidden = parent->objectName() == name ? parent : nullptr;
    for (QQuickItem *child : parent->childItems()) {
        QQuickItem *found = findItem(child, name);
        if (found && found->isVisible())
            return found;
        if (!hidden)
            hidden = found;
    }
    return hidden;
}

#endif // MOBEATZ_FINDITEM_H
