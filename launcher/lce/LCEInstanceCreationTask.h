#pragma once

#include "QObjectPtr.h"
#include "InstanceTask.h"

class NetJob;
namespace MMCZip {
class ExtractZipTask;
}

class LCEInstanceCreationTask final : public InstanceTask {
    Q_OBJECT
   public:
    explicit LCEInstanceCreationTask(QString editionId);

    bool abort() override;

   protected:
    void executeTask() override;

   private slots:
    void downloadSucceeded();
    void extractionSucceeded();

   private:
    void finishCreation();
    void fail(const QString& reason);

    QString m_editionId;
    QString m_archivePath;
    shared_qobject_ptr<NetJob> m_downloadJob;
    shared_qobject_ptr<MMCZip::ExtractZipTask> m_extractTask;
    bool m_cancelled = false;
};
