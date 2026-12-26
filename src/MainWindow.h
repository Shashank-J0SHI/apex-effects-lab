#pragma once

#include <QCheckBox>
#include <QLabel>
#include <QLineEdit>
#include <QMainWindow>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSlider>
#include <QToolButton>
#include <QTreeWidget>
#include "BarOutput.h"
#include "Memory.h"
#include "OpenRGBEffectPage.h"
#include "SimView.h"

// Creates an effect by class name with a name and visible default colors.
RGBEffect* CreateEffect(const std::string& class_name, const std::string& ui_name);

// Three columns: the effect list, the preview with the bar controls, and the settings.
class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    // remember: keep favorites and settings in a file. Tests and tools leave it off.
    explicit MainWindow(bool remember = false);
    ~MainWindow();

    bool        SelectEffect(const QString& class_name);
    void        SelectStartEffect();
    void        ResetEffect();
    void        SetFavorite(const QString& class_name, bool on);
    void        Filter(const QString& text);

    RGBEffect*  Current() const         { return page ? page->GetEffect() : nullptr; }
    QStringList VisibleEffects() const;
    int         PowerLimit() const      { return limit->value(); }
    int         MissingWidth() const;   // how much too narrow the settings column is
    QPixmap     GrabSettings()          { return page->grab(); }

    // Turns "Send to bars" on or off. Returns false if sending did not start.
    bool        SendToBars(bool on);
    bool        SendingToBars() const   { return output.Running(); }

private:
    QWidget*    MakeList();
    QWidget*    MakeMiddle();
    QWidget*    MakeSettings();
    QWidget*    MakeBarCard();
    QWidget*    MakeDetails();

    void        FillList();
    void        ShowEffect(const QString& class_name);
    void        CloseEffect();
    void        SetRunning(bool running);
    void        RefreshBars();
    void        ShowError(const std::string& error);

    std::vector<SimDevice>  devices;
    BarOutput               output;
    Memory                  memory;
    QString                 current;

    QLineEdit*              search;
    QTreeWidget*            tree;

    QLabel*                 name;
    QLabel*                 summary;
    QToolButton*            star;
    QPushButton*            toggle;
    SimView*                view;

    QPushButton*            send;
    QLabel*                 state;
    QSlider*                limit;
    QLabel*                 limit_value;
    QLabel*                 load;
    QLabel*                 hint;
    QLabel*                 problem;

    QWidget*                details;
    QLabel*                 timing;
    QPlainTextEdit*         bytes;

    QScrollArea*            page_area;
    QPushButton*            presets;
    QPushButton*            reset;
    OpenRGBEffectPage*      page = nullptr;
};
