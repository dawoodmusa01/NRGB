// N/RGB — minimal dashboard UI (Dawood ka approved layout, photo wala).
// Sidebar Home/Settings/About, top status bar, left Devices, right
// Lighting Control. Is se zyada koi element nahi. Naam har jagah N/RGB.
// Sachhai: RGB ON sirf asal CONTROL ACTIVE par, RAM/Keyboard/Mouse apni
// asal status par, headers utne hi jitne detect hon, model naam kabhi nahi.
// Qt6 build Dawood ke Windows PC par hota hai; core Qt ke baghair chalta hai.
#include "urgb/aura_driver.hpp"
#include "urgb/detection.hpp"
#include "urgb/device_database.hpp"
#include "urgb/logger.hpp"
#include "urgb/app_settings.hpp"
#include "urgb/selection.hpp"
#include "urgb/tray.hpp"
#include "urgb/ui_model.hpp"

#include <QAction>
#include <QApplication>
#include <QCloseEvent>
#include <QCoreApplication>
#include <QEvent>
#include <QMenu>
#include <QSystemTrayIcon>
#include <QCheckBox>
#include <QComboBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMainWindow>
#include <QMouseEvent>
#include <QPainter>
#include <QSignalBlocker>
#include <QPixmap>
#include <QPushButton>
#include <QScreen>
#include <QSlider>
#include <QStackedWidget>
#include <QVBoxLayout>
#include <QWidget>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <functional>
#include <memory>
#include <utility>
#include <vector>

using namespace urgb;

namespace {

const char* kStyle = R"(
* { font-family: "Segoe UI"; }
QMainWindow, QWidget#root { background: #090d1b; }
QWidget { color: #edf1ff; }
QLabel { color: #edf1ff; background: transparent; }
QLabel#muted { color: #8994b3; font-size: 12px; }
QLabel#title { font-size: 23px; font-weight: 750; letter-spacing: 0.4px; }
QLabel#cardTitle { font-size: 17px; font-weight: 700; color: #f5f6ff; }
QLabel#big { font-size: 25px; font-weight: 750; color: #ffffff; }
QLabel#rgbOn { color: #61e6a1; font-size: 11px; font-weight: 700; }
QLabel#rgbOff { color: #a0abc6; font-size: 11px; }
QFrame#card { background: #11182b; border: 1px solid #222d49; border-radius: 16px; }
QPushButton#nav { background: transparent; border: 1px solid transparent;
    border-radius: 10px; color: #9ba7c5; text-align: left;
    padding: 13px 15px; font-size: 14px; font-weight: 600; }
QPushButton#nav:hover { background: #151f36; color: #f5f6ff; }
QPushButton#nav:checked { background: #202345; border: 1px solid #34366d;
    color: #ffffff; font-weight: 700; }
QComboBox { background: #0d1426; color: #f1f3ff; border: 1px solid #2a3654;
    border-radius: 9px; padding: 9px 12px; min-height: 20px; font-size: 13px; }
QComboBox:hover { border-color: #7770e8; }
QComboBox::drop-down { border: 0; width: 24px; }
QComboBox QAbstractItemView { background: #111a2e; color: #edf1ff;
    selection-background-color: #38376e; border: 1px solid #303b5a; }
QSlider::groove:horizontal { height: 6px; border-radius: 3px; background: #293550; }
QSlider::sub-page:horizontal { height: 6px; border-radius: 3px;
    background: #8178ed; }
QSlider::handle:horizontal { width: 17px; height: 17px; margin: -6px 0;
    border-radius: 8px; background: #f3f2ff; border: 2px solid #8b83f2; }
QCheckBox { color: #b6c0d9; spacing: 8px; font-size: 12px; }
QCheckBox::indicator { width: 17px; height: 17px; border-radius: 5px;
    border: 1px solid #435171; background: #0d1426; }
QCheckBox::indicator:checked { background: #8178ed; border-color: #8178ed; }
QPushButton { background: #222b45; color: #f2f4ff; border: 1px solid #354361;
    border-radius: 8px; padding: 8px 12px; font-weight: 600; }
QPushButton:hover { background: #2d3858; border-color: #7770e8; }
QPushButton:pressed { background: #191f35; }
QPushButton:disabled { color: #64708c; background: #151d30; border-color: #27324a; }
QFrame#sidebar { background: #0c1222; border-right: 1px solid #1d2941; }
QFrame#deviceRow { background: #0d1528; border: 1px solid #1e2a43; border-radius: 11px; }
QLabel#sectionEyebrow { color: #8e98b7; font-size: 10px; font-weight: 700; }
QToolTip { background: #18233b; color: #f4f5ff; border: 1px solid #3a4667; padding: 6px; }
)";

class ToggleSwitch : public QCheckBox {
public:
    explicit ToggleSwitch(QWidget* parent = nullptr) : QCheckBox(parent) {
        setFixedSize(52, 28);
        setCursor(Qt::PointingHandCursor);
    }
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        QColor track = (isEnabled() && isChecked()) ? QColor("#6d4aff")
                                                    : QColor("#2a3157");
        p.setBrush(track);
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(rect().adjusted(1, 3, -1, -3), 11, 11);
        p.setBrush(QColor("#ffffff"));
        p.drawEllipse(isChecked() ? width() - 25 : 3, 4, 20, 20);
    }
};

class RainbowBar : public QWidget {
public:
    explicit RainbowBar(QWidget* parent = nullptr) : QWidget(parent) {
        setFixedHeight(34);
        setCursor(Qt::PointingHandCursor);
    }
    RgbColor color() const {
        QColor c = QColor::fromHsvF(hue_, 1.0, 1.0);
        return {(uint8_t)c.red(), (uint8_t)c.green(), (uint8_t)c.blue()};
    }
    std::function<void()> onChange;
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        QLinearGradient g(0, 0, width(), 0);
        for (int i = 0; i <= 6; ++i)
            g.setColorAt(i / 6.0, QColor::fromHsvF(i / 6.0, 1.0, 1.0));
        p.setBrush(g);
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(rect(), 10, 10);
        int x = (int)(hue_ * (width() - 30)) + 3;
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(Qt::white, 3));
        p.drawEllipse(x, 3, 28, 28);
    }
    void mousePressEvent(QMouseEvent* e) override { pick(e); }
    void mouseMoveEvent(QMouseEvent* e) override { if (e->buttons()) pick(e); }
private:
    void pick(QMouseEvent* e) {
        hue_ = std::clamp(e->position().x() / std::max(1, width()), 0.0, 1.0);
        update();
        if (onChange) onChange();
    }
    double hue_ = 0.75;
};

QPixmap triangleLogo() {
    QPixmap pm(44, 40);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    QLinearGradient g(0, 40, 44, 0);
    g.setColorAt(0, QColor("#22c3ee"));
    g.setColorAt(1, QColor("#8b5cff"));
    p.setPen(QPen(QBrush(g), 5));
    p.setBrush(Qt::NoBrush);
    QPolygonF tri;
    tri << QPointF(22, 4) << QPointF(40, 36) << QPointF(4, 36);
    p.drawPolygon(tri);
    return pm;
}

// Professional drawn icons (one consistent style, no emoji/glyphs).
// Home = filled house, Settings = proper gear, About = info circle;
// devices = chip / header pins / keyboard / mouse, pehchanne walay.
QPixmap navIcon(int kind, const QColor& color) {
    QPixmap pm(28, 28);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    if (kind == 0) {  // Home
        QPolygonF house;
        house << QPointF(14, 3) << QPointF(25, 13) << QPointF(22, 13)
              << QPointF(22, 24) << QPointF(6, 24) << QPointF(6, 13)
              << QPointF(3, 13);
        p.setPen(Qt::NoPen); p.setBrush(color); p.drawPolygon(house);
        p.setBrush(QColor("#1a1440"));
        p.drawRoundedRect(QRectF(11, 16, 6, 8), 2.5, 2.5);
    } else if (kind == 1) {  // Settings gear
        QPolygonF gear;
        for (int i = 0; i < 32; ++i) {
            double ang = 3.14159265 * i / 16 - 3.14159265 / 2;
            double r = (i % 4 == 0 || i % 4 == 1) ? 12.2 : 9.2;
            gear << QPointF(14 + r * std::cos(ang), 14 + r * std::sin(ang));
        }
        p.setPen(Qt::NoPen); p.setBrush(color); p.drawPolygon(gear);
        p.setBrush(QColor("#1a1440")); p.drawEllipse(QPointF(14, 14), 5.4, 5.4);
        p.setBrush(color); p.drawEllipse(QPointF(14, 14), 2.6, 2.6);
    } else {  // About
        p.setPen(QPen(color, 2.6)); p.setBrush(Qt::NoBrush);
        p.drawEllipse(QPointF(14, 14), 10.5, 10.5);
        p.setPen(Qt::NoPen); p.setBrush(color);
        p.drawEllipse(QPointF(14, 9), 1.8, 1.8);
        p.drawRoundedRect(QRectF(12.4, 13, 3.2, 7), 1.6, 1.6);
    }
    return pm;
}

QPixmap deviceIcon(const std::string& category, const QColor& color) {
    QPixmap pm(40, 40);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    QPen pen(color, 2.6); pen.setCapStyle(Qt::RoundCap);
    p.setPen(pen); p.setBrush(Qt::NoBrush);
    if (category == "motherboard") {  // chip with pins
        for (int i = -2; i <= 2; ++i) {
            double o = 20 + i * 5.2;
            p.drawLine(QPointF(o, 4), QPointF(o, 10));
            p.drawLine(QPointF(o, 30), QPointF(o, 36));
            p.drawLine(QPointF(4, o), QPointF(10, o));
            p.drawLine(QPointF(30, o), QPointF(36, o));
        }
        p.drawRoundedRect(QRectF(10, 10, 20, 20), 3, 3);
        p.setBrush(color); p.setPen(Qt::NoPen);
        p.drawRoundedRect(QRectF(15.5, 15.5, 9, 9), 2, 2);
    } else if (category == "argb-header") {  // connector + 3 pins
        for (int i = -1; i <= 1; ++i) {
            double x = 20 + i * 8;
            p.drawLine(QPointF(x, 5), QPointF(x, 17));
            p.setBrush(color); p.setPen(Qt::NoPen);
            p.drawEllipse(QPointF(x, 24), 2.4, 2.4);
            p.setPen(pen); p.setBrush(Qt::NoBrush);
        }
        p.drawRoundedRect(QRectF(7, 17, 26, 13), 3, 3);
    } else if (category == "keyboard") {
        p.drawRoundedRect(QRectF(3, 10, 34, 20), 4, 4);
        p.setBrush(color); p.setPen(Qt::NoPen);
        for (double yy : {15.5, 20.5})
            for (int i = 0; i < 5; ++i)
                p.drawRoundedRect(QRectF(7 + i * 6 - 2, yy - 1.7, 4, 3.4), 1, 1);
        p.drawRoundedRect(QRectF(12, 24.5, 16, 3), 1.5, 1.5);
    } else if (category == "mouse") {
        p.drawRoundedRect(QRectF(11, 4, 18, 32), 9, 9);
        p.drawLine(QPointF(20, 4), QPointF(20, 14));
        p.setBrush(color); p.setPen(Qt::NoPen);
        p.drawRoundedRect(QRectF(18, 8, 4, 6), 2, 2);
    } else {  // generic device: rounded square + dot
        p.drawRoundedRect(QRectF(8, 8, 24, 24), 6, 6);
        p.setBrush(color); p.setPen(Qt::NoPen);
        p.drawEllipse(QPointF(20, 20), 4, 4);
    }
    return pm;
}

// Minimize/close par tray ka faisla core (tray.hpp) se aata hai.
class MainWindow : public QMainWindow {
public:
    AppSettings settings;
    bool trayAvailable = false;
    bool quitting = false;
protected:
    void changeEvent(QEvent* e) override {
        QMainWindow::changeEvent(e);
        if (e->type() == QEvent::WindowStateChange && isMinimized() &&
            onMinimize(settings, trayAvailable) ==
                TrayWindowAction::HideToTray) {
            // Taskbar se gayab, tray mein halki chalti rahe.
            QMetaObject::invokeMethod(this, [this] { hide(); },
                                      Qt::QueuedConnection);
        }
    }
    void closeEvent(QCloseEvent* e) override {
        if (!quitting &&
            onClose(settings, trayAvailable) == TrayWindowAction::HideToTray) {
            e->ignore();
            hide();
            return;
        }
        QMainWindow::closeEvent(e);
    }
};

QIcon trayIconFor(TrayState state) {
    QPixmap pm(64, 64);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(QColor("#8b5cff"), 7));
    p.setBrush(Qt::NoBrush);
    QPolygonF tri;
    tri << QPointF(32, 6) << QPointF(58, 52) << QPointF(6, 52);
    p.drawPolygon(tri);
    // Halat wala rang ka nuqta: hara chal raha, narangi safe mode, surkh band.
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(trayStateColorHex(state)));
    p.drawEllipse(QPointF(50, 50), 11, 11);
    return QIcon(pm);
}

struct App {
    Logger logger;
    DeviceDatabase database;
    std::shared_ptr<IHidTransport> transport = createPlatformHidTransport();
    std::shared_ptr<AuraDriver> aura = std::make_shared<AuraDriver>(transport);
    OwnershipManager ownership;
    DriverManager drivers{ownership, logger};
    SelectionManager selection{ownership, drivers, logger};
    EffectSettings settings;
    bool headersDetected = false;

    App() {
        drivers.addDriver(aura);
        settings.effect = "rainbow";
        std::string error;
        for (const char* path : {"data/device-database.json",
                                 "../data/device-database.json",
                                 "device-database.json"}) {
            if (database.load(std::filesystem::path(path), error)) break;
        }
        DetectionEngine detection(database, transport);
        selection.refresh(detection.scan());
        AuraProbeResult probe;
        if (aura->probeHardware(probe, error)) headersDetected = probe.discovered;
    }
};

} // namespace

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    app.setStyleSheet(kStyle);
    App core;

    // Settings: startup/tray OPTIONAL hai, sab default OFF (Dawood ka
    // order). Install honay se kuch khud on nahi hota; jo user
    // Settings mein tick kare sirf wahi hota hai.
    AppSettingsManager settingsManager(
        std::filesystem::path(QCoreApplication::applicationDirPath().toStdString()) /
        "nrgb-settings.json");
    AppSettings appSettings;
    bool settingsUsedDefaults = false;
    {
        std::string err;
        bool recovered = false;
        settingsManager.load(appSettings, err, recovered,
                             settingsUsedDefaults);
    }
    bool minimizedFlag = app.arguments().contains("--minimized");
    // Registry sirf tab chhedo jab user pehle Settings mein apni
    // pasand save kar chuka ho. Pehli dafa (defaults) installer ke
    // checkbox wali pasand barqarar rehti hai — default OFF honay ki
    // wajah se installer ki tick ki hui entry khud nahi hate gi, aur
    // tick na ho to entry khud lage gi bhi nahi. Settings toggle
    // badalne par registry foran lagti/hat ti hai (neeche handler).
    if (!settingsUsedDefaults) {
        std::string err;
        applyStartWithWindowsPlan(
            planStartWithWindows(
                appSettings,
                QCoreApplication::applicationFilePath().toStdString()),
            err);
    }

    MainWindow window;
    window.settings = appSettings;
    window.setWindowTitle("N/RGB");
    // Open large like a full app: most of the available screen at
    // the design ratio, centred. Layouts reflow on resize, so the
    // UI auto-scales up and down with the window; Qt handles DPI.
    window.setMinimumSize(880, 564);
    if (QScreen* screen = QGuiApplication::primaryScreen()) {
        QRect avail = screen->availableGeometry();
        double scale = std::min(avail.width() * 0.94 / 1280.0,
                                avail.height() * 0.92 / 820.0);
        int winW = std::max(880, (int)std::lround(1280 * scale));
        int winH = std::max(564, (int)std::lround(820 * scale));
        window.resize(winW, winH);
        window.move(avail.x() + (avail.width() - winW) / 2,
                    avail.y() + (avail.height() - winH) / 2);
    } else {
        window.resize(1490, 955);
    }

    auto* root = new QWidget;
    root->setObjectName("root");
    auto* rootLayout = new QHBoxLayout(root);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    auto* sidebar = new QWidget;
    sidebar->setObjectName("sidebar");
    sidebar->setFixedWidth(204);
    auto* sideLayout = new QVBoxLayout(sidebar);
    auto* logoRow = new QHBoxLayout;
    auto* logo = new QLabel;
    logo->setPixmap(triangleLogo());
    auto* name = new QLabel("N<font color=\"#8b5cff\">/RGB</font>");
    name->setObjectName("title");
    logoRow->addWidget(logo);
    logoRow->addWidget(name);
    logoRow->addStretch();
    sideLayout->addLayout(logoRow);
    sideLayout->addSpacing(24);

    auto* pages = new QStackedWidget;
    std::vector<QPushButton*> navButtons;
    const char* navNames[] = {"Home", "Settings", "About"};
    for (int i = 0; i < 3; ++i) {
        auto* btn = new QPushButton(QString::fromUtf8(navNames[i]));
        btn->setIcon(QIcon(navIcon(i, QColor("#c9cdea"))));
        btn->setIconSize(QSize(24, 24));
        btn->setObjectName("nav");
        btn->setCheckable(true);
        btn->setChecked(i == 0);
        QObject::connect(btn, &QPushButton::clicked, [&pages, &navButtons, i] {
            pages->setCurrentIndex(i);
            for (int j = 0; j < 3; ++j) navButtons[j]->setChecked(j == i);
        });
        navButtons.push_back(btn);
        sideLayout->addWidget(btn);
    }
    sideLayout->addStretch();
    auto* sideStatus = new QLabel(
        "<font color=\"#70e3a5\">●</font> Running<br>"
        "<font color=\"#8994b3\">Offline · No account<br>Version 0.9.0</font>");
    sideStatus->setContentsMargins(16, 12, 16, 16);
    sideLayout->addWidget(sideStatus);
    rootLayout->addWidget(sidebar);

    auto* home = new QWidget;
    auto* homeLayout = new QVBoxLayout(home);
    homeLayout->setContentsMargins(26, 22, 26, 24);
    homeLayout->setSpacing(18);
    auto* runningRow = new QHBoxLayout;
    auto* pageHeading = new QVBoxLayout;
    auto* pageTitle = new QLabel("Control Center");
    pageTitle->setStyleSheet("font-size:24px;font-weight:750;color:#f4f5ff;");
    auto* pageSubtitle = new QLabel("Manage your connected lighting devices");
    pageSubtitle->setObjectName("muted");
    pageHeading->addWidget(pageTitle);
    pageHeading->addWidget(pageSubtitle);
    runningRow->addLayout(pageHeading);
    runningRow->addStretch();
    auto* running = new QLabel("  ●  Running  ");
    running->setStyleSheet("color:#70e3a5;background:#142b29;border:1px solid #245044;"
                           "border-radius:10px;padding:7px 10px;font-size:12px;font-weight:700;");
    runningRow->addWidget(running, 0, Qt::AlignTop);
    homeLayout->addLayout(runningRow);

    auto dash = buildNrgbDashboard(core.selection, core.aura->channels(),
                                   core.headersDetected,
                                   core.aura->selectedChannels(),
                                   "Default", core.settings);

    auto* topCard = new QFrame;
    topCard->setObjectName("card");
    auto* topLayout = new QHBoxLayout(topCard);
    topLayout->setContentsMargins(20, 17, 20, 17);
    topLayout->setSpacing(16);
    auto* tick = new QLabel("✓");
    tick->setFixedSize(52, 52);
    tick->setAlignment(Qt::AlignCenter);
    tick->setFixedSize(44, 44);
    tick->setStyleSheet("background:#183d36;color:#72e3a6;font-size:23px;font-weight:700;border-radius:14px;");
    topLayout->addWidget(tick);
    auto* statusCol = new QVBoxLayout;
    auto* statusTitle = new QLabel(QString::fromStdString(dash.systemStatus));
    statusTitle->setObjectName("cardTitle");
    auto* statusSub = new QLabel(QString::fromStdString(dash.systemStatusSub));
    statusSub->setObjectName("muted");
    statusCol->addWidget(statusTitle);
    statusCol->addWidget(statusSub);
    topLayout->addLayout(statusCol);
    topLayout->addStretch();
    auto* selCol = new QVBoxLayout;
    auto* selLabel = new QLabel("Selected devices");
    selLabel->setObjectName("muted");
    auto* selCount = new QLabel(QString("%1 / %2").arg(dash.selectedCount)
                                                  .arg(dash.totalCount));
    selCount->setObjectName("big");
    selCol->addWidget(selLabel);
    selCol->addWidget(selCount);
    topLayout->addLayout(selCol);
    topLayout->addSpacing(22);
    auto* profCol = new QVBoxLayout;
    auto* profLabel = new QLabel("Profile");
    profLabel->setObjectName("muted");
    auto* profile = new QComboBox;
    profile->addItem(QString::fromStdString(dash.activeProfile));
    profCol->addWidget(profLabel);
    profCol->addWidget(profile);
    topLayout->addLayout(profCol);
    homeLayout->addWidget(topCard);

    auto* midRow = new QHBoxLayout;
    midRow->setSpacing(16);
    auto* devicesCard = new QFrame;
    devicesCard->setObjectName("card");
    auto* devicesLayout = new QVBoxLayout(devicesCard);
    devicesLayout->setContentsMargins(20, 18, 20, 18);
    devicesLayout->setSpacing(12);
    auto* devicesHead = new QHBoxLayout;
    auto* devicesTitle = new QLabel("Devices");
    devicesTitle->setObjectName("cardTitle");
    devicesHead->addWidget(devicesTitle);
    devicesHead->addStretch();
    auto* selectAll = new QCheckBox("Select all");
    devicesHead->addWidget(selectAll);
    devicesLayout->addLayout(devicesHead);
    auto* rowsHost = new QWidget;
    auto* rowsLayout = new QVBoxLayout(rowsHost);
    rowsLayout->setContentsMargins(0, 4, 0, 4);
    rowsLayout->setSpacing(13);
    devicesLayout->addWidget(rowsHost);
    devicesLayout->addStretch();

    auto* lightCard = new QFrame;
    lightCard->setObjectName("card");
    auto* lightLayout = new QVBoxLayout(lightCard);
    lightLayout->setContentsMargins(22, 20, 22, 20);
    lightLayout->setSpacing(11);
    auto* lightTitle = new QLabel("Lighting control");
    lightTitle->setObjectName("cardTitle");
    lightLayout->addWidget(lightTitle);
    auto* lightHint = new QLabel("Changes apply only to selected devices");
    lightHint->setObjectName("muted");
    lightLayout->addWidget(lightHint);
    auto* effectBox = new QComboBox;
    for (const auto& e : dash.effects) {
        QString label = QString::fromStdString(e);
        if (!label.isEmpty()) label[0] = label[0].toUpper();
        effectBox->addItem(label, QString::fromStdString(e));
    }
    lightLayout->addWidget(effectBox);
    lightLayout->addSpacing(10);
    auto* rainbow = new RainbowBar;
    lightLayout->addWidget(rainbow);
    lightLayout->addSpacing(18);
    auto sliderRow = [&](const QString& text, int value, QLabel*& valueLabel) {
        auto* head = new QHBoxLayout;
        head->addWidget(new QLabel(text));
        head->addStretch();
        valueLabel = new QLabel(QString("%1%").arg(value));
        head->addWidget(valueLabel);
        lightLayout->addLayout(head);
        auto* slider = new QSlider(Qt::Horizontal);
        slider->setRange(0, 100);
        slider->setValue(value);
        lightLayout->addWidget(slider);
        lightLayout->addSpacing(14);
        return slider;
    };
    QLabel* brightnessValue = nullptr;
    QLabel* speedValue = nullptr;
    QSlider* brightness = sliderRow("Brightness", dash.brightness, brightnessValue);
    QSlider* speed = sliderRow("Speed", dash.speed, speedValue);
    lightLayout->addStretch();

    midRow->addWidget(devicesCard, 6);
    midRow->addWidget(lightCard, 5);
    homeLayout->addLayout(midRow, 1);
    pages->addWidget(home);

    auto* settingsPage = new QWidget;
    auto* settingsLayout = new QVBoxLayout(settingsPage);
    settingsLayout->setContentsMargins(30, 26, 30, 26);
    settingsLayout->setSpacing(14);
    auto* settingsTitle = new QLabel("Settings");
    settingsTitle->setObjectName("cardTitle");
    settingsLayout->addWidget(settingsTitle);
    settingsLayout->addSpacing(10);
    std::vector<std::pair<QCheckBox*, std::function<bool*(AppSettings&)>>>
        settingToggles;
    auto addSettingToggle = [&](const QString& label, const QString& note,
                                bool value,
                                std::function<bool*(AppSettings&)> field) {
        auto* row = new QHBoxLayout;
        auto* col = new QVBoxLayout;
        col->addWidget(new QLabel(label));
        auto* noteLabel = new QLabel(note);
        noteLabel->setObjectName("muted");
        col->addWidget(noteLabel);
        row->addLayout(col);
        row->addStretch();
        auto* toggle = new ToggleSwitch;
        toggle->setChecked(value);
        row->addWidget(toggle);
        settingsLayout->addLayout(row);
        settingsLayout->addSpacing(12);
        settingToggles.push_back({toggle, field});
        return toggle;
    };
    addSettingToggle("Start with Windows",
                     "Open N/RGB automatically when Windows starts",
                     appSettings.startWithWindows,
                     [](AppSettings& s) { return &s.startWithWindows; });
    addSettingToggle("Start minimized",
                     "Open minimized in the system tray on startup",
                     appSettings.startMinimized,
                     [](AppSettings& s) { return &s.startMinimized; });
    addSettingToggle("Minimize to tray",
                     "Minimizing hides the window in the system tray",
                     appSettings.minimizeToTray,
                     [](AppSettings& s) { return &s.minimizeToTray; });
    addSettingToggle("Background mode",
                     "Closing the window keeps N/RGB in the tray. Exit from the tray menu.",
                     appSettings.backgroundMode,
                     [](AppSettings& s) { return &s.backgroundMode; });
    settingsLayout->addStretch();
    pages->addWidget(settingsPage);
    auto* aboutPage = new QLabel(
        "N/RGB\nVersion 0.9.0\n\n"
        "Lightweight RGB control for Windows. "
        "Fully offline — no account, no telemetry, no advertisements.\n\n"
        "Copyright (C) 2026 Dawood Musa\n\n"
        "Licensed under the GNU General Public License v3.0 (GPL-3.0).\n"
        "You may use, copy and modify this software, but you must keep\n"
        "the copyright notice, credit Dawood Musa, and share any\n"
        "modified version under this same GPL-3.0 license with its\n"
        "source code available. See the LICENSE file for full terms.\n\n"
        "This program comes with ABSOLUTELY NO WARRANTY.");
    aboutPage->setWordWrap(true);
    aboutPage->setAlignment(Qt::AlignCenter);
    pages->addWidget(aboutPage);
    rootLayout->addWidget(pages, 1);

    bool effectsEnabled = true;
    std::function<void()> refreshRows;
    std::function<void()> applyToSelected = [&] {
        core.settings.effect = effectBox->currentData().toString().toStdString();
        core.settings.color = rainbow->color();
        core.settings.brightness = brightness->value();
        core.settings.speed = speed->value();
        brightnessValue->setText(QString("%1%").arg(brightness->value()));
        speedValue->setText(QString("%1%").arg(speed->value()));
        if (!effectsEnabled) { refreshRows(); return; }  // tray se effects band
        for (const auto& id : core.selection.globalSyncDevices()) {
            std::string error;
            core.selection.applyEffect(id, core.settings, error);
        }
        refreshRows();
    };
    refreshRows = [&] {
        while (auto* item = rowsLayout->takeAt(0)) {
            if (item->widget()) item->widget()->deleteLater();
            delete item;
        }
        auto d = buildNrgbDashboard(core.selection, core.aura->channels(),
                                    core.headersDetected,
                                    core.aura->selectedChannels(),
                                    "Default", core.settings);
        statusTitle->setText(QString::fromStdString(d.systemStatus));
        statusSub->setText(QString::fromStdString(d.systemStatusSub));
        selCount->setText(QString("%1 / %2").arg(d.selectedCount).arg(d.totalCount));
        if (d.devices.empty()) {
            auto* empty = new QLabel("No devices detected");
            empty->setObjectName("muted");
            rowsLayout->addWidget(empty);
        }
        for (const auto& row : d.devices) {
            auto* line = new QHBoxLayout;
            auto* icon = new QLabel;
            icon->setPixmap(deviceIcon(row.category,
                                       QColor(row.toggleEnabled ? "#b18cff"
                                                                : "#747ea8")));
            icon->setFixedSize(48, 48);
            icon->setAlignment(Qt::AlignCenter);
            icon->setStyleSheet("background:#181f42;border-radius:12px;");
            line->addWidget(icon);
            auto* textCol = new QVBoxLayout;
            textCol->addWidget(new QLabel(QString::fromStdString(row.displayName)));
            std::string statusLine = row.safeMode
                ? row.safeModeTitle
                : row.subtitle + (row.note.empty() ? "" : " · " + row.note);
            if (row.rgbOn) statusLine += " · RGB ON";
            else if (row.statusText == "UNSUPPORTED")
                statusLine += " · Unsupported";
            else if (row.statusText == "DETECTED ONLY")
                statusLine += " · Detected only";
            auto* sub = new QLabel(QString::fromStdString(statusLine));
            sub->setObjectName("muted");
            sub->setWordWrap(true);
            textCol->addWidget(sub);
            if (row.safeMode) {
                auto* detail = new QLabel(QString::fromStdString(
                    row.safeModeControl + "\n" + row.safeModeHardware + "\n" +
                    row.safeModeRestoration));
                detail->setObjectName("muted");
                textCol->addWidget(detail);
                auto* check = new QPushButton(QString::fromStdString(row.safeModeAction));
                std::string key = row.key;
                bool errorReset = row.safeModeAction.rfind("Reset", 0) == 0;
                QObject::connect(check, &QPushButton::clicked,
                                 [&core, key, errorReset, &refreshRows] {
                                     if (errorReset) {
                                         // Galti wala band: ye click hi
                                         // user ka pakka reset hai. Vendor
                                         // conflict record ho to band
                                         // barqarar rahega.
                                         core.selection.resetSafety(
                                             key, true,
                                             OwnershipEvidence::UnknownOwnership);
                                     } else {
                                         // Asal ownership check backend se
                                         // aayega; verified free ka jhoota
                                         // dawa nahi, safe mode barqarar.
                                         core.selection.checkAgain(
                                             key, OwnershipEvidence::UnknownOwnership);
                                     }
                                     refreshRows();
                                 });
                textCol->addWidget(check);
            }
            line->addLayout(textCol);
            line->addStretch();
            auto* toggle = new ToggleSwitch;
            toggle->setChecked(row.toggleOn);
            toggle->setEnabled(row.toggleEnabled);
            std::string key = row.key;
            std::string category = row.category;
            QObject::connect(toggle, &QCheckBox::toggled,
                             [&core, key, category, &applyToSelected](bool on) {
                                 std::string msg;
                                 if (category == "argb-header") {
                                     auto channels = core.aura->selectedChannels();
                                     if (on) channels.insert(key);
                                     else channels.erase(key);
                                     core.aura->setSelectedChannels(channels);
                                 } else if (on) {
                                     core.selection.select(key, msg);
                                 } else {
                                     core.selection.deselect(key, msg);
                                 }
                                 applyToSelected();
                             });
            line->addWidget(toggle, 0, Qt::AlignVCenter);
            rowsLayout->addLayout(line);
        }
        if (!d.headersStateText.empty()) {
            auto* note = new QLabel(QString::fromStdString(d.headersStateText));
            note->setObjectName("muted");
            note->setWordWrap(true);
            rowsLayout->addWidget(note);
        }
    };
    QObject::connect(selectAll, &QCheckBox::toggled,
                     [&core, &applyToSelected](bool on) {
                         if (on) core.selection.selectAll();
                         else core.selection.deselectAll();
                         applyToSelected();
                     });
    QObject::connect(effectBox, &QComboBox::currentIndexChanged,
                     [&applyToSelected](int) { applyToSelected(); });
    QObject::connect(brightness, &QSlider::valueChanged,
                     [&applyToSelected](int) { applyToSelected(); });
    QObject::connect(speed, &QSlider::valueChanged,
                     [&applyToSelected](int) { applyToSelected(); });
    rainbow->onChange = applyToSelected;
    refreshRows();

    // --- System tray ---------------------------------------------------
    QSystemTrayIcon tray(trayIconFor(TrayState::Running), &window);
    window.trayAvailable = QSystemTrayIcon::isSystemTrayAvailable();
    auto* trayMenu = new QMenu(&window);
    QAction* openAction = trayMenu->addAction("Open N/RGB");
    QAction* effectsAction = trayMenu->addAction("Effects");
    effectsAction->setCheckable(true);
    effectsAction->setChecked(true);
    trayMenu->addSeparator();
    QAction* exitAction = trayMenu->addAction("Exit");
    tray.setContextMenu(trayMenu);
    tray.setToolTip(QString::fromStdString(
        trayTooltip(TrayState::Running, effectsEnabled)));
    auto showWindow = [&window] {
        window.showNormal();
        window.raise();
        window.activateWindow();
    };
    QObject::connect(openAction, &QAction::triggered, showWindow);
    QObject::connect(&tray, &QSystemTrayIcon::activated,
                     [&](QSystemTrayIcon::ActivationReason reason) {
                         if (reason == QSystemTrayIcon::DoubleClick ||
                             reason == QSystemTrayIcon::Trigger)
                             showWindow();
                     });
    QObject::connect(effectsAction, &QAction::toggled, [&](bool on) {
        effectsEnabled = on;
        tray.setToolTip(QString::fromStdString(
            trayTooltip(TrayState::Running, effectsEnabled)));
        if (on) applyToSelected();
    });
    QObject::connect(exitAction, &QAction::triggered, [&] {
        window.quitting = true;
        tray.setIcon(trayIconFor(TrayState::Stopped));
        tray.hide();
        window.close();
        app.quit();
    });
    if (window.trayAvailable) {
        // Tray mein baithe app band na ho jaye jab window chhupa ho.
        app.setQuitOnLastWindowClosed(false);
        tray.show();
    }

    // Settings toggles: save + registry plan + window behaviour update.
    for (auto& [toggle, field] : settingToggles) {
        QObject::connect(toggle, &QCheckBox::toggled,
                         [&, field](bool on) {
                             *field(appSettings) = on;
                             normalizeAppSettings(appSettings);
                             // Normalize kisi toggle ko band kar de (masalan
                             // Background Mode baghair Minimize to Tray ke)
                             // to screen par tick bhi waisa hi dikhe —
                             // zabardasti ON kabhi nahi hota.
                             for (auto& [t2, f2] : settingToggles) {
                                 QSignalBlocker block(t2);
                                 t2->setChecked(*f2(appSettings));
                             }
                             window.settings = appSettings;
                             std::string err;
                             settingsManager.save(appSettings, err);
                             applyStartWithWindowsPlan(
                                 planStartWithWindows(
                                     appSettings,
                                     QCoreApplication::applicationFilePath()
                                         .toStdString()),
                                 err);
                         });
    }

    window.setCentralWidget(root);
    // Startup: minimized flag/settings ho to seedha tray, warna normal.
    switch (onStartup(appSettings, minimizedFlag, window.trayAvailable)) {
        case TrayWindowAction::HideToTray:
            window.hide();
            break;
        case TrayWindowAction::MinimizeNormal:
            window.showMinimized();
            break;
        default:
            window.show();
            break;
    }
    int rc = app.exec();
    core.drivers.shutdown();
    return rc;
}
