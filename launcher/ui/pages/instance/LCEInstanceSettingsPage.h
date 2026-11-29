#pragma once

#include <QWidget>

#include "ui/pages/BasePage.h"

class QLabel;
class QLineEdit;
class LCEInstance;

class LCEInstanceSettingsPage final : public QWidget, public BasePage {
    Q_OBJECT
   public:
    explicit LCEInstanceSettingsPage(LCEInstance* instance, QWidget* parent = nullptr);

    QString displayName() const override { return tr("LCE Profile"); }
    QIcon icon() const override { return QIcon::fromTheme("instance-settings"); }
    QString id() const override { return "lce-profile"; }
    bool apply() override;

   private slots:
    void chooseSkin();
    void clearSkin();

   private:
    LCEInstance* m_instance;
    QLineEdit* m_username;
    QLineEdit* m_runnerCommand;
    QLabel* m_skinStatus;
    QString m_selectedSkin;
    bool m_clearSkinRequested = false;
};
