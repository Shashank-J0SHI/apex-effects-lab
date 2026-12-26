#include <QComboBox>
#include <QFontDatabase>
#include <QGridLayout>
#include <QMenu>
#include <QScreen>
#include <QShortcut>
#include <QSplitter>
#include <QTimer>
#include <QVBoxLayout>
#include "BarProtocol.h"
#include "EffectInfo.h"
#include "EffectListManager.h"
#include "EffectManager.h"
#include "MainWindow.h"

RGBEffect* CreateEffect(const std::string& class_name, const std::string& ui_name)
{
    RGBEffect* effect = EffectListManager::get()->GetEffectConstructor(class_name)();

    // Several upstream effects never set their own name.
    if(effect->EffectDetails.EffectName.empty()) effect->EffectDetails.EffectName = ui_name;

    static const RGBColor palette[] =
    {
        ToRGBColor(0, 200, 255), ToRGBColor(255, 0, 140), ToRGBColor(255, 170, 0),
        ToRGBColor(90, 255, 60), ToRGBColor(140, 70, 255),
    };
    if(effect->GetUserColors().size() < effect->EffectDetails.UserColors)
    {
        std::vector<RGBColor> colors;
        for(unsigned int i = 0; i < effect->EffectDetails.UserColors; i++) colors.push_back(palette[i % std::size(palette)]);
        effect->SetUserColors(colors);
    }
    return effect;
}

static const char* CARD_STYLE =
    "#card { background: rgba(255,255,255,10); border: 1px solid rgba(255,255,255,22); border-radius: 8px; }"
    "#send { padding: 9px 20px; border-radius: 6px; border: none; font-weight: 600; background: #2f6fed; color: white; }"
    "#send:hover { background: #4a83f2; }"
    "#send:checked { background: #c0392b; }"
    "#send:checked:hover { background: #d3493a; }"
    "#send:focus { border: 2px solid white; }";

static QLabel* SmallLabel(const QString& text = {})
{
    QLabel* label = new QLabel(text);
    label->setStyleSheet("color: #a8a8b0;");
    label->setWordWrap(true);
    return label;
}

static QFrame* Card()
{
    QFrame* card = new QFrame;
    card->setObjectName("card");
    card->setStyleSheet(CARD_STYLE);
    return card;
}

MainWindow::MainWindow(bool remember) : devices(MakeSimDevices())
{
    memory.on_disk = remember;
    memory.Load();

    setWindowTitle("Effects Lab");
    QSize room = screen()->availableSize();
    resize(std::min(1260, room.width() - 40), std::min(800, room.height() - 60));

    QSplitter* columns = new QSplitter;
    columns->addWidget(MakeList());
    columns->addWidget(MakeMiddle());
    columns->addWidget(MakeSettings());
    columns->setStretchFactor(0, 0);
    columns->setStretchFactor(1, 1);
    columns->setStretchFactor(2, 1);
    columns->setChildrenCollapsible(false);
    columns->setSizes({205, 470, 580});
    setCentralWidget(columns);

    FillList();

    QTimer* timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, &MainWindow::RefreshBars);
    timer->start(250);
    RefreshBars();
}

MainWindow::~MainWindow()
{
    output.Stop();
    // The effect thread writes to our devices, so stop it before they go.
    CloseEffect();
    memory.Save();
}

/*---------------------------------------------------------*\
| Left: the effect list                                     |
\*---------------------------------------------------------*/

QWidget* MainWindow::MakeList()
{
    search = new QLineEdit;
    search->setPlaceholderText("Search (Ctrl+F)");
    search->setToolTip("Searches names and descriptions, for example \"fire\", \"music\" or \"star\". Enter opens the first result.");
    search->setClearButtonEnabled(true);

    tree = new QTreeWidget;
    tree->setHeaderHidden(true);
    tree->setIndentation(14);
    tree->setContextMenuPolicy(Qt::CustomContextMenu);

    QWidget*     left = new QWidget;
    QVBoxLayout* box  = new QVBoxLayout(left);
    left->setMinimumWidth(180);
    box->addWidget(search);
    box->addWidget(tree);

    connect(search, &QLineEdit::textChanged, this, &MainWindow::Filter);
    connect(search, &QLineEdit::returnPressed, this, [this]
    {
        QStringList found = VisibleEffects();
        if(!found.isEmpty()) SelectEffect(found.first());
    });
    connect(new QShortcut(QKeySequence::Find, this), &QShortcut::activated, this, [this]{ search->setFocus(); search->selectAll(); });
    connect(tree, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem* item)
    {
        QString class_name = item ? item->data(0, Qt::UserRole).toString() : QString();
        if(!class_name.isEmpty() && class_name != current) ShowEffect(class_name);
    });
    connect(tree, &QTreeWidget::customContextMenuRequested, this, [this](const QPoint& at)
    {
        QTreeWidgetItem* item = tree->itemAt(at);
        QString class_name = item ? item->data(0, Qt::UserRole).toString() : QString();
        if(class_name.isEmpty()) return;
        bool  favorite = memory.favorites.count(class_name.toStdString());
        QMenu menu;
        QAction* action = menu.addAction(favorite ? "Remove from favorites" : "Add to favorites");
        if(menu.exec(tree->viewport()->mapToGlobal(at)) == action) SetFavorite(class_name, !favorite);
    });
    return left;
}

void MainWindow::FillList()
{
    // Rebuilding must not count as choosing an effect.
    QSignalBlocker block(tree);
    tree->clear();

    auto add_group = [this](const QString& title)
    {
        QTreeWidgetItem* group = new QTreeWidgetItem(tree, {title});
        QFont font = group->font(0);
        font.setBold(true);
        group->setFont(0, font);
        group->setFlags(Qt::ItemIsEnabled);
        return group;
    };
    auto add_effect = [](QTreeWidgetItem* group, const effect_names& effect)
    {
        QString class_name = QString::fromStdString(effect.classname);
        QTreeWidgetItem* item = new QTreeWidgetItem(group, {QString::fromStdString(effect.ui_name)});
        item->setData(0, Qt::UserRole, class_name);
        item->setToolTip(0, EffectSummary(class_name));
    };

    std::vector<std::pair<CategoryInfo, std::vector<effect_names>>> groups;
    std::vector<effect_names> favorites;
    for(auto& [category, effects] : EffectListManager::get()->GetCategorizedEffects())
    {
        groups.push_back({DescribeCategory(QString::fromStdString(category)), effects});
        for(const effect_names& effect : effects) if(memory.favorites.count(effect.classname)) favorites.push_back(effect);
    }
    std::stable_sort(groups.begin(), groups.end(), [](auto& a, auto& b){ return a.first.order < b.first.order; });
    if(!favorites.empty()) groups.insert(groups.begin(), {{QString::fromUtf8("\u2605 Favorites"), -1}, favorites});

    for(auto& [info, effects] : groups)
    {
        QTreeWidgetItem* group = add_group(info.title);
        for(const effect_names& effect : effects) add_effect(group, effect);
        group->sortChildren(0, Qt::AscendingOrder);
    }
    tree->expandAll();
    Filter(search->text());

    for(QTreeWidgetItemIterator it(tree); *it; ++it)
    {
        if(!current.isEmpty() && (*it)->data(0, Qt::UserRole).toString() == current)
        {
            tree->setCurrentItem(*it);
            break;
        }
    }
}

void MainWindow::Filter(const QString& text)
{
    for(int g = 0; g < tree->topLevelItemCount(); g++)
    {
        QTreeWidgetItem* group = tree->topLevelItem(g);
        bool             any   = false;
        for(int i = 0; i < group->childCount(); i++)
        {
            QString all   = group->text(0) + " " + group->child(i)->text(0) + " " + group->child(i)->toolTip(0);
            bool    match = all.contains(text.trimmed(), Qt::CaseInsensitive);
            group->child(i)->setHidden(!match);
            any |= match;
        }
        group->setHidden(!any);
    }
}

QStringList MainWindow::VisibleEffects() const
{
    QStringList found;
    for(QTreeWidgetItemIterator it(tree); *it; ++it)
        if(!(*it)->isHidden() && !(*it)->data(0, Qt::UserRole).toString().isEmpty()) found << (*it)->data(0, Qt::UserRole).toString();
    return found;
}

void MainWindow::SetFavorite(const QString& class_name, bool on)
{
    if(on) memory.favorites.insert(class_name.toStdString());
    else   memory.favorites.erase(class_name.toStdString());
    memory.Save();
    FillList();
    if(class_name == current)
    {
        star->setChecked(on);
        star->setText(QString::fromUtf8(on ? "\u2605" : "\u2606"));
    }
}

/*---------------------------------------------------------*\
| Middle: the preview, and what goes to the bars            |
\*---------------------------------------------------------*/

QWidget* MainWindow::MakeMiddle()
{
    name = new QLabel;
    QFont font = name->font();
    font.setPointSizeF(font.pointSizeF() * 1.6);
    font.setBold(true);
    name->setFont(font);
    summary = SmallLabel();

    star = new QToolButton;
    star->setCheckable(true);
    star->setAutoRaise(true);
    star->setText(QString::fromUtf8("\u2606"));
    star->setToolTip("Keep this effect at the top of the list");
    star->setAccessibleName("Favorite");
    connect(star, &QToolButton::clicked, this, [this](bool on){ if(!current.isEmpty()) SetFavorite(current, on); });

    toggle = new QPushButton("Pause");
    toggle->setToolTip("Freezes the effect. The bars keep showing the last colors.");
    connect(toggle, &QPushButton::clicked, this, [this]
    {
        if(page) SetRunning(!EffectManager::Get()->IsActive(page->GetEffect()));
    });

    QHBoxLayout* title = new QHBoxLayout;
    title->addWidget(name);
    title->addWidget(star);
    title->addStretch();
    title->addWidget(toggle);

    view = new SimView(devices);
    QComboBox* shown = new QComboBox;
    shown->addItems({"My bars", "Bars and sample devices"});
    shown->setToolTip("The sample keyboard, strip, fan and logo show how an effect looks on other shapes. You don't need to own them.");
    connect(shown, &QComboBox::currentIndexChanged, this, [this](int index){ view->all_devices = index == 1; });
    QCheckBox* limited = new QCheckBox("Preview the power limit");
    limited->setToolTip("Off: shows the colors the effect makes.\nOn: shows the exact values sent to the bars, dimmed by the power limit. LEDs look brighter than the same values on a screen.");
    connect(limited, &QCheckBox::toggled, this, [this](bool on){ view->show_limited = on; });

    QHBoxLayout* options = new QHBoxLayout;
    options->addWidget(shown);
    options->addWidget(limited);
    options->addStretch();

    QWidget*     middle = new QWidget;
    QVBoxLayout* box    = new QVBoxLayout(middle);
    box->addLayout(title);
    box->addWidget(summary);
    box->addWidget(view, 1);
    box->addLayout(options);
    box->addWidget(MakeBarCard());
    box->addWidget(MakeDetails());
    return middle;
}

QWidget* MainWindow::MakeBarCard()
{
    // Always starts off; the choice is not saved.
    send = new QPushButton("Send to bars");
    send->setObjectName("send");
    send->setCheckable(true);
    send->setToolTip("Plays this effect on your real light bars. Close Apex Light first.");
    connect(send, &QPushButton::toggled, this, [this](bool on)
    {
        if(on)
        {
            ShowError("");
            std::string error = output.Start([v = view]{ return v->BarColors(); });
            if(!error.empty())
            {
                send->setChecked(false);
                ShowError(error);
            }
        }
        else
        {
            output.Stop();
        }
        RefreshBars();
    });
    state = new QLabel;

    limit = new QSlider(Qt::Horizontal);
    limit->setRange(5, qRound(BarOutput::MAX_LOAD * 100));
    limit->setValue(qRound(view->max_load * 100));
    limit->setAccessibleName("Power limit");
    limit->setToolTip("The most light the bars may give, as a share of all LEDs at full white.\nBrighter frames are dimmed evenly. Starts at 10% each time.");
    connect(limit, &QSlider::valueChanged, this, [this](int value){ view->max_load = value / 100.0; RefreshBars(); });
    limit_value = new QLabel;
    limit_value->setMinimumWidth(40);
    limit_value->setAlignment(Qt::AlignRight | Qt::AlignVCenter);

    load    = SmallLabel();
    hint    = new QLabel("The limit is dimming this effect. If the bars look dull or flashes are weak, raise it a little at a time.");
    problem = new QLabel;
    hint->setStyleSheet("color: #f0b44c;");
    problem->setStyleSheet("color: #ff7b6e; font-weight: 600;");
    hint->setWordWrap(true);
    problem->setWordWrap(true);
    problem->hide();

    // The hint keeps its space when hidden, so that the window does not jump.
    QSizePolicy keep = hint->sizePolicy();
    keep.setRetainSizeWhenHidden(true);
    hint->setSizePolicy(keep);

    QFrame*      card = Card();
    QGridLayout* grid = new QGridLayout(card);
    grid->addWidget(send, 0, 0);
    grid->addWidget(state, 0, 1, 1, 2);
    grid->addWidget(problem, 1, 0, 1, 3);
    grid->addWidget(new QLabel("Power limit"), 2, 0);
    grid->addWidget(limit, 2, 1);
    grid->addWidget(limit_value, 2, 2);
    grid->addWidget(load, 3, 0, 1, 3);
    grid->addWidget(hint, 4, 0, 1, 3);
    grid->setColumnStretch(1, 1);
    return card;
}

QWidget* MainWindow::MakeDetails()
{
    QToolButton* open = new QToolButton;
    open->setText("Technical details");
    open->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    open->setAutoRaise(true);
    open->setCheckable(true);

    timing = SmallLabel("-");
    bytes  = new QPlainTextEdit;
    bytes->setReadOnly(true);
    bytes->setLineWrapMode(QPlainTextEdit::NoWrap);
    bytes->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    bytes->setFixedHeight(96);
    bytes->setToolTip("The 4 USB packets of the current frame: LEDs 1-20, 21-40, 41-50, then \"show\".\nEach starts with 01 and the first LED, then green, red and blue for each LED.");

    details = new QWidget;
    QVBoxLayout* inner = new QVBoxLayout(details);
    inner->setContentsMargins(0, 0, 0, 0);
    inner->addWidget(timing);
    inner->addWidget(bytes);

    QWidget*     all = new QWidget;
    QVBoxLayout* box = new QVBoxLayout(all);
    box->setContentsMargins(0, 0, 0, 0);
    box->addWidget(open);
    box->addWidget(details);

    connect(open, &QToolButton::toggled, this, [this, open](bool on)
    {
        open->setArrowType(on ? Qt::DownArrow : Qt::RightArrow);
        details->setVisible(on);
        memory.show_details = on;
        RefreshBars();
    });
    open->setArrowType(Qt::RightArrow);
    details->hide();
    open->setChecked(memory.show_details);
    return all;
}

void MainWindow::ShowError(const std::string& error)
{
    problem->setText(QString::fromStdString(error));
    problem->setVisible(!error.empty());
}

void MainWindow::RefreshBars()
{
    if(send->isChecked() && !output.Running())
    {
        // Sending stopped by itself.
        std::string error = output.Error();
        send->setChecked(false);
        ShowError(error);
    }
    bool live = output.Running();
    send->setText(live ? "Stop sending" : "Send to bars");
    state->setText(live ? "<span style='color:#5fd38a'>\u25CF</span> <b>Live on your bars</b>"
                        : "<span style='color:#8a8a94'>\u25CB</span> Preview only. The bars are not being used.");

    std::vector<RGBColor> colors = view->BarColors();
    double                wanted = BarProtocol::Load(view->EffectColors()), sent = BarProtocol::Load(colors);
    limit_value->setText(QString("%1%").arg(limit->value()));
    load->setText(QString("Light now: the effect makes %1% of full white, %2 %3%.")
                  .arg(wanted * 100, 0, 'f', 1).arg(live ? "the bars get" : "the bars would get").arg(sent * 100, 0, 'f', 1));
    hint->setVisible(wanted > view->max_load + 0.005);

    if(!memory.show_details) return;
    QStringList lines;
    for(const BarProtocol::Packet& p : BarProtocol::Encode(colors))
        lines << QString::fromLatin1(QByteArray((const char*)p.data(), (int)p.size()).toHex(' '));
    QString text = lines.join('\n');
    if(bytes->toPlainText() != text) bytes->setPlainText(text);
}

bool MainWindow::SendToBars(bool on)
{
    send->setChecked(on);
    return output.Running() == on;
}

/*---------------------------------------------------------*\
| Right: the settings                                       |
\*---------------------------------------------------------*/

QWidget* MainWindow::MakeSettings()
{
    QLabel* title = new QLabel("Settings");
    QFont   font  = title->font();
    font.setPointSizeF(font.pointSizeF() * 1.2);
    font.setBold(true);
    title->setFont(font);

    presets = new QPushButton("Presets");
    presets->setToolTip("Save these settings under a name, or load saved ones.");
    reset = new QPushButton("Reset");
    reset->setToolTip("Puts this effect's settings back to their defaults. Saved presets are kept.");
    connect(reset, &QPushButton::clicked, this, &MainWindow::ResetEffect);

    page_area = new QScrollArea;
    page_area->setWidgetResizable(true);
    page_area->setFrameShape(QFrame::NoFrame);

    QHBoxLayout* row = new QHBoxLayout;
    row->addWidget(title);
    row->addStretch();
    row->addWidget(reset);
    row->addWidget(presets);

    QWidget*     right = new QWidget;
    QVBoxLayout* box   = new QVBoxLayout(right);
    right->setMinimumWidth(360);
    box->addLayout(row);
    box->addWidget(page_area);
    return right;
}

int MainWindow::MissingWidth() const
{
    return page ? std::max(0, page->minimumSizeHint().width() - page_area->viewport()->width()) : 0;
}

bool MainWindow::SelectEffect(const QString& class_name)
{
    for(QTreeWidgetItemIterator it(tree); *it; ++it)
    {
        if((*it)->data(0, Qt::UserRole).toString() == class_name)
        {
            tree->setCurrentItem(*it);
            return true;
        }
    }
    return false;
}

void MainWindow::SelectStartEffect()
{
    if(!SelectEffect(QString::fromStdString(memory.last_effect))) SelectEffect("RainbowWave");
}

void MainWindow::ResetEffect()
{
    if(!page) return;
    QString again = current;
    CloseEffect();
    memory.settings.erase(again.toStdString());
    ShowEffect(again);
}

void MainWindow::ShowEffect(const QString& class_name)
{
    CloseEffect();

    std::string ui_name;
    for(auto& [category, effects] : EffectListManager::get()->GetCategorizedEffects())
        for(const effect_names& effect : effects) if(effect.classname == class_name.toStdString()) ui_name = effect.ui_name;

    RGBEffect* effect = CreateEffect(class_name.toStdString(), ui_name);
    current = class_name;
    page    = new OpenRGBEffectPage(nullptr, effect);
    page->SetHeaderVisible(false);
    page_area->setWidget(page);
    presets->setMenu(page->PresetMenu());

    auto saved = memory.settings.find(class_name.toStdString());
    if(saved != memory.settings.end())
    {
        try { page->ApplyJson(saved->second); }
        catch(const std::exception&) { memory.settings.erase(saved); }
    }
    memory.last_effect = class_name.toStdString();
    memory.Save();

    name->setText(QString::fromStdString(ui_name));
    summary->setText(EffectSummary(class_name));
    summary->setToolTip(QString::fromStdString(effect->EffectDetails.EffectDescription));
    bool favorite = memory.favorites.count(class_name.toStdString());
    star->setChecked(favorite);
    star->setText(QString::fromUtf8(favorite ? "\u2605" : "\u2606"));
    view->SetCaption(name->text());

    // Sent by the effect's thread, so it has to arrive through this window.
    connect(effect, &RGBEffect::TimeMeasured, this, [this](float time, int duration)
    {
        timing->setText(QString("Running for %1:%2:%3. Drawing one frame takes %4 ms.")
                        .arg(duration / 3600).arg(duration / 60 % 60, 2, 10, QChar('0')).arg(duration % 60, 2, 10, QChar('0')).arg(time, 0, 'f', 1));
    });

    std::vector<ControllerZone*> zones;
    for(SimDevice& device : devices)
    {
        device.controller->SetAllColors(0);
        zones.push_back(device.zone.get());
    }
    EffectManager::Get()->Assign(zones, effect);
    SetRunning(true);
}

void MainWindow::CloseEffect()
{
    if(!page) return;

    EffectManager::Get()->SetEffectUnActive(page->GetEffect());
    EffectManager::Get()->RemoveMapping(page->GetEffect());
    memory.settings[current.toStdString()] = page->ToJson();
    presets->setMenu(nullptr);
    delete page_area->takeWidget();
    page = nullptr;
}

void MainWindow::SetRunning(bool running)
{
    running ? page->StartEffect() : page->StopEffect();
    toggle->setText(running ? "Pause" : "Resume");
}
