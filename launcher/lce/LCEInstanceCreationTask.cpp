#include "LCEInstanceCreationTask.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <utility>

#include "Application.h"
#include "FileSystem.h"
#include "archive/ExtractZipTask.h"
#include "lce/LCEInstance.h"
#include "net/Download.h"
#include "net/NetJob.h"
#include "settings/INISettingsObject.h"

LCEInstanceCreationTask::LCEInstanceCreationTask(QString editionId) : m_editionId(std::move(editionId)) {}

bool LCEInstanceCreationTask::abort()
{
    if (!canAbort())
        return false;

    m_cancelled = true;
    if (m_downloadJob && m_downloadJob->isRunning())
        return m_downloadJob->abort();
    if (m_extractTask && m_extractTask->isRunning())
        return m_extractTask->abort();

    emitAborted();
    return true;
}

void LCEInstanceCreationTask::executeTask()
{
    const auto* edition = findLCEEdition(m_editionId);
    if (!edition) {
        fail(tr("The selected Legacy Console Edition client is not available."));
        return;
    }

    setAbortable(true);
    setStatus(tr("Downloading %1").arg(edition->name));
    m_archivePath = FS::PathCombine(m_stagingPath, "lce-client.zip");
    m_downloadJob = makeShared<NetJob>(tr("Legacy Console Edition client download"), APPLICATION->network());
    m_downloadJob->addNetAction(Net::Download::makeFile(edition->downloadUrl, m_archivePath));
    connect(m_downloadJob.get(), &Task::succeeded, this, &LCEInstanceCreationTask::downloadSucceeded);
    connect(m_downloadJob.get(), &Task::failed, this, &LCEInstanceCreationTask::fail);
    connect(m_downloadJob.get(), &Task::aborted, this, [this] { emitAborted(); });
    connect(m_downloadJob.get(), &Task::progress, this, &Task::setProgress);
    m_downloadJob->start();
}

void LCEInstanceCreationTask::downloadSucceeded()
{
    if (m_cancelled) {
        emitAborted();
        return;
    }

    m_downloadJob.reset();
    setStatus(tr("Extracting Legacy Console Edition client"));
    m_extractTask = makeShared<MMCZip::ExtractZipTask>(m_archivePath, QDir(m_stagingPath));
    connect(m_extractTask.get(), &Task::succeeded, this, &LCEInstanceCreationTask::extractionSucceeded);
    connect(m_extractTask.get(), &Task::failed, this, &LCEInstanceCreationTask::fail);
    connect(m_extractTask.get(), &Task::aborted, this, [this] { emitAborted(); });
    connect(m_extractTask.get(), &Task::progress, this, &Task::setProgress);
    m_extractTask->start();
}

void LCEInstanceCreationTask::extractionSucceeded()
{
    if (m_cancelled) {
        emitAborted();
        return;
    }

    m_extractTask.reset();
    finishCreation();
}

void LCEInstanceCreationTask::finishCreation()
{
    if (!QFile::remove(m_archivePath) && QFileInfo::exists(m_archivePath)) {
        fail(tr("Could not remove the downloaded client archive from the new instance."));
        return;
    }

    const QString executableName = "Minecraft.Client.exe";
    QString executablePath;
    QDirIterator iterator(m_stagingPath, QDir::Files, QDirIterator::Subdirectories);
    while (iterator.hasNext()) {
        const QString candidate = iterator.next();
        if (QFileInfo(candidate).fileName() == executableName) {
            executablePath = candidate;
            break;
        }
    }
    if (executablePath.isEmpty()) {
        fail(tr("The downloaded archive does not contain Minecraft.Client.exe."));
        return;
    }

    const QString clientDirectory = QDir(m_stagingPath).relativeFilePath(QFileInfo(executablePath).absolutePath());
    const QString settingsPath = FS::PathCombine(m_stagingPath, "instance.cfg");
    INISettingsObject settings(settingsPath);
    settings.registerSetting("InstanceType", "LCE");
    settings.registerSetting("LCEEdition", "");
    settings.registerSetting("LCEClientDir", ".");
    settings.registerSetting("LCEUsername", "Player");
    settings.registerSetting("LCESkinPath", "");
    settings.registerSetting("LCERunnerCommand", "");

    if (!settings.set("InstanceType", "LCE") || !settings.set("LCEEdition", m_editionId) ||
        !settings.set("LCEClientDir", clientDirectory)) {
        fail(tr("Could not save the Legacy Console Edition instance settings."));
        return;
    }

    emitSucceeded();
}

void LCEInstanceCreationTask::fail(const QString& reason)
{
    if (m_cancelled) {
        emitAborted();
        return;
    }
    m_downloadJob.reset();
    m_extractTask.reset();
    emitFailed(reason);
}
