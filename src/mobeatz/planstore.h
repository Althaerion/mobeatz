#ifndef MOBEATZ_PLANSTORE_H
#define MOBEATZ_PLANSTORE_H

#include "trainingplan.h"

#include <QObject>

/** The delivered and the own plans, for the page PlansPage.qml. */
class PlanStore : public QObject {
    Q_OBJECT
    /** Each: id, name, seconds, builtin, foreign, error, groups and sections (TrainingPlan::toVariant). */
    Q_PROPERTY(QVariantList plans READ plans NOTIFY changed)

  public:
    explicit PlanStore(const QString &folder = defaultFolder(), QObject *parent = nullptr);
    /** Documents/Mobeatz/Vorgaben. Programs of QZ (.xml) that are put there appear in the list. */
    static QString defaultFolder();
    QString folder() const { return m_folder; }

    QVariantList plans() const;
    /** Also a Standardtest, which is not in the list. Without sections for an unknown id. */
    TrainingPlan plan(const QString &id) const;

    Q_INVOKABLE void refresh();
    /** Saves an own plan, with an empty id a new one. Returns what is wrong in German, empty when it was saved. */
    Q_INVOKABLE QString save(const QString &id, const QString &name, const QVariantList &groups);
    /** Deletes an own plan. */
    Q_INVOKABLE bool remove(const QString &id);
    /** Name of a target for an entry of the editor: "Zone 2" */
    Q_INVOKABLE QString targetText(const QString &kind, int value) const;
    Q_INVOKABLE int maximum(const QString &kind) const;

  signals:
    void changed();

  private:
    QString path(const QString &id) const;

    QString m_folder;
    QVector<TrainingPlan> m_plans;
};

#endif // MOBEATZ_PLANSTORE_H
