#pragma once

#include <QList>
#include <QUrl>

#include "minecraft/MinecraftInstance.h"

struct LCEEdition {
    QString id;
    QString name;
    QString description;
    QUrl downloadUrl;
    bool modded = false;
};

const QList<LCEEdition>& lceEditions();
const LCEEdition* findLCEEdition(const QString& id);

class LCEInstance final : public MinecraftInstance {
    Q_OBJECT
   public:
    LCEInstance(SettingsObject* globalSettings, std::unique_ptr<SettingsObject> settings, const QString& rootDir);

    void saveNow() override {}
    void loadSpecificSettings() override;
    QString typeName() const override { return tr("Legacy Console Edition"); }
    QSet<QString> traits() const override { return {}; }
    bool canExport() const override { return false; }
    void populateLaunchMenu(QMenu*) override {}
    QString gameRoot() const override;
    QMap<QString, QString> getVariables() override;
    QProcessEnvironment createEnvironment() override;
    QList<Task::Ptr> createUpdateTask() override { return {}; }
    LaunchTask* createLaunchTask(AuthSessionPtr account, MinecraftTarget::Ptr targetToJoin) override;
    QString getStatusbarDescription() override;

   private:
    friend class LCELaunchStep;

    bool writeSkinPack(QString* error) const;
};
