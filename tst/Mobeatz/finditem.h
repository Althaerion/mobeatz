#ifndef MOBEATZ_FINDITEM_H
#define MOBEATZ_FINDITEM_H

#include <QQuickItem>

// Also finds items that a Repeater or Loader has created
inline QQuickItem *findItem(QQuickItem *parent, const QString &name) {
    if (!parent || parent->objectName() == name)
        return parent;
    for (QQuickItem *child : parent->childItems()) {
        if (QQuickItem *found = findItem(child, name))
            return found;
    }
    return nullptr;
}

#endif // MOBEATZ_FINDITEM_H
