#pragma once

#include <QDialog>

class AtariSystem;

namespace Ui {
class ToolsWindow;
}

class ToolsWindow : public QDialog {
public:
    ToolsWindow(QWidget *parent = 0);
    ~ToolsWindow();
    void setAtariSystem(AtariSystem *system);
    void refresh();

private:
    Ui::ToolsWindow *ui;
    AtariSystem *atari;

    void updateRegisters();
    void updateRam();
    void updatePcSummary();
    void updateTiaWrites();
    void updateScreen();
    void stepCpu();
    void stepTia();
    void stepScanline();
    void stepFrame();
};
