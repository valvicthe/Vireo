#include "LCEInstance.h"

#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QSaveFile>

#include "Commandline.h"
#include "FileSystem.h"
#include "LoggedProcess.h"
#include "MessageLevel.h"
#include "Json.h"
#include "java/JavaUtils.h"
#include "launch/LaunchTask.h"
#include "launch/steps/PostLaunchCommand.h"
#include "launch/steps/PreLaunchCommand.h"
#include "launch/steps/TextPrint.h"

namespace {
const QList<LCEEdition> editions{
    { "neoLegacy", "neoLegacy", "A backport of newer title updates and minigames.",
      QUrl("https://git.neolegacy.dev/neoStudiosLCE/neoLegacy/releases/download/latest/neoLegacyWindows64.zip"), false },
    { "cafeberry", "Cafeberry", "A project aiming to faithfully backport title updates and add cross-play.",
      QUrl("https://gitea.str1k3r.xyz/cafeberry/cafeberry/releases/download/latest/LCEWindows64.zip"), false },
    { "refourj", "ReFourJ", "A native PC port of the PlayStation 4 Edition client.",
      QUrl("https://git.neolegacy.dev/ProjectLCE/Client/releases/download/latest/MinecraftPS4Edition.zip"), false },
    { "legacy_nether_fork", "Hellish Ends", "A modded build with Nether, End, and Aether changes.",
      QUrl("https://github.com/deadvoxelx/ThatModdedRepo/releases/download/nightly/LCEWindows64.zip"), true },
    { "moon_edition", "Minecraft: Moon Edition", "A modded Galacticraft port for Legacy Console Edition.",
      QUrl("https://github.com/blazin-blaze/moon-edition/releases/latest/download/moonEditionWindows64.zip"), true },
};

void appendU32(QByteArray& data, quint32 value)
{
    data.append(static_cast<char>(value & 0xff));
    data.append(static_cast<char>((value >> 8) & 0xff));
    data.append(static_cast<char>((value >> 16) & 0xff));
    data.append(static_cast<char>((value >> 24) & 0xff));
}

void appendUtf16(QByteArray& data, const QString& value)
{
    for (const QChar character : value) {
        const auto codeUnit = character.unicode();
        data.append(static_cast<char>(codeUnit & 0xff));
        data.append(static_cast<char>((codeUnit >> 8) & 0xff));
    }
}

QString skinIdentifier(const QString& username)
{
    quint32 hash = 0;
    for (const QChar character : username)
        hash = hash * 31 + character.unicode();

    const auto magnitude = (hash & 0x80000000u) ? 0u - hash : hash;
    return QString("%1").arg(static_cast<qulonglong>(magnitude), 8, 10, QChar('0')).right(8);
}

QByteArray makeSkinPack(const QString& username, const QImage& image, QString* error)
{
    QByteArray png;
    QBuffer pngBuffer(&png);
    if (!pngBuffer.open(QIODevice::WriteOnly) || !image.save(&pngBuffer, "PNG")) {
        *error = QObject::tr("Could not encode the selected skin as a PNG.");
        return {};
    }

    const QString id = skinIdentifier(username);
    const QString skinPath = QString("dlcskin%1.png").arg(id);
    const QString animation = image.height() == 64 ? "0x00040000" : "0x00000000";
    const QList<QPair<QString, QString>> properties{
        { "ANIM", animation },
        { "DISPLAYNAME", username },
        { "GAME_FLAGS", "0x18" },
        { "FREE", "1" },
        { "THEMENAME", "Vireo" },
        { "CAPEPATH", QString("dlccape%1.png").arg(id) },
    };

    QByteArray pack;
    appendU32(pack, 3);
    appendU32(pack, static_cast<quint32>(properties.size()));
    for (int i = 0; i < properties.size(); ++i) {
        appendU32(pack, static_cast<quint32>(i));
        appendU32(pack, static_cast<quint32>(properties[i].first.size()));
        appendUtf16(pack, properties[i].first);
        appendU32(pack, 0);
    }

    appendU32(pack, 1);
    appendU32(pack, static_cast<quint32>(png.size()));
    appendU32(pack, 0);
    appendU32(pack, static_cast<quint32>(skinPath.size()));
    appendUtf16(pack, skinPath);
    appendU32(pack, 0);

    appendU32(pack, static_cast<quint32>(properties.size()));
    for (int i = 0; i < properties.size(); ++i) {
        appendU32(pack, static_cast<quint32>(i));
        appendU32(pack, static_cast<quint32>(properties[i].second.size()));
        appendUtf16(pack, properties[i].second);
        appendU32(pack, 0);
    }
    pack.append(png);
    return pack;
}

bool writeFileAtomically(const QString& path, const QByteArray& data, QString* error)
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit()) {
        *error = QObject::tr("Could not write %1: %2").arg(path, file.errorString());
        return false;
    }
    return true;
}
}  // namespace

class LCELaunchStep final : public LaunchStep {
    Q_OBJECT
   public:
    LCELaunchStep(LaunchTask* parent, LCEInstance* instance) : LaunchStep(parent), m_instance(instance)
    {
        connect(&m_process, &LoggedProcess::log, this, &LCELaunchStep::logLines);
        connect(&m_process, &LoggedProcess::stateChanged, this, &LCELaunchStep::onStateChanged);
    }

    void executeTask() override
    {
        const QString username = m_instance->settings()->get("LCEUsername").toString();
        static const QRegularExpression usernamePattern("^[A-Za-z0-9_]{3,16}$");
        if (!usernamePattern.match(username).hasMatch()) {
            emitFailed(tr("Enter a Legacy Console Edition username containing 3 to 16 letters, numbers, or underscores."));
            return;
        }

        QString error;
        const QString clientDirectory = m_instance->gameRoot();
        const QString executable = FS::PathCombine(clientDirectory, "Minecraft.Client.exe");
        if (clientDirectory.isEmpty() || !QFileInfo::exists(executable)) {
            emitFailed(tr("Could not find Minecraft.Client.exe in this Legacy Console Edition installation."));
            return;
        }

        if (!writeFileAtomically(FS::PathCombine(clientDirectory, "username.txt"), username.toUtf8(), &error)) {
            emitFailed(error);
            return;
        }
        if (!m_instance->writeSkinPack(&error)) {
            emitFailed(error);
            return;
        }

        QStringList arguments;
        QString program;
        const QString runnerCommand = m_instance->settings()->get("LCERunnerCommand").toString().trimmed();
        if (!runnerCommand.isEmpty()) {
            arguments = Commandline::splitArgs(runnerCommand);
            if (arguments.isEmpty()) {
                emitFailed(tr("The Legacy Console Edition runner command is empty."));
                return;
            }
            const QString command = arguments.takeFirst();
            program = QStandardPaths::findExecutable(command);
            if (program.isEmpty() && QFileInfo(command).isExecutable())
                program = command;
            if (program.isEmpty()) {
                emitFailed(tr("Could not find the configured Legacy Console Edition runner: %1").arg(command));
                return;
            }
            arguments.append(executable);
        } else {
#ifdef Q_OS_WIN
            program = executable;
#else
            program = QStandardPaths::findExecutable("wine");
            if (program.isEmpty()) {
                emitFailed(tr("Wine was not found. Configure a Legacy Console Edition runner in the instance settings."));
                return;
            }
            arguments.append(executable);
#endif
        }

        emit logLine(tr("Ely.by accounts are not supported by Legacy Console Edition clients. Using the instance username."),
                     MessageLevel::Launcher);
        emit logLine(tr("Starting %1").arg(program), MessageLevel::Launcher);
        m_process.setWorkingDirectory(clientDirectory);
        m_process.setProcessEnvironment(m_instance->createLaunchEnvironment());
        m_process.start(program, arguments);
    }

    bool abort() override
    {
        const auto state = m_process.state();
        if (state == LoggedProcess::Running || state == LoggedProcess::Starting)
            m_process.kill();
        return true;
    }

   private slots:
    void onStateChanged(LoggedProcess::State state)
    {
        switch (state) {
            case LoggedProcess::FailedToStart:
                emitFailed(tr("Could not start the Legacy Console Edition client: %1").arg(m_process.errorString()));
                break;
            case LoggedProcess::Aborted:
                m_parent->setPid(-1);
                m_instance->setMinecraftRunning(false);
                emitFailed(tr("Legacy Console Edition client was stopped."));
                break;
            case LoggedProcess::Crashed:
                m_parent->setPid(-1);
                m_instance->setMinecraftRunning(false);
                emitFailed(tr("Legacy Console Edition client crashed."));
                break;
            case LoggedProcess::Finished:
                m_parent->setPid(-1);
                m_instance->setMinecraftRunning(false);
                if (m_process.exitCode() == 0)
                    emitSucceeded();
                else
                    emitFailed(tr("Legacy Console Edition client exited with code %1.").arg(m_process.exitCode()));
                break;
            case LoggedProcess::Running:
                m_parent->setPid(m_process.processId());
                m_instance->setMinecraftRunning(true);
                emit logLine(tr("Legacy Console Edition process ID: %1").arg(m_process.processId()), MessageLevel::Launcher);
                break;
            case LoggedProcess::NotRunning:
            case LoggedProcess::Starting:
                break;
        }
    }

   private:
    LCEInstance* m_instance;
    LoggedProcess m_process;
};

const QList<LCEEdition>& lceEditions()
{
    return editions;
}

const LCEEdition* findLCEEdition(const QString& id)
{
    for (const auto& edition : editions) {
        if (edition.id == id)
            return &edition;
    }
    return nullptr;
}

LCEInstance::LCEInstance(SettingsObject* globalSettings, std::unique_ptr<SettingsObject> settings, const QString& rootDir)
    : MinecraftInstance(globalSettings, std::move(settings), rootDir)
{}

void LCEInstance::loadSpecificSettings()
{
    if (isSpecificSettingsLoaded())
        return;

    m_settings->set("InstanceType", "LCE");
    m_settings->registerSetting("LCEEdition", "");
    m_settings->registerSetting("LCEClientDir", ".");
    m_settings->registerSetting("LCEUsername", "Player");
    m_settings->registerSetting("LCESkinPath", "");
    m_settings->registerSetting("LCERunnerCommand", "");
    auto environmentSetting = m_settings->registerSetting("OverrideEnv", false);
    if (auto* global = globalSettings(); global && global->getSetting("Env"))
        m_settings->registerOverride(global->getSetting("Env"), environmentSetting);
    setSpecificSettingsLoaded(true);
}

QString LCEInstance::gameRoot() const
{
    const QString relativePath = QDir::cleanPath(settings()->get("LCEClientDir").toString());
    if (relativePath.isEmpty() || relativePath == ".")
        return instanceRoot();
    if (QDir::isAbsolutePath(relativePath) || relativePath == ".." || relativePath.startsWith("../"))
        return {};
    return QDir(instanceRoot()).absoluteFilePath(relativePath);
}

QMap<QString, QString> LCEInstance::getVariables()
{
    return {
        { "INST_NAME", name() },
        { "INST_ID", id() },
        { "INST_DIR", QDir::toNativeSeparators(QDir(instanceRoot()).absolutePath()) },
        { "INST_MC_DIR", QDir::toNativeSeparators(QDir(gameRoot()).absolutePath()) },
        { "NO_COLOR", "1" },
    };
}

QProcessEnvironment LCEInstance::createEnvironment()
{
    QProcessEnvironment environment = CleanEnviroment();
    const auto variables = getVariables();
    for (auto iter = variables.cbegin(); iter != variables.cend(); ++iter)
        environment.insert(iter.key(), iter.value());

    const auto customEnvironment = Json::toMap(settings()->get("Env").toString());
    for (auto iter = customEnvironment.cbegin(); iter != customEnvironment.cend(); ++iter)
        environment.insert(iter.key(), iter.value().toString());
    return environment;
}

LaunchTask* LCEInstance::createLaunchTask([[maybe_unused]] AuthSessionPtr account, [[maybe_unused]] MinecraftTarget::Ptr targetToJoin)
{
    auto task = LaunchTask::create(this);
    auto* taskPtr = task.get();
    task->appendStep(makeShared<TextPrint>(taskPtr, tr("Legacy Console Edition client: %1\n").arg(getStatusbarDescription()),
                                          MessageLevel::Launcher));

    if (!gameRoot().isEmpty() && !getPreLaunchCommand().isEmpty()) {
        auto preLaunch = makeShared<PreLaunchCommand>(taskPtr);
        preLaunch->setWorkingDirectory(gameRoot());
        task->appendStep(preLaunch);
    }
    task->appendStep(makeShared<LCELaunchStep>(taskPtr, this));
    if (!getPostExitCommand().isEmpty()) {
        auto postExit = makeShared<PostLaunchCommand>(taskPtr);
        postExit->setWorkingDirectory(gameRoot());
        task->appendStep(postExit);
    }
    return task.release();
}

QString LCEInstance::getStatusbarDescription()
{
    const auto* edition = findLCEEdition(settings()->get("LCEEdition").toString());
    return edition ? edition->name : tr("Legacy Console Edition");
}

bool LCEInstance::writeSkinPack(QString* error) const
{
    QString skinPath = settings()->get("LCESkinPath").toString();
    if (skinPath.isEmpty())
        return true;
    if (!QDir::isAbsolutePath(skinPath))
        skinPath = QDir(instanceRoot()).absoluteFilePath(skinPath);

    QImageReader reader(skinPath);
    if (reader.format().toLower() != "png" || !reader.canRead()) {
        *error = tr("The selected skin is not a readable PNG image.");
        return false;
    }
    const QSize size = reader.size();
    if (size != QSize(64, 32) && size != QSize(64, 64)) {
        *error = tr("Legacy Console Edition skins must be 64x32 or 64x64 PNG images.");
        return false;
    }

    const QImage image = reader.read();
    if (image.isNull()) {
        *error = tr("Could not load the selected skin PNG.");
        return false;
    }

    const QByteArray pack = makeSkinPack(settings()->get("LCEUsername").toString(), image, error);
    if (pack.isEmpty())
        return false;

    const QString skinDirectory = FS::PathCombine(gameRoot(), "Windows64Media", "DLC", "Custom Skins");
    if (!QDir().mkpath(skinDirectory)) {
        *error = tr("Could not create the Legacy Console Edition custom skins directory.");
        return false;
    }
    return writeFileAtomically(FS::PathCombine(skinDirectory, "Skin.pck"), pack, error);
}

#include "LCEInstance.moc"
