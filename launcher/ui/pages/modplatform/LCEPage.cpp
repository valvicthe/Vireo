#include "LCEPage.h"

#include <QComboBox>
#include <QLabel>
#include <QVBoxLayout>

#include "lce/LCEInstance.h"
#include "lce/LCEInstanceCreationTask.h"
#include "ui/dialogs/NewInstanceDialog.h"

LCEPage::LCEPage(NewInstanceDialog* dialog, QWidget* parent)
    : QWidget(parent), m_dialog(dialog), m_editions(new QComboBox(this)), m_description(new QLabel(this))
{
    auto* layout = new QVBoxLayout(this);
    auto* intro = new QLabel(
        tr("Install a standalone Windows Legacy Console Edition client. These clients are separate from Java Edition and do not use Java mod loaders. Linux and macOS need Wine or another configured runner."),
        this);
    intro->setWordWrap(true);
    layout->addWidget(intro);
    layout->addWidget(m_editions);

    m_description->setWordWrap(true);
    layout->addWidget(m_description);

    auto* accountNotice = new QLabel(
        tr("Ely.by accounts are not for LCE clients and cannot be used with them. Set an in-game username and optional skin PNG in the instance settings."),
        this);
    accountNotice->setWordWrap(true);
    layout->addWidget(accountNotice);

    auto* attribution = new QLabel(
        tr("Client choices follow the currently available editions in <a href=\"https://github.com/LCE-Hub/LCE-Emerald-Launcher\">LCE Emerald Launcher</a>."),
        this);
    attribution->setWordWrap(true);
    attribution->setOpenExternalLinks(true);
    layout->addWidget(attribution);
    layout->addStretch(1);

    for (const auto& edition : lceEditions())
        m_editions->addItem(edition.name, edition.id);

    connect(m_editions, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &LCEPage::updateEdition);
}

void LCEPage::openedImpl()
{
    updateEdition();
}

void LCEPage::updateEdition()
{
    const auto* edition = findLCEEdition(m_editions->currentData().toString());
    if (!edition) {
        m_description->clear();
        m_dialog->setSuggestedPack();
        return;
    }

    QString description = edition->description;
    if (edition->modded)
        description += tr("\nThis is a modded LCE build.");
    m_description->setText(description);
    m_dialog->setSuggestedPack(edition->name, new LCEInstanceCreationTask(edition->id));
}
