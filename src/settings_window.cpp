#include "settings_window.hpp"
#include "ui_settingswindow.h"

#include <QSignalBlocker>

SettingsWindow::SettingsWindow(QWidget *parent) : QDialog(parent) {
    ui = new Ui::SettingsWindow;
    ui->setupUi(this);
    regionCallback = 0;
    regionContext = 0;

    connect(ui->videoButton, &QPushButton::clicked, this, [this]() {
        ui->pagesStack->setCurrentWidget(ui->videoPage);
    });
    connect(ui->audioButton, &QPushButton::clicked, this, [this]() {
        ui->pagesStack->setCurrentWidget(ui->audioPage);
    });
    connect(ui->inputButton, &QPushButton::clicked, this, [this]() {
        ui->pagesStack->setCurrentWidget(ui->inputPage);
    });
    connect(ui->optionsButton, &QPushButton::clicked, this, [this]() {
        ui->pagesStack->setCurrentWidget(ui->optionsPage);
    });
    connect(ui->regionCombo, &QComboBox::currentIndexChanged, this, [this](int index) {
        if (regionCallback != 0) {
            regionCallback(regionContext, index == 1);
        }
    });
    ui->pagesStack->setCurrentWidget(ui->videoPage);
}

SettingsWindow::~SettingsWindow() {
    delete ui;
}

void SettingsWindow::setPal(bool pal) {
    QSignalBlocker blocker(ui->regionCombo);
    ui->regionCombo->setCurrentIndex(pal ? 1 : 0);
}

void SettingsWindow::setRegionChangedCallback(void (*callback)(void *, bool), void *context) {
    regionCallback = callback;
    regionContext = context;
}
