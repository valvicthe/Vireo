#pragma once

#include <QWidget>

#include "ui/pages/BasePage.h"

class QComboBox;
class QLabel;
class NewInstanceDialog;

class LCEPage final : public QWidget, public BasePage {
    Q_OBJECT
   public:
    explicit LCEPage(NewInstanceDialog* dialog, QWidget* parent = nullptr);

    QString displayName() const override { return tr("Legacy Console"); }
    QIcon icon() const override { return QIcon::fromTheme("minecraft"); }
    QString id() const override { return "lce"; }
    QString helpPage() const override { return QString(); }
    void openedImpl() override;

   private slots:
    void updateEdition();

   private:
    NewInstanceDialog* m_dialog;
    QComboBox* m_editions;
    QLabel* m_description;
};
