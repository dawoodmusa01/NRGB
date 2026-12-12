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
#include "urgb/profiles.hpp"
#include "urgb/app_settings.hpp"
#include "urgb/backend_registry.hpp"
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
#include <QLineEdit>
#include <QMainWindow>
#include <QFileDialog>
#include <QInputDialog>
#include <QListWidget>
#include <QMessageBox>
#include <QMouseEvent>
#include <QRegularExpression>
#include <QResizeEvent>
#include <QScrollArea>
#include <QShortcut>
#include <QSpinBox>
#include <QTimer>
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
#include <cctype>
#include <ctime>
#include <map>
#include <fstream>
#include <functional>
#include <set>
#include <memory>
#include <utility>
#include <vector>

using namespace urgb;

namespace {

const char* kStyle = R"(
* { font-family: "Segoe UI"; }
QMainWindow, QWidget#root { background: #0a0f1f; }
QWidget { color: #e7e9f4; }
QLabel { color: #e7e9f4; background: transparent; }
QLabel#muted { color: #8890b0; font-size: 12px; }
QLabel#title { font-size: 23px; font-weight: 750; letter-spacing: 0.4px; }
QLabel#cardTitle { font-size: 17px; font-weight: 700; color: #f5f6ff; }
QLabel#big { font-size: 25px; font-weight: 750; color: #ffffff; }
QLabel#rgbOn { color: #34d399; font-size: 11px; font-weight: 700; }
QLabel#rgbOff { color: #a0abc6; font-size: 11px; }
QFrame#card { background: #111834; border: 1px solid #1d2547; border-radius: 14px; }
QPushButton#nav { background: transparent; border: 1px solid transparent;
    border-radius: 10px; color: #9ba7c5; text-align: left;
    padding: 13px 15px; font-size: 14px; font-weight: 600; }
QPushButton#nav:hover { background: #151f36; color: #f5f6ff; }
QPushButton#nav:checked { background: #201b3f; border: 1px solid #201b3f;
    color: #ffffff; font-weight: 700; }
QComboBox { background: #0a0f1f; color: #f1f3ff; border: 1px solid #2a3654;
    border-radius: 9px; padding: 9px 12px; min-height: 20px; font-size: 13px; }
QComboBox:hover { border-color: #7770e8; }
QComboBox::drop-down { border: 0; width: 24px; }
QComboBox QAbstractItemView { background: #111a2e; color: #e7e9f4;
    selection-background-color: #38376e; border: 1px solid #303b5a; }
QSlider::groove:horizontal { height: 6px; border-radius: 3px; background: #1d2547; }
QSlider::sub-page:horizontal { height: 6px; border-radius: 3px;
    background: #8b5cf6; }
QSlider::handle:horizontal { width: 17px; height: 17px; margin: -6px 0;
    border-radius: 8px; background: #f3f2ff; border: 2px solid #8b5cf6; }
QCheckBox { color: #b6c0d9; spacing: 8px; font-size: 12px; }
QCheckBox::indicator { width: 17px; height: 17px; border-radius: 5px;
    border: 1px solid #435171; background: #0a0f1f; }
QCheckBox::indicator:checked { background: #8b5cf6; border-color: #8b5cf6; }
QCheckBox::indicator:indeterminate { background: #4a4480; border-color: #8b5cf6; }
QSpinBox { background: #0a0f1f; color: #f1f3ff; border: 1px solid #2a3654;
    border-radius: 8px; padding: 4px 6px; font-size: 12px; }
QListWidget { background: #111834; color: #c9cdea; border: 1px solid #1d2547;
    border-radius: 11px; font-size: 12px; }
QScrollArea { background: transparent; border: 0; }
QScrollBar:vertical { background: transparent; width: 8px; }
QScrollBar::handle:vertical { background: #354361; border-radius: 4px; }
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }
QPushButton { background: #222b45; color: #f2f4ff; border: 1px solid #354361;
    border-radius: 8px; padding: 8px 12px; font-weight: 600; }
QPushButton:hover { background: #2d3858; border-color: #7770e8; }
QPushButton:pressed { background: #191f35; }
QPushButton:disabled { color: #64708c; background: #151d30; border-color: #27324a; }
QWidget#sidebar { background: #0a0f1f; border-right: 1px solid #1d2547; }
QFrame#deviceRow { background: #111834; border: 1px solid #1d2547; border-radius: 11px; }
QFrame#deviceRowGray { background: #0d1226; border: 1px solid #1d2547; border-radius: 11px; color: #6e748c; }
QFrame#deviceRowGray QLabel { color: #6e748c; }
QLabel#sectionEyebrow { color: #8e98b7; font-size: 10px; font-weight: 700; }
QToolTip { background: #18233b; color: #f4f5ff; border: 1px solid #3a4667; padding: 6px; }
QLineEdit { background: #0a0f1f; color: #f1f3ff; border: 1px solid #2a3654;
    border-radius: 8px; padding: 5px 8px; font-size: 12px; }
QLineEdit:focus { border-color: #b18cff; }
QPushButton:focus, QComboBox:focus, QCheckBox:focus { border-color: #b18cff; }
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
        QColor track = !isEnabled() ? QColor("#232b45")
                       : isChecked() ? QColor("#8b5cf6")
                                     : QColor("#2a3157");
        p.setBrush(track);
        p.setPen(hasFocus() ? QPen(QColor("#b18cff"), 2) : Qt::NoPen);
        p.drawRoundedRect(rect().adjusted(1, 3, -1, -3), 11, 11);
        p.setPen(Qt::NoPen);
        p.setBrush(isEnabled() ? QColor("#ffffff") : QColor("#8890b0"));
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
    void setHue(double h) { hue_ = std::clamp(h, 0.0, 1.0); update(); }
    double hue() const { return hue_; }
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
        int x = (int)(hue_ * std::max(0, width() - 28));
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(Qt::white, 3));
        p.drawEllipse(x, 3, 28, 28);
    }
    void mousePressEvent(QMouseEvent* e) override { pick(e); }
    void mouseMoveEvent(QMouseEvent* e) override { if (e->buttons()) pick(e); }
private:
    void pick(QMouseEvent* e) {
        // Inverse of the knob drawing: knob centre follows cursor.
        hue_ = std::clamp((e->position().x() - 14) /
                              std::max(1, width() - 28),
                          0.0, 1.0);
        update();
        if (onChange) onChange();
    }
    double hue_ = 0.75;
};

void drawNLogo(QPainter& p, const QRectF& r) {
    QLinearGradient g(r.left(), r.bottom(), r.right(), r.top());
    g.setColorAt(0, QColor("#22c3ee"));
    g.setColorAt(1, QColor("#8b5cff"));
    QPen pen(QBrush(g), std::max(3.0, r.width() * 0.14));
    pen.setCapStyle(Qt::RoundCap);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    double inset = pen.widthF() / 2 + 1;
    QPointF tl(r.left() + inset, r.top() + inset);
    QPointF bl(r.left() + inset, r.bottom() - inset);
    QPointF tr(r.right() - inset, r.top() + inset);
    QPointF br(r.right() - inset, r.bottom() - inset);
    p.drawLine(bl, tl);
    p.drawLine(tl, br);
    p.drawLine(br, tr);
}
QPixmap nLogo() {
    QPixmap pm(44, 44);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    drawNLogo(p, QRectF(2, 2, 40, 40));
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
    QWidget* sidebarWidget = nullptr;
protected:
    void resizeEvent(QResizeEvent* e) override {
        QMainWindow::resizeEvent(e);
        // Responsive auto-scaling both ways: the whole stylesheet
        // (fonts, padding, radii) scales with the window around
        // the 1280x820 design size, clamped so text stays readable.
        double scale = std::clamp(
            std::min(width() / 1280.0, height() / 820.0), 0.82, 1.28);
        if (std::fabs(scale - lastScale_) < 0.02) return;
        lastScale_ = scale;
        QString style = QString::fromUtf8(kStyle);
        static const QRegularExpression pxRe("(\\d+)px");
        QString scaled;
        qsizetype pos = 0;
        auto it = pxRe.globalMatch(style);
        while (it.hasNext()) {
            auto m = it.next();
            scaled += style.mid(pos, m.capturedStart() - pos);
            scaled += QString::number(
                          std::max(1, (int)std::lround(
                                          m.captured(1).toInt() * scale))) +
                      "px";
            pos = m.capturedEnd();
        }
        scaled += style.mid(pos);
        setStyleSheet(scaled);
        if (sidebarWidget)
            sidebarWidget->setFixedWidth((int)std::lround(204 * scale));
    }
    double lastScale_ = 1.0;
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
    drawNLogo(p, QRectF(8, 6, 48, 48));
    // Halat wala rang ka nuqta: hara chal raha, narangi safe mode, surkh band.
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(trayStateColorHex(state)));
    p.drawEllipse(QPointF(50, 50), 11, 11);
    return QIcon(pm);
}

std::string effectLabel(const std::string& name) {
    if (name == "off") return "Off (lights off)";
    if (name == "direct") return "Direct (per-LED)";
    std::string out;
    bool cap = true;
    for (char c : name) {
        if (c == '-') { out += ' '; cap = true; }
        else {
            out += cap ? (char)std::toupper((unsigned char)c) : c;
            cap = false;
        }
    }
    return out;
}
// Core errors are partly Roman Urdu; the screen is English only.
std::string englishReason(const std::string& raw) {
    std::string e = raw;
    std::transform(e.begin(), e.end(), e.begin(),
                   [](unsigned char c) { return (char)std::tolower(c); });
    auto has = [&](const char* n) { return e.find(n) != std::string::npos; };
    if (has("conflict") || has("ownership") || has("vendor"))
        return "Another program may be controlling the lighting "
               "(ownership conflict). N/RGB will not fight it.";
    if (has("safe mode")) return "This device is in safe mode and paused.";
    if (has("halt") || has("stopped") || has("band hai"))
        return "Control has stopped for motherboard safety.";
    if (has("not found") || has("nahi mila"))
        return "The motherboard RGB controller was not found.";
    if (has("timeout") || has("jawab nahi"))
        return "The controller did not reply in time.";
    if (has("pehle se maujood"))
        return "A profile with that name already exists.";
    if (has("default profile delete"))
        return "The default profile cannot be deleted. Make another "
               "profile the default first.";
    if (has("unknown effect"))
        return "This effect cannot be stored in a profile yet, so "
               "the profile was not saved.";
    if (has("nahi mila")) return "That profile was not found.";
    bool urdu = has(" nahi") || has(" hai") || has(" karo") ||
                has(" gaya") || has(" mein");
    if (!urdu && !raw.empty()) return raw;
    return "The action failed. Nothing was sent.";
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
    bool controllerPresent = false;
    AuraProbeResult probe;
    std::string moboId = "asus-aura-0b05-19af";
    // Channel ticks live here (like the Win32 app), not only in the
    // dashboard model: a header tick must work on its own and
    // Select All must cover channels, not just whole devices.
    std::set<std::string> selectedChannels;
    std::set<std::string> appliedChannels;
    std::map<std::string, int> ledCounts;
    bool controlActive = false;

    bool halted() { return selection.controlHalted(); }
    bool safeMode() { return selection.safeMode(moboId) != nullptr; }
    bool controllerUsable() {
        return headersDetected && selection.view(moboId).present;
    }
    int ledCountFor(const std::string& key) const {
        auto it = ledCounts.find(key);
        return std::clamp(it == ledCounts.end() ? 60 : it->second, 1, 120);
    }

    // Same detection path at startup and on Check Again. Read-only
    // probe; never sends lighting, never clears halt/safe mode.
    void scanAndProbe() {
        DetectionEngine detection(database, transport);
        selection.refresh(detection.scan());
        std::string error;
        bool ok = aura->probeHardware(probe, error);
        headersDetected = ok && probe.discovered;
        if (headersDetected) {
            selection.refresh(detection.scan());
            for (int i = 1; i <= probe.argbChannels; ++i) {
                std::string key = "argb" + std::to_string(i);
                ledCounts[key] = ledCountFor(key);
                aura->setHeaderLedCount(key, ledCounts[key]);
            }
        }
        controllerPresent =
            probe.present || selection.view(moboId).present;
        std::set<std::string> valid{"onboard"};
        if (headersDetected)
            for (int i = 1; i <= probe.argbChannels; ++i)
                valid.insert("argb" + std::to_string(i));
        for (auto it = selectedChannels.begin();
             it != selectedChannels.end();) {
            if (!valid.count(*it)) {
                appliedChannels.erase(*it);
                it = selectedChannels.erase(it);
            } else ++it;
        }
        if (selectedChannels.empty()) controlActive = false;
    }

    App() {
        drivers.addDriver(aura);
        settings.effect = "rainbow";
        // Database beside the EXE first (not only the working
        // directory), with the same embedded verified records the
        // Win32 app uses when no file is present. RAM absent.
        std::filesystem::path exeDir =
            QCoreApplication::applicationDirPath().toStdString();
        std::string error;
        for (const auto& path :
             {exeDir / "data" / "device-database.json",
              exeDir / "device-database.json",
              exeDir / ".." / "data" / "device-database.json",
              std::filesystem::path("data/device-database.json"),
              std::filesystem::path("../data/device-database.json"),
              std::filesystem::path("device-database.json")}) {
            if (database.load(path, error)) break;
        }
        auto hasCategory = [&](const char* category) {
            for (const auto& d : database.devices())
                if (d.category == category) return true;
            return false;
        };
        if (!hasCategory("motherboard")) {
            DeviceRecord d;
            d.id = moboId;
            d.manufacturer = "ASUS";
            d.model = "TUF GAMING B850M-E WIFI AURA LED Controller";
            d.category = "motherboard";
            d.connection = "usb-hid";
            d.vid = AuraDriver::kVid;
            d.pid = AuraDriver::kPid;
            for (const auto& e : auraEffects()) d.effects.push_back(e.name);
            d.zoneCount = 4;
            d.brightnessSupport = true;
            d.speedSupport = true;
            d.saveRestoreSupport = true;
            d.driverVersion = "stage2-1";
            d.status = CompatibilityStatus::PartiallySupported;
            database.add(d);
        }
        if (!hasCategory("mouse")) {
            DeviceRecord d;
            d.id = "glorious-model-o-258a-0036";
            d.manufacturer = "Glorious";
            d.model = "Model O (wired)";
            d.category = "mouse";
            d.connection = "usb-hid";
            d.vid = 0x258A;
            d.pid = 0x0036;
            d.driverVersion = "stage2-1 (read-only)";
            d.status = CompatibilityStatus::DetectedOnly;
            database.add(d);
        }
        if (!hasCategory("keyboard")) {
            DeviceRecord d;
            d.id = "bloody-ms68-1956-ba11";
            d.manufacturer = "Bloody";
            d.model = "MS68";
            d.category = "keyboard";
            d.connection = "usb-hid";
            d.vid = 0x1956;
            d.pid = 0xBA11;
            d.driverVersion = "none (unsupported)";
            d.status = CompatibilityStatus::Unsupported;
            database.add(d);
        }
        for (const auto& d : database.devices())
            if (d.category == "motherboard") { moboId = d.id; break; }
        // The database effect list omits driver-implemented names
        // (e.g. direct); through the safety gate an unlisted effect
        // is refused and trips the halt, so add exactly those.
        for (const auto& d : database.devices()) {
            if (d.category != "motherboard") continue;
            std::vector<std::string> missing;
            for (const auto& e : auraEffects())
                if (std::find(d.effects.begin(), d.effects.end(), e.name) ==
                    d.effects.end())
                    missing.push_back(e.name);
            if (!missing.empty()) {
                DeviceRecord amended = d;
                for (const auto& name : missing)
                    amended.effects.push_back(name);
                database.add(amended);
            }
            break;
        }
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
    QString settingsNotice;
    {
        std::string err;
        bool recovered = false;
        bool loadOk = settingsManager.load(appSettings, err, recovered,
                                           settingsUsedDefaults);
        normalizeAppSettings(appSettings);
        if (recovered)
            settingsNotice =
                "Settings were recovered from the backup file because "
                "nrgb-settings.json was damaged. Check the toggles.";
        else if (!loadOk || (!err.empty() && settingsUsedDefaults))
            settingsNotice =
                "Settings could not be read, so safe defaults are in "
                "use (startup and tray options off). Saving a toggle "
                "will write a fresh settings file.";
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
        if (!applyStartWithWindowsPlan(
                planStartWithWindows(
                    appSettings,
                    QCoreApplication::applicationFilePath().toStdString()),
                err) && settingsNotice.isEmpty())
            settingsNotice =
                "Start with Windows could not be applied in the "
                "Windows registry. Tick it in Settings to retry.";
    }
    // Detection after settings, so Automatic detection off is honoured.
    if (appSettings.automaticDetection) core.scanAndProbe();
    std::filesystem::path exeDir =
        QCoreApplication::applicationDirPath().toStdString();
    ProfileStore profileStore(exeDir / "profiles");
    {
        std::string err;
        if (!profileStore.ensureDefault(err) && settingsNotice.isEmpty())
            settingsNotice =
                "Profiles could not be prepared beside the app. "
                "Check that the folder is writable.";
    }
    std::string activeProfile =
        (!appSettings.activeProfile.empty() &&
         profileStore.exists(appSettings.activeProfile))
            ? appSettings.activeProfile
            : profileStore.defaultProfile();
    if (activeProfile.empty()) activeProfile = "Default";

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
    window.sidebarWidget = sidebar;
    sidebar->setFixedWidth(204);
    auto* sideLayout = new QVBoxLayout(sidebar);
    auto* logoRow = new QHBoxLayout;
    auto* logo = new QLabel;
    logo->setPixmap(nLogo());
    auto* name = new QLabel("N/<font color=\"#8b5cff\">RGB</font>");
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
        btn->setToolTip(QString("Open the %1 page (Ctrl+%2)")
                            .arg(navNames[i]).arg(i + 1));
        btn->setAccessibleName(QString::fromUtf8(navNames[i]));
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
        "<font color=\"#34d399\">●</font> App Running<br>"
        "<font color=\"#8890b0\">Offline · No account<br>Version 0.14.0</font>");
    sideStatus->setContentsMargins(16, 12, 16, 16);
    sideLayout->addWidget(sideStatus);
    rootLayout->addWidget(sidebar);

    auto* home = new QWidget;
    auto* homeLayout = new QVBoxLayout(home);
    homeLayout->setContentsMargins(26, 22, 26, 24);
    homeLayout->setSpacing(18);
    auto* runningRow = new QHBoxLayout;
    auto* pageHeading = new QVBoxLayout;
    auto* pageTitle = new QLabel("Dashboard");
    pageTitle->setStyleSheet("font-size:24px;font-weight:750;color:#f4f5ff;");
    auto* pageSubtitle = new QLabel("ASUS motherboards only for now - other motherboards "
                   "coming soon");
    pageSubtitle->setObjectName("muted");
    pageHeading->addWidget(pageTitle);
    pageHeading->addWidget(pageSubtitle);
    runningRow->addLayout(pageHeading);
    runningRow->addStretch();
    auto* running = new QLabel("  ●  App Running  ");
    running->setToolTip("App Running - N/RGB state. Effects pause "
                        "from the tray menu.");
    running->setStyleSheet("color:#34d399;background:#142b29;border:1px solid #245044;"
                           "border-radius:10px;padding:7px 10px;font-size:12px;font-weight:700;");
    runningRow->addWidget(running, 0, Qt::AlignTop);
    homeLayout->addLayout(runningRow);
    auto* stripLabel = new QLabel("Live preview");
    stripLabel->setObjectName("muted");
    homeLayout->addWidget(stripLabel);
    auto* ledStrip = new QFrame;
    ledStrip->setFixedHeight(18);
    ledStrip->setToolTip("Live preview of the chosen effect. "
                         "Preview only - nothing is sent.");
    ledStrip->setStyleSheet(
        "background: qlineargradient(x1:0, y1:0, x2:1, y2:0, "
        "stop:0 #f87171, stop:0.2 #facc15, stop:0.4 #34d399, "
        "stop:0.6 #22d3ee, stop:0.8 #8b5cf6, stop:1 #f472b6);"
        "border:1px solid #1d2547;border-radius:6px;");
    homeLayout->addWidget(ledStrip);

    auto dash = buildNrgbDashboard(core.selection, core.aura->channels(),
                                   core.headersDetected,
                                   core.selectedChannels,
                                   activeProfile, core.settings);

    auto* topCard = new QFrame;
    topCard->setObjectName("card");
    auto* topLayout = new QHBoxLayout(topCard);
    topLayout->setContentsMargins(20, 17, 20, 17);
    topLayout->setSpacing(16);
    auto* tick = new QLabel("✓");
    tick->setAlignment(Qt::AlignCenter);
    tick->setFixedSize(48, 48);
    tick->setStyleSheet("background:#183d36;color:#34d399;font-size:23px;font-weight:700;border-radius:14px;");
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
    auto* selLabel = new QLabel("Selected channels / devices");
    selLabel->setToolTip("Channels / devices ticked below. Lighting "
                         "applies to these only.");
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
    profile->setToolTip("Active profile. Choose another profile to "
                        "load it; loading never turns lights off.");
    profile->setAccessibleName("Active profile");
    profile->addItem(QString::fromStdString(dash.activeProfile));
    profCol->addWidget(profLabel);
    profCol->addWidget(profile);
    topLayout->addLayout(profCol);
    homeLayout->addWidget(topCard);
    auto* profileBar = new QHBoxLayout;
    profileBar->setSpacing(8);
    auto* profileHint = new QLabel("Profile:");
    profileHint->setObjectName("muted");
    profileBar->addWidget(profileHint);
    std::vector<QPushButton*> profileButtons;
    for (const char* label : {"Save", "New", "Rename", "Duplicate",
                              "Delete", "Import", "Export",
                              "Set as default"}) {
        auto* b = new QPushButton(QString::fromUtf8(label));
        b->setToolTip(QString("%1 the active profile").arg(label));
        b->setAccessibleName(QString("%1 profile").arg(label));
        profileButtons.push_back(b);
        profileBar->addWidget(b);
    }
    profileBar->addStretch();
    auto* checkAgainBtn = new QPushButton("Check again");
    checkAgainBtn->setToolTip("Check again (F5): re-detect devices. "
                              "Read-only - nothing is sent.");
    profileBar->addWidget(checkAgainBtn);
    homeLayout->addLayout(profileBar);
    auto* statusLine = new QLabel;
    statusLine->setObjectName("muted");
    statusLine->setWordWrap(true);
    homeLayout->addWidget(statusLine);
    auto* profilePreview = new QLabel;
    profilePreview->setObjectName("muted");
    profilePreview->setWordWrap(true);
    profilePreview->setToolTip("Saved look of the active profile, "
                               "read from its profile file.");
    homeLayout->addWidget(profilePreview);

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
    auto* selectAll = new QCheckBox("Select all (selectable only)");
    selectAll->setToolTip("Select all selectable channels / devices. "
                          "Unsupported devices are never selected.");
    selectAll->setTristate(true);
    devicesHead->addWidget(selectAll);
    devicesLayout->addLayout(devicesHead);
    auto* devicesSub = new QLabel(
        "Only detected devices are shown · LED count (manual) per "
        "ARGB header");
    devicesSub->setObjectName("muted");
    devicesSub->setWordWrap(true);
    devicesLayout->addWidget(devicesSub);
    auto* rowsHost = new QWidget;
    auto* rowsLayout = new QVBoxLayout(rowsHost);
    rowsLayout->setContentsMargins(0, 4, 0, 4);
    rowsLayout->setSpacing(13);
    auto* rowsScroll = new QScrollArea;
    rowsScroll->setWidgetResizable(true);
    rowsScroll->setWidget(rowsHost);
    rowsScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    devicesLayout->addWidget(rowsScroll, 1);
    auto* devicesFooter = new QLabel(
        "Only detected devices are shown. A connected fan or strip "
        "can't be detected.");
    devicesFooter->setObjectName("muted");
    devicesFooter->setWordWrap(true);
    devicesFooter->setToolTip("Compatibility Center: identification "
                              "is not support. See the About page.");
    devicesLayout->addWidget(devicesFooter);

    auto* lightCard = new QFrame;
    lightCard->setObjectName("card");
    auto* lightLayout = new QVBoxLayout(lightCard);
    lightLayout->setContentsMargins(22, 20, 22, 20);
    lightLayout->setSpacing(11);
    auto* lightTitle = new QLabel("Lighting control");
    lightTitle->setObjectName("cardTitle");
    lightLayout->addWidget(lightTitle);
    auto* lightHint = new QLabel(
        "Applies to selected channels / devices only");
    lightHint->setObjectName("muted");
    lightLayout->addWidget(lightHint);
    auto* effectBox = new QComboBox;
    for (const char* e : {"rainbow", "static", "breathing",
                          "spectrum-cycle", "wave", "chase", "chase-fade",
                          "spectrum-chase", "spectrum-chase-fade",
                          "chase-rainbow", "flashing", "random-flicker",
                          "music", "spectrum-breathing", "direct", "off"}) {
        if (!findAuraEffect(e)) continue;  // driver truth only
        effectBox->addItem(QString::fromStdString(effectLabel(e)),
                           QString::fromUtf8(e));
    }
    effectBox->setToolTip("Choose an effect for the selected "
                          "channels / devices.");
    effectBox->setAccessibleName("Effect");
    lightLayout->addWidget(effectBox);
    lightLayout->addSpacing(10);
    auto* rainbow = new RainbowBar;
    rainbow->setToolTip("Drag to pick a colour. HEX and RGB values "
                        "show below.");
    rainbow->setAccessibleName("Colour picker");
    lightLayout->addWidget(rainbow);
    // Colour preset swatches: one click sets the colour.
    auto* presetRow = new QHBoxLayout;
    presetRow->setSpacing(8);
    std::vector<QPushButton*> presetButtons;
    struct PresetDef { const char* name; double hue; const char* hex; };
    for (const auto& preset : std::vector<PresetDef>{
             {"Red", 0.0, "#FF0000"}, {"Orange", 0.083, "#FF8000"},
             {"Yellow", 0.167, "#FFFF00"}, {"Green", 0.333, "#00FF00"},
             {"Cyan", 0.5, "#00FFFF"}, {"Blue", 0.667, "#0000FF"},
             {"Purple", 0.75, "#8000FF"}, {"Pink", 0.917, "#FF0080"}}) {
        auto* swatch = new QPushButton;
        swatch->setFixedSize(26, 26);
        swatch->setCursor(Qt::PointingHandCursor);
        swatch->setProperty("hue", preset.hue);
        swatch->setProperty("presetName", QString::fromUtf8(preset.name));
        swatch->setToolTip(QString("Colour preset: %1 %2 "
                                   "(Ctrl+Left/Right cycles presets)")
                               .arg(preset.name, preset.hex));
        swatch->setAccessibleName(
            QString("Colour preset %1").arg(preset.name));
        swatch->setStyleSheet(
            QString("background:%1;border:1px solid #354361;"
                    "border-radius:13px;padding:0;")
                .arg(preset.hex));
        presetButtons.push_back(swatch);
        presetRow->addWidget(swatch);
    }
    presetRow->addStretch();
    lightLayout->addLayout(presetRow);
    auto* colourRow = new QHBoxLayout;
    auto* colourPreview = new QLabel;
    colourPreview->setFixedSize(26, 26);
    auto* colourHex = new QLineEdit("#8000FF");
    colourHex->setFixedWidth(92);
    colourHex->setMaxLength(7);
    colourHex->setToolTip("HEX colour - type #RRGGBB and press Enter. "
                          "Invalid values are rejected.");
    colourHex->setAccessibleName("HEX colour");
    auto* colourRgb = new QLabel("RGB 128, 0, 255");
    colourRgb->setObjectName("muted");
    auto* whiteBtn = new QPushButton("White");
    whiteBtn->setToolTip("Colour preset: White #FFFFFF");
    colourRow->addWidget(colourPreview);
    colourRow->addWidget(colourHex);
    colourRow->addWidget(colourRgb);
    colourRow->addStretch();
    colourRow->addWidget(whiteBtn);
    lightLayout->addLayout(colourRow);
    lightLayout->addSpacing(10);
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
        slider->setToolTip(text + " for the selected channels / "
                                  "devices. Arrow keys adjust when "
                                  "focused.");
        slider->setAccessibleName(text);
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
    addSettingToggle("Automatic detection",
                     "Detect devices on start. Check again always works.",
                     appSettings.automaticDetection,
                     [](AppSettings& s) { return &s.automaticDetection; });
    addSettingToggle("Automatic profile loading",
                     "Restore the active profile look on start. Nothing is sent.",
                     appSettings.automaticProfileLoading,
                     [](AppSettings& s) { return &s.automaticProfileLoading; });
    addSettingToggle("Event-driven detection",
                     "React to device changes at once; Check again always works.",
                     appSettings.eventDriven,
                     [](AppSettings& s) { return &s.eventDriven; });
    auto* settingsStatus = new QLabel(
        settingsNotice.isEmpty()
            ? "Settings save to nrgb-settings.json beside the app."
            : settingsNotice);
    settingsStatus->setObjectName("muted");
    settingsStatus->setWordWrap(true);
    settingsLayout->addWidget(settingsStatus);
    auto* logTitle = new QLabel("Recent activity");
    logTitle->setObjectName("cardTitle");
    settingsLayout->addWidget(logTitle);
    auto* logList = new QListWidget;
    logList->setMinimumHeight(110);
    settingsLayout->addWidget(logList, 1);
    pages->addWidget(settingsPage);
    BackendCounts compatCounts = backendCounts();
    auto* aboutPage = new QLabel(
        "N/RGB\nVersion 0.14.0\n\nOwner: Dawood Musa\n\n"
        "Lightweight RGB control for Windows. "
        "Fully offline — no account, no telemetry, no advertisements.\n\n"
        "Currently works with ASUS motherboards only. Support for "
        "other motherboards is coming soon.\n\n"
        "Copyright (C) 2026 Dawood Musa\n\n"
        "Licensed under the GNU General Public License v3.0 (GPL-3.0).\n"
        "You may use, copy and modify this software, but you must keep\n"
        "the copyright notice, credit Dawood Musa, and share any\n"
        "modified version under this same GPL-3.0 license with its\n"
        "source code available. See the LICENSE file for full terms.\n\n"
        "This program comes with ABSOLUTELY NO WARRANTY.\n\n"
        "Compatibility Center\n"
        "Backends: " +
        QString::number(compatCounts.total) + " registered · " +
        QString::number(compatCounts.partiallySupported) +
        " partially supported · " +
        QString::number(compatCounts.detectedOnly) +
        " detected only · " + QString::number(compatCounts.unknown) +
        " unknown.\n"
        "Identification is not support. Unknown or unverified "
        "hardware never receives a command.\n"
        "5V ARGB (3-pin) and 12V RGB (4-pin) are never "
        "interchanged. No vendor SDK DLL is bundled.\n\n"
        "Keyboard: Ctrl+1/2/3 pages, F5 check again, "
        "Ctrl+Left/Right colour preset, Ctrl+Q quit.");
    aboutPage->setWordWrap(true);
    aboutPage->setAlignment(Qt::AlignCenter);
    pages->addWidget(aboutPage);
    rootLayout->addWidget(pages, 1);

    bool effectsEnabled = true;
    bool colorIsWhite = false;
    // Exact colour from the HEX field / a loaded profile. The
    // rainbow bar and presets clear it and go back to hue colours.
    bool hasCustomColour = false;
    RgbColor customColour{128, 0, 255};
    auto currentColour = [&]() -> RgbColor {
        if (colorIsWhite) return {255, 255, 255};
        if (hasCustomColour) return customColour;
        return rainbow->color();
    };
    std::function<void()> refreshRows;
    auto addLog = [&](const QString& level, const QString& message) {
        std::time_t t = std::time(nullptr);
        char buf[32];
        std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S",
                      std::localtime(&t));
        QString line = QString("%1 [%2] %3")
                           .arg(QString::fromUtf8(buf), level, message);
        logList->addItem(line);
        while (logList->count() > 200) delete logList->takeItem(0);
        logList->scrollToBottom();
        std::ofstream out(exeDir / "nrgb.log", std::ios::app);
        if (out) out << line.toStdString() << "\n";
    };
    auto setStatus = [&](const QString& message, bool error = false,
                         bool logIt = false) {
        statusLine->setText(message);
        statusLine->setStyleSheet(error ? "color:#f87171;font-size:12px;"
                                        : "color:#8890b0;font-size:12px;");
        if (logIt) addLog(error ? "ERROR" : "INFO", message);
    };
    if (!settingsNotice.isEmpty()) addLog("WARN", settingsNotice);
    auto updateColourPreview = [&] {
        RgbColor c = currentColour();
        QString hex = QString("#%1%2%3")
                          .arg(c.r, 2, 16, QChar('0'))
                          .arg(c.g, 2, 16, QChar('0'))
                          .arg(c.b, 2, 16, QChar('0'))
                          .toUpper();
        if (!colourHex->hasFocus()) colourHex->setText(hex);
        colourRgb->setText(QString("RGB %1, %2, %3%4")
                               .arg(c.r).arg(c.g).arg(c.b)
                               .arg(colorIsWhite ? " · White" : ""));
        colourPreview->setStyleSheet(
            QString("background:%1;border:1px solid #354361;"
                    "border-radius:13px;").arg(hex));
    };
    std::function<bool()> applyToSelected = [&]() -> bool {
        core.settings.effect =
            effectBox->currentData().toString().toStdString();
        core.settings.color = currentColour();
        core.settings.brightness = brightness->value();
        core.settings.speed = speed->value();
        brightnessValue->setText(QString("%1%").arg(brightness->value()));
        speedValue->setText(QString("%1%").arg(speed->value()));
        updateColourPreview();
        if (!effectsEnabled) {
            setStatus("Effects are paused, so nothing was sent. Turn "
                      "Effects back on in the tray menu.");
            refreshRows();
            return false;
        }
        if (core.selectedChannels.empty()) {
            setStatus("Tick a device first - changes apply only to "
                      "selected channels.");
            refreshRows();
            return false;
        }
        if (core.halted() || core.safeMode()) {
            setStatus("Control has stopped for motherboard safety. "
                      "Nothing will be sent until you reset it.", true);
            refreshRows();
            return false;
        }
        if (!core.controllerUsable()) {
            setStatus(core.controllerPresent
                          ? "The controller reply could not be verified, "
                            "so no command was sent."
                          : "The motherboard RGB controller was not "
                            "found, so no command was sent.", true);
            refreshRows();
            return false;
        }
        if (!core.selection.isActive(core.moboId)) {
            std::string reason;
            if (!core.selection.select(core.moboId, reason)) {
                setStatus(QString::fromStdString(englishReason(reason)) +
                              " Nothing was sent.", true, true);
                refreshRows();
                return false;
            }
        }
        for (const auto& key : core.selectedChannels)
            if (key != "onboard")
                core.aura->setHeaderLedCount(key, core.ledCountFor(key));
        core.aura->setSelectedChannels(core.selectedChannels);
        std::string error;
        if (!core.selection.applyEffect(core.moboId, core.settings,
                                        error)) {
            core.controlActive = false;
            QString msg = QString::fromStdString(englishReason(error));
            if (core.halted() || core.safeMode()) {
                core.selectedChannels.clear();
                core.appliedChannels.clear();
                msg += " All control has stopped until you reset it.";
            }
            setStatus(msg, true, true);
            refreshRows();
            return false;
        }
        for (const auto& key : core.selectedChannels)
            core.appliedChannels.insert(key);
        core.controlActive = true;
        int n = (int)core.selectedChannels.size();
        setStatus(QString("Applied %1 to %2 selected channel%3.")
                      .arg(QString::fromStdString(
                               effectLabel(core.settings.effect)))
                      .arg(n)
                      .arg(n == 1 ? "" : "s"));
        refreshRows();
        return true;
    };
    // Debounce slider/colour drags so they cannot flood the
    // controller with a write per mouse-move event.
    auto* applyTimer = new QTimer(&window);
    applyTimer->setSingleShot(true);
    QObject::connect(applyTimer, &QTimer::timeout,
                     [&applyToSelected] { applyToSelected(); });
    auto scheduleApply = [&] {
        brightnessValue->setText(QString("%1%").arg(brightness->value()));
        speedValue->setText(QString("%1%").arg(speed->value()));
        updateColourPreview();
        if (!core.selectedChannels.empty() && effectsEnabled)
            applyTimer->start(160);
    };
    std::function<bool(const std::set<std::string>&, const QString&)>
        restoreChannels = [&](const std::set<std::string>& channels,
                              const QString& label) -> bool {
        if (channels.empty()) return true;
        core.aura->setSelectedChannels(channels);
        EffectSettings rainbowSettings;
        rainbowSettings.effect = "rainbow";
        rainbowSettings.color = {255, 255, 255};
        rainbowSettings.brightness = 100;
        rainbowSettings.speed = 50;
        std::string error;
        if (!core.selection.applyEffect(core.moboId, rainbowSettings,
                                        error)) {
            core.controlActive = false;
            if (core.halted() || core.safeMode()) {
                core.selectedChannels.clear();
                core.appliedChannels.clear();
            }
            setStatus(QString::fromStdString(englishReason(error)),
                      true, true);
            refreshRows();
            return false;
        }
        for (const auto& key : channels) core.appliedChannels.erase(key);
        setStatus(label + " - default rainbow restored there.");
        return true;
    };
    auto selectableChannels = [&] {
        std::set<std::string> out;
        if (!core.controllerUsable() || core.halted() || core.safeMode())
            return out;
        if (core.probe.mainboardLeds > 0) out.insert("onboard");
        for (int i = 1; i <= core.probe.argbChannels; ++i)
            out.insert("argb" + std::to_string(i));
        return out;
    };
    std::function<void(const std::string&, const QString&, bool)>
        toggleChannel = [&](const std::string& key, const QString& name,
                            bool on) {
        if (on) {
            core.selectedChannels.insert(key);
            if (!effectsEnabled) {
                setStatus(name + " selected. Effects are paused, so "
                                 "nothing was sent yet.");
                refreshRows();
            } else applyToSelected();
            return;
        }
        // Deselect restores the default rainbow on that channel
        // only - it never turns the lights off.
        core.selectedChannels.erase(key);
        bool wasApplied = core.appliedChannels.count(key) != 0;
        bool canRestore = wasApplied &&
                          core.selection.isActive(core.moboId) &&
                          core.controllerUsable() && !core.halted() &&
                          !core.safeMode();
        if (!canRestore) {
            setStatus(name + " deselected. Nothing had been sent to "
                             "it, so no restore was needed.");
            if (core.selectedChannels.empty()) core.controlActive = false;
            refreshRows();
            return;
        }
        if (!restoreChannels({key}, name + " deselected")) return;
        if (core.selectedChannels.empty()) {
            core.controlActive = false;
            refreshRows();
            return;
        }
        if (effectsEnabled) {
            QString restored = statusLine->text();
            if (applyToSelected()) {
                setStatus(restored + " " + statusLine->text());
                refreshRows();
            }
        } else {
            setStatus(statusLine->text() +
                      " Effects are paused, so the remaining channels "
                      "were not re-applied.");
            refreshRows();
        }
    };
    refreshRows = [&] {
        // Recursive clear: deleting only the layout item leaves the
        // row widgets alive and duplicated on the next refresh.
        std::function<void(QLayout*)> clearLayout = [&](QLayout* layout) {
            while (auto* item = layout->takeAt(0)) {
                if (item->layout()) {
                    // QLayout is its own QLayoutItem: deleting the
                    // item below deletes the layout. Deleting both
                    // would be a double free.
                    clearLayout(item->layout());
                }
                if (item->widget()) item->widget()->deleteLater();
                delete item;
            }
        };
        clearLayout(rowsLayout);
        auto d = buildNrgbDashboard(core.selection, core.aura->channels(),
                                    core.headersDetected,
                                    core.selectedChannels, activeProfile,
                                    core.settings);
        statusTitle->setText(QString::fromStdString(d.systemStatus));
        statusSub->setText(QString::fromStdString(d.systemStatusSub));
        int sel = 0;
        for (const auto& r : d.devices) {
            std::string key = r.category == "motherboard" ? "onboard"
                              : r.category == "argb-header" ? r.key : "";
            if (!key.empty() && core.selectedChannels.count(key)) sel++;
        }
        selCount->setText(QString("%1 / %2").arg(sel).arg(d.totalCount));
        auto selectable = selectableChannels();
        int selectedSelectable = 0;
        for (const auto& key : selectable)
            if (core.selectedChannels.count(key)) selectedSelectable++;
        {
            QSignalBlocker block(selectAll);
            selectAll->setCheckState(
                selectable.empty() || selectedSelectable == 0
                    ? Qt::Unchecked
                    : selectedSelectable == (int)selectable.size()
                          ? Qt::Checked
                          : Qt::PartiallyChecked);
            selectAll->setEnabled(!selectable.empty());
        }
        bool bad = core.halted() || core.safeMode();
        QString runWord = bad ? "App Stopped"
                          : !effectsEnabled ? "App Paused"
                                            : "App Running";
        QString runColour = bad ? "#f87171"
                            : !effectsEnabled ? "#f5b041" : "#34d399";
        running->setText("  ●  " + runWord + "  ");
        running->setStyleSheet(
            QString("color:%1;background:#142b29;border:1px solid "
                    "#245044;border-radius:10px;padding:7px 10px;"
                    "font-size:12px;font-weight:700;").arg(runColour));
        sideStatus->setText(
            QString("<font color=\"%1\">●</font> %2<br>"
                    "<font color=\"#8890b0\">Offline · No account<br>"
                    "Version 0.14.0</font>").arg(runColour, runWord));
        if (d.devices.empty()) {
            auto* empty = new QLabel(
                "No lighting controller detected.\nOnly devices found "
                "on this PC are shown. Connect a supported device, "
                "then press Check again.");
            empty->setObjectName("muted");
            empty->setWordWrap(true);
            rowsLayout->addWidget(empty);
        }
        for (const auto& row : d.devices) {
            std::string channelKey =
                row.category == "motherboard" ? "onboard"
                : row.category == "argb-header" ? row.key : "";
            bool toggleOn = !channelKey.empty() &&
                            core.selectedChannels.count(channelKey) != 0;
            bool toggleEnabled = !channelKey.empty() &&
                                 selectable.count(channelKey) != 0;
            auto* line = new QHBoxLayout;
            auto* icon = new QLabel;
            icon->setPixmap(deviceIcon(row.category,
                                       QColor(toggleEnabled ? "#b18cff"
                                                            : "#747ea8")));
            icon->setFixedSize(48, 48);
            icon->setAlignment(Qt::AlignCenter);
            icon->setStyleSheet("background:#181f42;border-radius:12px;");
            line->addWidget(icon);
            auto* textCol = new QVBoxLayout;
            textCol->addWidget(new QLabel(QString::fromStdString(row.displayName)));
            QString statusText;
            if (row.safeMode) statusText = QString::fromStdString(row.safeModeTitle);
            else if (row.category == "motherboard")
                statusText = bad ? "Onboard RGB - Control stopped for safety"
                    : !core.headersDetected
                        ? "Onboard RGB - Controller reply could not be verified"
                    : core.probe.mainboardLeds <= 0
                        ? "Onboard RGB - No onboard lights detected"
                    : core.controlActive && toggleOn
                        ? "Onboard RGB - RGB ON"
                        : "Onboard RGB - Controller detected";
            else if (row.category == "argb-header")
                statusText = bad ? "5V ARGB - Control stopped for safety"
                    : core.controlActive && toggleOn ? "5V ARGB - RGB ON"
                    : "5V ARGB - Fan or strip unknown";
            else if (row.category == "keyboard")
                statusText = "USB - Unsupported, no commands are sent";
            else if (row.category == "mouse")
                statusText = "USB - Detected only, lighting test pending";
            else statusText = QString::fromStdString(row.subtitle);
            auto* sub = new QLabel(statusText);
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
                                 [&, key, errorReset] {
                                     bool ok = errorReset
                                         ? core.selection.resetSafety(
                                               key, true,
                                               OwnershipEvidence::UnknownOwnership)
                                         : core.selection.checkAgain(
                                               key,
                                               OwnershipEvidence::UnknownOwnership);
                                     if (ok) {
                                         core.selectedChannels.clear();
                                         core.appliedChannels.clear();
                                         core.controlActive = false;
                                         setStatus("Control reset. Nothing "
                                                   "is selected - tick a "
                                                   "device to start again.",
                                                   false, true);
                                     } else {
                                         setStatus("Still in safe mode. "
                                                   "Ownership could not be "
                                                   "verified free, so no "
                                                   "commands will be sent.",
                                                   true, true);
                                     }
                                     refreshRows();
                                 });
                textCol->addWidget(check);
            }
            line->addLayout(textCol);
            line->addStretch();
            if (row.category == "argb-header") {
                auto* ledLabel = new QLabel("LEDs");
                ledLabel->setObjectName("muted");
                ledLabel->setToolTip(
                    "LED count (manual): how many LEDs are connected "
                    "to this header (1-120). Used by Direct.");
                line->addWidget(ledLabel);
                auto* spin = new QSpinBox;
                spin->setRange(1, 120);
                spin->setToolTip(
                    "LED count (manual) for this header (1-120). "
                    "Used by the Direct effect.");
                spin->setAccessibleName("LED count (manual)");
                spin->setValue(core.ledCountFor(row.key));
                spin->setEnabled(toggleEnabled);
                std::string key = row.key;
                QString name = QString::fromStdString(row.displayName);
                QObject::connect(spin, &QSpinBox::valueChanged,
                                 [&, key, name](int value) {
                                     core.ledCounts[key] = value;
                                     core.aura->setHeaderLedCount(key, value);
                                     setStatus(QString("%1 LED count set "
                                                       "to %2. It applies "
                                                       "to the Direct "
                                                       "effect.")
                                                   .arg(name).arg(value));
                                     if (core.settings.effect == "direct" &&
                                         core.selectedChannels.count(key))
                                         scheduleApply();
                                 });
                line->addWidget(spin);
            }
            auto* toggle = new ToggleSwitch;
            toggle->setToolTip(
                toggleEnabled
                    ? "Select this channel / device - lighting "
                      "applies to selected channels / devices only."
                    : "Cannot be selected. No commands are sent to it.");
            toggle->setAccessibleName(
                QString("Select %1").arg(
                    QString::fromStdString(row.displayName)));
            toggle->setChecked(toggleOn);
            toggle->setEnabled(toggleEnabled);
            QString name = QString::fromStdString(row.displayName);
            QObject::connect(toggle, &QCheckBox::toggled,
                             [&, channelKey, name](bool on) {
                                 toggleChannel(channelKey, name, on);
                             });
            line->addWidget(toggle, 0, Qt::AlignVCenter);
            rowsLayout->addLayout(line);
        }
        if (!d.headersStateText.empty()) {
            auto* note = new QLabel(
                "ARGB headers could not be detected, so none are shown.");
            note->setObjectName("muted");
            note->setWordWrap(true);
            rowsLayout->addWidget(note);
        }
        rowsLayout->addStretch();
    };
    // ---- profiles ----
    auto profileSnapshot = [&](const std::string& name) {
        Profile profile;
        profile.name = name;
        EffectSettings st;
        st.effect = effectBox->currentData().toString().toStdString();
        st.color = currentColour();
        st.brightness = brightness->value();
        st.speed = speed->value();
        DeviceProfileEntry mobo;
        mobo.selected = !core.selectedChannels.empty();
        mobo.settings = st;
        profile.devices[core.moboId] = mobo;
        std::set<std::string> snapshotKeys{"onboard"};
        if (core.headersDetected)
            for (int i = 1; i <= core.probe.argbChannels; ++i)
                snapshotKeys.insert("argb" + std::to_string(i));
        for (const auto& key : snapshotKeys) {
            DeviceProfileEntry entry;
            entry.selected = core.selectedChannels.count(key) != 0;
            entry.settings = st;
            profile.devices[key] = entry;
        }
        return profile;
    };
    std::function<void()> refreshProfiles = [&] {
        QSignalBlocker block(profile);
        profile->clear();
        std::vector<ProfileInfo> list;
        std::vector<std::string> warnings;
        profileStore.list(list, warnings, activeProfile);
        for (const auto& info : list) {
            QString label = QString::fromStdString(info.name);
            if (info.isDefault) label += " (default)";
            if (info.recoveredFromBackup) label += " (recovered)";
            profile->addItem(label, QString::fromStdString(info.name));
        }
        int idx = profile->findData(QString::fromStdString(activeProfile));
        if (idx >= 0) profile->setCurrentIndex(idx);
        // Preview of the saved active profile (read from its file,
        // not the possibly unsaved current look).
        Profile saved;
        std::string loadError;
        bool recovered = false;
        if (profileStore.load(activeProfile, saved, loadError,
                              recovered)) {
            auto it = saved.devices.find(core.moboId);
            if (it == saved.devices.end() && !saved.devices.empty())
                it = saved.devices.begin();
            if (it != saved.devices.end()) {
                const EffectSettings& st = it->second.settings;
                int selected = 0;
                for (const auto& [id, entry] : saved.devices)
                    if (entry.selected && id != core.moboId) selected++;
                QString hex = QString("#%1%2%3")
                                  .arg(st.color.r, 2, 16, QChar('0'))
                                  .arg(st.color.g, 2, 16, QChar('0'))
                                  .arg(st.color.b, 2, 16, QChar('0'))
                                  .toUpper();
                profilePreview->setText(
                    QString("Profile preview: %1 · %2 · %3 · "
                            "Brightness %4% · Speed %5% · %6 selected "
                            "channel(s)/device(s) saved%7")
                        .arg(QString::fromStdString(activeProfile),
                             QString::fromStdString(
                                 effectLabel(st.effect)),
                             hex)
                        .arg(st.brightness)
                        .arg(st.speed)
                        .arg(selected)
                        .arg(recovered ? " (recovered from backup)"
                                       : ""));
            } else {
                profilePreview->setText(
                    "Profile preview: no saved lighting settings yet.");
            }
        } else {
            profilePreview->setText(
                "Profile preview unavailable - the saved profile "
                "could not be read.");
        }
        for (const auto& w : warnings)
            addLog("WARN", "Profile file skipped: " +
                               QString::fromStdString(w));
    };
    auto persistActiveProfile = [&] {
        appSettings.activeProfile = activeProfile;
        std::string err;
        if (!settingsManager.save(appSettings, err))
            setStatus("Settings could not be saved to "
                      "nrgb-settings.json beside the app.", true, true);
    };
    auto profileFail = [&](const std::string& raw) {
        setStatus(QString::fromStdString(englishReason(raw)), true, true);
        refreshProfiles();
        refreshRows();
    };
    auto applyProfileLook = [&](const Profile& prof) {
        auto it = prof.devices.find(core.moboId);
        if (it == prof.devices.end() && !prof.devices.empty())
            it = prof.devices.begin();
        if (it == prof.devices.end()) return;
        const EffectSettings& st = it->second.settings;
        int idx = effectBox->findData(QString::fromStdString(st.effect));
        if (idx >= 0) {
            QSignalBlocker block(effectBox);
            effectBox->setCurrentIndex(idx);
        }
        {
            QSignalBlocker b1(brightness), b2(speed);
            brightness->setValue(std::clamp(st.brightness, 0, 100));
            speed->setValue(std::clamp(st.speed, 0, 100));
        }
        colorIsWhite = st.color.r == 255 && st.color.g == 255 &&
                       st.color.b == 255;
        hasCustomColour = !colorIsWhite;
        customColour = st.color;
        if (!colorIsWhite) {
            QColor c(st.color.r, st.color.g, st.color.b);
            rainbow->setHue(c.hsvHueF() < 0 ? 0.75 : c.hsvHueF());
        }
        brightnessValue->setText(QString("%1%").arg(brightness->value()));
        speedValue->setText(QString("%1%").arg(speed->value()));
        updateColourPreview();
    };
    std::function<void(const std::string&)> loadProfile =
        [&](const std::string& name) {
        Profile prof;
        std::string error;
        bool recovered = false;
        if (!profileStore.load(name, prof, error, recovered)) {
            profileFail(error);
            return;
        }
        applyProfileLook(prof);
        auto selectable = selectableChannels();
        bool hasChannelEntries = false;
        for (const auto& [id, entry] : prof.devices)
            if (id == "onboard" || id.rfind("argb", 0) == 0)
                hasChannelEntries = true;
        std::set<std::string> wanted;
        int skipped = 0;
        if (hasChannelEntries) {
            for (const auto& [id, entry] : prof.devices) {
                if (!entry.selected || id == core.moboId) continue;
                if (selectable.count(id)) wanted.insert(id);
                else skipped++;
            }
        } else {
            auto it = prof.devices.find(core.moboId);
            if (it != prof.devices.end() && it->second.selected)
                wanted = selectable;
        }
        activeProfile = name;
        persistActiveProfile();
        refreshProfiles();
        QString note = QString("Profile \"%1\" loaded%2.")
                           .arg(QString::fromStdString(name),
                                recovered ? " (recovered from backup)" : "");
        if (skipped)
            note += QString(" %1 saved selection(s) skipped - device "
                            "not detected or not selectable.").arg(skipped);
        addLog("INFO", note);
        if (wanted.empty()) {
            core.selectedChannels.clear();
            setStatus(note + " Nothing is ticked, so nothing was sent.");
            refreshRows();
            return;
        }
        core.selectedChannels = wanted;
        if (!effectsEnabled) {
            setStatus(note + " Effects are paused, so nothing was sent.");
            refreshRows();
            return;
        }
        if (applyToSelected()) {
            setStatus(note + " " + statusLine->text());
            refreshRows();
        }
    };
    QObject::connect(profile, &QComboBox::activated,
                     [&](int idx) {
                         loadProfile(profile->itemData(idx)
                                         .toString().toStdString());
                     });
    QObject::connect(profileButtons[0], &QPushButton::clicked, [&] {
        std::string error;
        if (!profileStore.save(profileSnapshot(activeProfile), error)) {
            profileFail(error);
            return;
        }
        setStatus(QString("Profile \"%1\" saved.")
                      .arg(QString::fromStdString(activeProfile)),
                  false, true);
        refreshProfiles();
    });
    QObject::connect(profileButtons[1], &QPushButton::clicked, [&] {
        bool ok = false;
        QString name = QInputDialog::getText(
            &window, "New profile", "Profile name:",
            QLineEdit::Normal, "", &ok);
        if (!ok || name.trimmed().isEmpty()) return;
        std::string error;
        if (!profileStore.createFrom(name.trimmed().toStdString(),
                                     profileSnapshot(
                                         name.trimmed().toStdString()),
                                     error)) {
            profileFail(error);
            return;
        }
        activeProfile = name.trimmed().toStdString();
        persistActiveProfile();
        refreshProfiles();
        setStatus("Profile \"" + name.trimmed() + "\" created and saved.",
                  false, true);
    });
    QObject::connect(profileButtons[2], &QPushButton::clicked, [&] {
        bool ok = false;
        QString name = QInputDialog::getText(
            &window, "Rename profile", "New name:", QLineEdit::Normal,
            QString::fromStdString(activeProfile), &ok);
        if (!ok || name.trimmed().isEmpty()) return;
        std::string error;
        if (!profileStore.rename(activeProfile,
                                 name.trimmed().toStdString(), error)) {
            profileFail(error);
            return;
        }
        activeProfile = name.trimmed().toStdString();
        persistActiveProfile();
        refreshProfiles();
        setStatus("Profile renamed to \"" + name.trimmed() + "\".",
                  false, true);
    });
    QObject::connect(profileButtons[3], &QPushButton::clicked, [&] {
        bool ok = false;
        QString name = QInputDialog::getText(
            &window, "Duplicate profile", "Name for the copy:",
            QLineEdit::Normal,
            QString::fromStdString(activeProfile) + " copy", &ok);
        if (!ok || name.trimmed().isEmpty()) return;
        std::string error;
        if (!profileStore.duplicate(activeProfile,
                                    name.trimmed().toStdString(),
                                    error)) {
            profileFail(error);
            return;
        }
        refreshProfiles();
        setStatus("Profile \"" +
                      QString::fromStdString(activeProfile) +
                      "\" duplicated as \"" + name.trimmed() +
                      "\". The copy is in the profile list.",
                  false, true);
    });
    QObject::connect(profileButtons[4], &QPushButton::clicked, [&] {
        auto answer = QMessageBox::question(
            &window, "Delete profile",
            "Permanently delete profile \"" +
                QString::fromStdString(activeProfile) +
                "\"? This cannot be undone.",
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (answer != QMessageBox::Yes) return;
        std::string error;
        std::string gone = activeProfile;
        if (!profileStore.remove(gone, error)) {
            profileFail(error);
            return;
        }
        activeProfile = profileStore.defaultProfile();
        if (activeProfile.empty()) activeProfile = "Default";
        persistActiveProfile();
        refreshProfiles();
        setStatus(QString("Profile \"%1\" deleted.")
                      .arg(QString::fromStdString(gone)), false, true);
        refreshRows();
    });
    QObject::connect(profileButtons[5], &QPushButton::clicked, [&] {
        QString path = QFileDialog::getOpenFileName(
            &window, "Import profile", QString(),
            "N/RGB profile (*.json);;All files (*)");
        if (path.isEmpty()) return;
        std::string imported, error;
        if (!profileStore.importProfile(
                std::filesystem::path(path.toStdString()), false,
                imported, error)) {
            profileFail(error);
            return;
        }
        refreshProfiles();
        setStatus(QString("Profile \"%1\" imported. Select it from "
                          "the profile list to load it.")
                      .arg(QString::fromStdString(imported)),
                  false, true);
    });
    QObject::connect(profileButtons[6], &QPushButton::clicked, [&] {
        QString path = QFileDialog::getSaveFileName(
            &window, "Export profile",
            QString::fromStdString(activeProfile) + ".json",
            "N/RGB profile (*.json);;All files (*)");
        if (path.isEmpty()) return;
        std::string error;
        if (!profileStore.exportProfile(
                activeProfile,
                std::filesystem::path(path.toStdString()), error)) {
            profileFail(error);
            return;
        }
        setStatus(QString("Profile \"%1\" exported.")
                      .arg(QString::fromStdString(activeProfile)),
                  false, true);
    });
    QObject::connect(profileButtons[7], &QPushButton::clicked, [&] {
        std::string error;
        if (!profileStore.setDefault(activeProfile, error)) {
            profileFail(error);
            return;
        }
        refreshProfiles();
        setStatus(QString("\"%1\" is now the default profile.")
                      .arg(QString::fromStdString(activeProfile)),
                  false, true);
    });
    QObject::connect(checkAgainBtn, &QPushButton::clicked, [&] {
        checkAgainBtn->setEnabled(false);
        checkAgainBtn->setText("Checking...");
        setStatus("Checking connected devices again...");
        QCoreApplication::processEvents();
        core.scanAndProbe();
        checkAgainBtn->setEnabled(true);
        checkAgainBtn->setText("Check again");
        if (core.halted()) {
            setStatus("Checked again. Control is still stopped for "
                      "motherboard safety; reset it when the issue is "
                      "fixed. Nothing was sent.", true, true);
        } else if (core.safeMode()) {
            bool cleared = core.selection.checkAgain(
                core.moboId, OwnershipEvidence::UnknownOwnership);
            setStatus(cleared
                          ? "Checked again. Safe mode cleared; tick a "
                            "device yourself to continue."
                          : "Checked again. Still in safe mode "
                            "(ownership conflict or unknown), so no "
                            "commands will be sent.",
                      !cleared, true);
        } else if (core.ownership.hasConflict(core.moboId)) {
            setStatus("Checked again. A lighting conflict is still "
                      "recorded. N/RGB will not fight it for control.",
                      true, true);
        } else if (!core.controllerPresent) {
            setStatus("Checked again. Motherboard RGB controller not "
                      "detected; no commands will be sent.", true, true);
        } else if (!core.headersDetected) {
            setStatus("Checked again. The controller reply could not "
                      "be verified; headers stay hidden.", true, true);
        } else {
            setStatus(QString("Checked again. Controller detected "
                              "with %1 ARGB header%2.")
                          .arg(core.probe.argbChannels)
                          .arg(core.probe.argbChannels == 1 ? "" : "s"),
                      false, true);
        }
        refreshRows();
    });
    QObject::connect(selectAll, &QCheckBox::clicked, [&](bool) {
        auto selectable = selectableChannels();
        if (selectable.empty()) {
            setStatus("Nothing can be selected right now.", true);
            refreshRows();
            return;
        }
        bool allOn = true;
        for (const auto& key : selectable)
            if (!core.selectedChannels.count(key)) allOn = false;
        if (allOn) {
            std::set<std::string> applied;
            for (const auto& key : core.selectedChannels)
                if (core.appliedChannels.count(key)) applied.insert(key);
            core.selectedChannels.clear();
            if (!applied.empty() &&
                core.selection.isActive(core.moboId) &&
                core.controllerUsable() && !core.halted() &&
                !core.safeMode()) {
                if (restoreChannels(applied, "All devices deselected"))
                    core.controlActive = false;
            } else {
                setStatus("All devices deselected. Nothing had been "
                          "sent, so no restore was needed.");
                core.controlActive = false;
            }
            refreshRows();
            return;
        }
        core.selectedChannels = selectable;
        if (!effectsEnabled) {
            setStatus("All supported devices selected. Effects are "
                      "paused, so nothing was sent yet.");
            refreshRows();
        } else applyToSelected();
    });
    QObject::connect(effectBox, &QComboBox::currentIndexChanged,
                     [&](int) {
                         if (!core.selectedChannels.empty() &&
                             effectsEnabled)
                             applyToSelected();
                         else {
                             core.settings.effect =
                                 effectBox->currentData()
                                     .toString().toStdString();
                             setStatus("Effect: " +
                                       QString::fromStdString(effectLabel(
                                           core.settings.effect)) +
                                       (core.selectedChannels.empty()
                                            ? ". Tick a device to apply it."
                                            : ". Effects are paused."));
                         }
                     });
    QObject::connect(brightness, &QSlider::valueChanged,
                     [&](int) { scheduleApply(); });
    QObject::connect(speed, &QSlider::valueChanged,
                     [&](int) { scheduleApply(); });
    rainbow->onChange = [&] {
        colorIsWhite = false;
        hasCustomColour = false;
        scheduleApply();
    };
    auto pickPreset = [&](QPushButton* swatch) {
        colorIsWhite = false;
        hasCustomColour = false;
        rainbow->setHue(swatch->property("hue").toDouble());
        updateColourPreview();
        if (!core.selectedChannels.empty() && effectsEnabled)
            applyToSelected();
        else
            setStatus("Colour preset: " +
                      swatch->property("presetName").toString() +
                      " (" + colourHex->text() +
                      "). Tick a device to apply it to the selected "
                      "channels / devices.");
    };
    for (auto* swatch : presetButtons)
        QObject::connect(swatch, &QPushButton::clicked,
                         [&, swatch] { pickPreset(swatch); });
    QObject::connect(colourHex, &QLineEdit::returnPressed, [&] {
        QString text = colourHex->text().trimmed();
        static const QRegularExpression hexRe(
            "^#?[0-9A-Fa-f]{6}$");
        if (!hexRe.match(text).hasMatch()) {
            setStatus("Invalid HEX colour. Use #RRGGBB, for example "
                      "#8000FF. Nothing was sent.", true);
            return;  // keep focus so the value can be corrected
        }
        if (!text.startsWith('#')) text = "#" + text;
        QColor c(text);
        colorIsWhite = c.red() == 255 && c.green() == 255 &&
                       c.blue() == 255;
        hasCustomColour = !colorIsWhite;
        customColour = {(uint8_t)c.red(), (uint8_t)c.green(),
                        (uint8_t)c.blue()};
        if (!colorIsWhite && c.hsvHueF() >= 0)
            rainbow->setHue(c.hsvHueF());
        colourHex->setText(text.toUpper());
        updateColourPreview();
        if (!core.selectedChannels.empty() && effectsEnabled)
            applyToSelected();
        else
            setStatus("Colour: " + text.toUpper() +
                      ". Tick a device to apply it to the selected "
                      "channels / devices.");
    });
    QObject::connect(whiteBtn, &QPushButton::clicked, [&] {
        colorIsWhite = true;
        hasCustomColour = false;
        updateColourPreview();
        if (!core.selectedChannels.empty() && effectsEnabled)
            applyToSelected();
        else
            setStatus("Colour: white. Tick a device to apply it.");
    });
    // Restore the active profile look on start (no ticks, no sends).
    if (appSettings.automaticProfileLoading) {
        Profile prof;
        std::string error;
        bool recovered = false;
        if (profileStore.load(activeProfile, prof, error, recovered))
            applyProfileLook(prof);
    }
    refreshProfiles();
    updateColourPreview();
    setStatus(!appSettings.automaticDetection
                  ? "Automatic detection is off. Press Check again to "
                    "detect devices now."
                  : core.controllerPresent
                        ? "Select a device, then choose an effect. "
                          "Lighting is not verified yet."
                        : "Motherboard RGB controller not detected. "
                          "No commands will be sent.");
    addLog(core.controllerPresent ? "INFO" : "WARN", statusLine->text());
    refreshRows();

    // Keyboard access: Ctrl+1/2/3 pages, F5 Check again, Ctrl+Q
    // quit (through the normal close/tray rules), Ctrl+Left/Right
    // cycles colour presets. Sliders/toggles keep native Tab and
    // arrow-key behaviour when focused.
    for (int i = 0; i < 3; ++i) {
        auto* shortcut = new QShortcut(
            QKeySequence(QString("Ctrl+%1").arg(i + 1)), &window);
        QObject::connect(shortcut, &QShortcut::activated,
                         [&pages, &navButtons, i] {
                             pages->setCurrentIndex(i);
                             for (int j = 0; j < 3; ++j)
                                 navButtons[j]->setChecked(j == i);
                         });
    }
    QObject::connect(new QShortcut(QKeySequence("F5"), &window),
                     &QShortcut::activated,
                     [checkAgainBtn] { checkAgainBtn->click(); });
    QObject::connect(new QShortcut(QKeySequence("Ctrl+Q"), &window),
                     &QShortcut::activated,
                     [&window] { window.close(); });
    auto cyclePreset = [&](int dir) {
        if (colourHex->hasFocus()) return;  // keep word navigation
        int current = -1;
        if (!colorIsWhite && !hasCustomColour)
            for (int i = 0; i < (int)presetButtons.size(); ++i)
                if (std::fabs(rainbow->hue() -
                              presetButtons[i]->property("hue")
                                  .toDouble()) < 0.01)
                    current = i;
        int n = (int)presetButtons.size();
        int next = current < 0 ? (dir > 0 ? 0 : n - 1)
                               : (current + dir + n) % n;
        pickPreset(presetButtons[next]);
    };
    QObject::connect(
        new QShortcut(QKeySequence("Ctrl+Right"), &window),
        &QShortcut::activated, [&] { cyclePreset(1); });
    QObject::connect(
        new QShortcut(QKeySequence("Ctrl+Left"), &window),
        &QShortcut::activated, [&] { cyclePreset(-1); });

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
            trayTooltip(core.halted() || core.safeMode()
                            ? TrayState::SafeMode
                            : TrayState::Running,
                        effectsEnabled)));
        if (on) {
            if (!core.selectedChannels.empty()) applyToSelected();
            else {
                setStatus("Effects turned on. Tick a device to apply "
                          "lighting.");
                refreshRows();
            }
        } else {
            applyTimer->stop();
            setStatus("Effects paused. The lights stay as they are "
                      "and changes will not be sent until Effects is "
                      "back on.");
            refreshRows();
        }
    });
    QObject::connect(exitAction, &QAction::triggered, [&] {
        window.quitting = true;
        tray.setIcon(trayIconFor(TrayState::Stopped));
        tray.hide();
        window.close();
        app.quit();
    });
    if (window.trayAvailable) {
        // Do NOT setQuitOnLastWindowClosed(false): hiding to the
        // tray is not a close, and with Background mode off the
        // close button must really quit instead of leaving the
        // app running invisibly in the tray.
        tray.show();
    }

    // Settings toggles: save + registry plan + window behaviour.
    // A persistence or registry failure puts the toggle back and
    // says so - it never looks saved when it is not.
    for (size_t idx = 0; idx < settingToggles.size(); ++idx) {
        auto& [toggle, field] = settingToggles[idx];
        QObject::connect(toggle, &QCheckBox::toggled,
                         [&, field, idx](bool on) {
                             AppSettings before = appSettings;
                             *field(appSettings) = on;
                             normalizeAppSettings(appSettings);
                             auto syncToggles = [&] {
                                 for (auto& [t2, f2] : settingToggles) {
                                     QSignalBlocker block(t2);
                                     t2->setChecked(*f2(appSettings));
                                 }
                                 window.settings = appSettings;
                             };
                             if (idx == 3 && on &&
                                 !appSettings.backgroundMode) {
                                 syncToggles();
                                 settingsStatus->setText(
                                     "Background mode needs Minimize "
                                     "to tray, so it stayed off. Turn "
                                     "on Minimize to tray first.");
                                 addLog("WARN", settingsStatus->text());
                                 return;
                             }
                             std::string err;
                             if (!settingsManager.save(appSettings, err)) {
                                 appSettings = before;
                                 syncToggles();
                                 settingsStatus->setText(
                                     "Settings could not be saved to "
                                     "nrgb-settings.json beside the "
                                     "app, so the change was put back.");
                                 addLog("ERROR", settingsStatus->text());
                                 return;
                             }
                             bool registryRelevant =
                                 idx == 0 ||
                                 (idx == 1 && appSettings.startWithWindows);
                             if (registryRelevant &&
                                 !applyStartWithWindowsPlan(
                                     planStartWithWindows(
                                         appSettings,
                                         QCoreApplication::
                                             applicationFilePath()
                                                 .toStdString()),
                                     err)) {
                                 appSettings = before;
                                 std::string ignored;
                                 settingsManager.save(appSettings, ignored);
                                 syncToggles();
                                 settingsStatus->setText(
                                     "Start with Windows could not be "
                                     "changed in the Windows registry, "
                                     "so the setting was put back.");
                                 addLog("ERROR", settingsStatus->text());
                                 return;
                             }
                             syncToggles();
                             settingsStatus->setText(
                                 "Saved to nrgb-settings.json." +
                                 QString(idx >= 4
                                             ? " This applies from the "
                                               "next start; Check again "
                                               "always works."
                                             : ""));
                             addLog("INFO", settingsStatus->text());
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
