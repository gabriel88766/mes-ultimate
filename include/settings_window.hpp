#pragma once

#include <QDialog>

namespace Ui {
class SettingsWindow;
}

class SettingsWindow : public QDialog {
public:
    SettingsWindow(QWidget *parent = 0);
    ~SettingsWindow();
    void setPal(bool pal);
    void setRegionChangedCallback(void (*callback)(void *, bool), void *context);

private:
    Ui::SettingsWindow *ui;
    void (*regionCallback)(void *, bool);
    void *regionContext;
};
