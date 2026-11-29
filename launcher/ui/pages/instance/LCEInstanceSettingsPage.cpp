#include "LCEInstanceSettingsPage.h"

#include <QFileDialog>
#include <QFile>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QImage>
#include <QImageReader>
#include <QImageWriter>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QRegularExpressionValidator>
#include <QSaveFile>
#include <QVBoxLayout>

#include "FileSystem.h"
#include "lce/LCEInstance.h"

LCEInstanceSettingsPage::LCEInstanceSettingsPage(LCEInstance* instance, QWidget* parent)
    : QWidget(parent)
    , m_instance(instance)
    , m_username(new QLineEdit(this))
    , m_runnerCommand(new QLineEdit(this))
    , m_skinStatus(new QLabel(this))
{
    auto* layout = new QVBoxLayout(this);
    auto* notice = new QLabel(
        tr("Ely.by accounts are not for LCE clients and cannot be used with this client. The username below is stored locally for this instance."),
        this);
    notice->setWordWrap(true);
    layout->addWidget(notice);

    auto* form = new QFormLayout();
    m_username->setValidator(new QRegularExpressionValidator(QRegularExpression("^[A-Za-z0-9_]{3,16}$"), m_username));
    form->addRow(tr("In-game username:"), m_username);
    m_runnerCommand->setPlaceholderText(tr("For example: wine"));
    m_runnerCommand->setToolTip(tr("Leave empty to launch natively on Windows or use Wine by default on Linux and macOS."));
    form->addRow(tr("Runner command:"), m_runnerCommand);
    layout->addLayout(form);

    auto* skinButtons = new QHBoxLayout();
    auto* chooseButton = new QPushButton(tr("Upload Skin PNG..."), this);
    auto* clearButton = new QPushButton(tr("Clear Skin"), this);
    skinButtons->addWidget(chooseButton);
    skinButtons->addWidget(clearButton);
    skinButtons->addStretch(1);
    layout->addLayout(skinButtons);
    layout->addWidget(m_skinStatus);
    layout->addStretch(1);

    connect(chooseButton, &QPushButton::clicked, this, &LCEInstanceSettingsPage::chooseSkin);
    connect(clearButton, &QPushButton::clicked, this, &LCEInstanceSettingsPage::clearSkin);

    m_username->setText(instance->settings()->get("LCEUsername").toString());
    m_runnerCommand->setText(instance->settings()->get("LCERunnerCommand").toString());
    const QString skinPath = instance->settings()->get("LCESkinPath").toString();
    m_skinStatus->setText(skinPath.isEmpty() ? tr("No custom skin selected.") : tr("Current skin: %1").arg(skinPath));
}

void LCEInstanceSettingsPage::chooseSkin()
{
    const QString path = QFileDialog::getOpenFileName(this, tr("Choose a Legacy Console Edition skin"), {},
                                                      tr("PNG images (*.png)"));
    if (path.isEmpty())
        return;

    QImageReader reader(path);
    if (reader.format().toLower() != "png" || !reader.canRead() ||
        (reader.size() != QSize(64, 32) && reader.size() != QSize(64, 64))) {
        QMessageBox::warning(this, tr("Invalid skin"), tr("Choose a readable 64x32 or 64x64 PNG skin."));
        return;
    }

    m_selectedSkin = path;
    m_clearSkinRequested = false;
    m_skinStatus->setText(tr("Selected skin: %1").arg(QFileInfo(path).fileName()));
}

void LCEInstanceSettingsPage::clearSkin()
{
    m_selectedSkin.clear();
    m_clearSkinRequested = true;
    m_skinStatus->setText(tr("No custom skin selected."));
}

bool LCEInstanceSettingsPage::apply()
{
    if (!m_username->hasAcceptableInput()) {
        QMessageBox::warning(this, tr("Invalid username"),
                             tr("Use a username containing 3 to 16 letters, numbers, or underscores."));
        return false;
    }

    QString skinSetting = m_instance->settings()->get("LCESkinPath").toString();
    if (!m_selectedSkin.isEmpty()) {
        QImageReader reader(m_selectedSkin);
        const QImage image = reader.read();
        if (reader.format().toLower() != "png" || image.isNull() ||
            (image.size() != QSize(64, 32) && image.size() != QSize(64, 64))) {
            QMessageBox::warning(this, tr("Skin upload failed"), tr("Choose a readable 64x32 or 64x64 PNG skin."));
            return false;
        }

        const QString destination = FS::PathCombine(m_instance->instanceRoot(), "vireo-skin.png");
        QSaveFile file(destination);
        if (!file.open(QIODevice::WriteOnly)) {
            QMessageBox::warning(this, tr("Skin upload failed"), tr("Could not save the skin image: %1").arg(file.errorString()));
            return false;
        }
        QImageWriter writer(&file, "PNG");
        if (!writer.write(image) || !file.commit()) {
            QMessageBox::warning(this, tr("Skin upload failed"), tr("Could not save the skin image: %1").arg(file.errorString()));
            return false;
        }
        skinSetting = "vireo-skin.png";
    } else if (m_clearSkinRequested) {
        if (!skinSetting.isEmpty()) {
            const QString clientDirectory = m_instance->gameRoot();
            if (!clientDirectory.isEmpty()) {
                const QString skinPackPath =
                    FS::PathCombine(clientDirectory, "Windows64Media", "DLC", "Custom Skins", "Skin.pck");
                if (QFileInfo::exists(skinPackPath) && !QFile::remove(skinPackPath)) {
                    QMessageBox::warning(this, tr("Skin upload failed"),
                                         tr("Could not remove the custom skin pack from the client."));
                    return false;
                }
            }
        }
        skinSetting.clear();
    }

    auto* settings = m_instance->settings();
    if (!settings->set("LCEUsername", m_username->text()) || !settings->set("LCERunnerCommand", m_runnerCommand->text()) ||
        !settings->set("LCESkinPath", skinSetting)) {
        QMessageBox::warning(this, tr("Settings save failed"), tr("Could not save the Legacy Console Edition profile settings."));
        return false;
    }

    m_selectedSkin.clear();
    m_clearSkinRequested = false;
    return true;
}
