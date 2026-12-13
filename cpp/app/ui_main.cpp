// N/RGB — Qt Widgets UI, Dawood ke index.html design par poora naya.
// Design tokens exact: bg #0A0F1F, surface #111834, line #2A2F5A,
// text #E7E9F4, muted #8890B0, accent #8B5CF6, radius 14, sidebar 220.
// Pages: Home / Sync Center / Lighting Studio / Compatibility /
// Settings / About. Purani UI khatam hai; core wiring (detection,
// selection safety gate, apply, profiles, settings, tray) wahi hai jo
// pehle thi — safety gate bypass nahi hota, unsupported/detected-only
// hardware ko kabhi command nahi jata. RAM detected only hai, control
// pending hai. Version 0.14.0.
#include "urgb/aura_driver.hpp"
#include "urgb/detection.hpp"
#include "urgb/device_database.hpp"
#include "urgb/logger.hpp"
#include "urgb/profiles.hpp"
#include "urgb/app_settings.hpp"
#include "urgb/backend_registry.hpp"
#include "urgb/ram_backend.hpp"
#include "urgb/selection.hpp"
#include "urgb/tray.hpp"
#include "urgb/ui_model.hpp"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QColorDialog>
#include <QComboBox>
#include <QCoreApplication>
#include <QEasingCurve>
#include <QElapsedTimer>
#include <QEnterEvent>
#include <QEvent>
#include <QFileDialog>
#include <QFrame>
#include <QGraphicsOpacityEffect>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMainWindow>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPropertyAnimation>
#include <QPushButton>
#include <QRegularExpression>
#include <QResizeEvent>
#include <QScreen>
#include <QScrollArea>
#include <QShortcut>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>
#include <QStackedWidget>
#include <QStringList>
#include <QStyle>
#include <QSystemTrayIcon>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <utility>
#include <vector>

using namespace urgb;

namespace {

// ---- Design tokens (index.html :root, exact) -------------------------
// --bg:#0A0F1F  --surface:#111834  --line:#2A2F5A  --text:#E7E9F4
// --muted:#8890B0  --accent:#8B5CF6  --radius:14px
const char* kStyle = R"(
* { font-family: Geist, "Segoe UI", system-ui, sans-serif; font-size: 14px; }
QMainWindow, QWidget#root { background: #0A0F1F; }
QWidget { color: #E7E9F4; }
QLabel { color: #E7E9F4; background: transparent; }
QLabel#muted { color: #8890B0; font-size: 12px; }
QLabel#mono { color: #8890B0; font-size: 12px;
    font-family: "Geist Mono", Consolas, monospace; }
QLabel#h1 { font-size: 28px; font-weight: 700; color: #E7E9F4; }
QLabel#brand { font-size: 30px; font-weight: 800; font-style: italic; color: #E7E9F4; }
QLabel#cardTitle { font-size: 15px; font-weight: 500; color: #E7E9F4; }
QLabel#panelTitle { font-size: 17px; font-weight: 600; color: #E7E9F4; }
QLabel#fieldLabel { color: #8890B0; font-size: 12px; }
QLabel#tag { color: #8890B0; font-size: 11px; border: 1px solid #2A2F5A;
    border-radius: 999px; padding: 3px 8px; }
QLabel#tagOk { color: #34D399; font-size: 11px;
    border: 1px solid rgba(52,211,153,0.3); border-radius: 999px;
    padding: 3px 8px; }
QFrame#card, QFrame#panel, QFrame#stripCard, QFrame#listCard {
    background: #111834; border: 1px solid #2A2F5A; border-radius: 14px; }
QFrame#cardDisabled { background: #0D1226; border: 1px solid #2A2F5A;
    border-radius: 14px; }
QFrame#cardDisabled QLabel { color: #6E748C; }
QFrame#card:hover { border-color: rgba(139,92,246,0.65); }
QFrame#sideFoot { border: 1px solid #2A2F5A; border-radius: 12px;
    background: transparent; }
QFrame#masterPill { background: #111834; border: 1px solid #2A2F5A;
    border-radius: 999px; }
QWidget#sidebar { background: #0A0F1F; border-right: 1px solid #2A2F5A; }
QPushButton#nav { background: transparent; border: 1px solid transparent;
    border-radius: 10px; color: #8890B0; text-align: left;
    padding: 9px 12px; font-size: 14px; }
QPushButton#nav:hover { background: rgba(255,255,255,0.03); color: #E7E9F4; }
QPushButton#nav:checked { color: #FFFFFF; font-weight: 600;
    background: qlineargradient(x1:0, y1:0, x2:1, y2:0,
        stop:0 #7C3AED, stop:1 #A855F7); }
QPushButton#nav:focus { border: 1px solid #8B5CF6; }
QComboBox { background: #0A0F1F; color: #E7E9F4;
    border: 1px solid #2A2F5A; border-radius: 10px; padding: 10px 12px;
    min-height: 18px; }
QComboBox:hover { border-color: #8B5CF6; }
QComboBox:focus { border-color: #8B5CF6; }
QComboBox::drop-down { border: 0; width: 24px; }
QComboBox QAbstractItemView { background: #111834; color: #E7E9F4;
    selection-background-color: rgba(139,92,246,0.25);
    border: 1px solid #2A2F5A; border-radius: 10px; }
QSlider::groove:horizontal { height: 6px; border-radius: 3px;
    background: #2A2F5A; }
QSlider::sub-page:horizontal { height: 6px; border-radius: 3px;
    background: #8B5CF6; }
QSlider::handle:horizontal { width: 16px; height: 16px; margin: -5px 0;
    border-radius: 8px; background: #E7E9F4; border: 3px solid #8B5CF6; }
QSlider::handle:horizontal:hover { width: 18px; height: 18px;
    margin: -6px 0; border-radius: 9px; }
QSlider:focus { border: 1px solid #8B5CF6; border-radius: 8px; }
QCheckBox { color: #E7E9F4; spacing: 8px; font-size: 13px;
    background: transparent; }
QCheckBox::indicator { width: 17px; height: 17px; border-radius: 5px;
    border: 1px solid #2A2F5A; background: #0A0F1F; }
QCheckBox::indicator:hover { border-color: #8B5CF6; }
QCheckBox::indicator:checked { background: #8B5CF6;
    border-color: #8B5CF6; }
QCheckBox::indicator:indeterminate { background: rgba(139,92,246,0.45);
    border-color: #8B5CF6; }
QCheckBox:disabled { color: #6E748C; }
QSpinBox { background: #0A0F1F; color: #E7E9F4;
    border: 1px solid #2A2F5A; border-radius: 8px; padding: 4px 6px;
    font-size: 12px; }
QSpinBox:hover, QSpinBox:focus { border-color: #8B5CF6; }
QSpinBox:disabled { color: #6E748C; }
QListWidget { background: #111834; color: #E7E9F4;
    border: 1px solid #2A2F5A; border-radius: 14px; font-size: 12px; }
QScrollArea { background: transparent; border: 0; }
QScrollArea > QWidget > QWidget { background: transparent; }
QScrollBar:vertical { background: transparent; width: 8px; }
QScrollBar::handle:vertical { background: #2A2F5A; border-radius: 4px; }
QScrollBar::handle:vertical:hover { background: #8B5CF6; }
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }
QPushButton { background: #111834; color: #E7E9F4;
    border: 1px solid #2A2F5A; border-radius: 10px; padding: 8px 12px; }
QPushButton:hover { border-color: #8B5CF6; }
QPushButton:pressed { background: #0A0F1F; }
QPushButton:disabled { color: #6E748C; background: #0D1226; }
QPushButton#apply { color: #FFFFFF; border: 0;
    border-radius: 10px; padding: 11px; font-weight: 600;
    background: qlineargradient(x1:0, y1:0, x2:1, y2:0,
        stop:0 #7C3AED, stop:1 #A855F7); }
QPushButton#apply:hover { background: qlineargradient(x1:0, y1:0, x2:1,
    y2:0, stop:0 #8B5CF6, stop:1 #C084FC); }
QPushButton#apply:pressed { background: #7C4DEB; }
QPushButton#apply:focus { border: 2px solid #E7E9F4; }
QLineEdit { background: #0A0F1F; color: #E7E9F4;
    border: 1px solid #2A2F5A; border-radius: 10px; padding: 8px 10px;
    font-family: "Geist Mono", Consolas, monospace; font-size: 12px; }
QLineEdit:hover, QLineEdit:focus { border-color: #8B5CF6; }
QToolTip { background: #111834; color: #E7E9F4;
    border: 1px solid #2A2F5A; padding: 6px; }
)";

// Toggle: design 38x22, knob 16, travel 16. Knob smooth slide karta hai
// (chhota QTimer sirf animation ke doran), hover par track halka hota hai.
class ToggleSwitch : public QCheckBox {
public:
    explicit ToggleSwitch(QWidget* parent = nullptr) : QCheckBox(parent) {
        setFixedSize(38, 22);
        setCursor(Qt::PointingHandCursor);
        animTimer_.setInterval(16);
        QObject::connect(&animTimer_, &QTimer::timeout, this, [this] {
            double target = isChecked() ? 1.0 : 0.0;
            double step = 0.14;  // ~0.2s ease-out-ish slide
            if (knob_ < target) knob_ = std::min(target, knob_ + step);
            else knob_ = std::max(target, knob_ - step);
            if (knob_ == target) animTimer_.stop();
            update();
        });
    }
protected:
    void checkStateSet() override {
        QCheckBox::checkStateSet();
        animTimer_.start();
        update();
    }
    void enterEvent(QEnterEvent* e) override {
        hover_ = true; update(); QCheckBox::enterEvent(e);
    }
    void leaveEvent(QEvent* e) override {
        hover_ = false; update(); QCheckBox::leaveEvent(e);
    }
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        QColor off("#2A2F5A"), on("#8B5CF6");
        if (!isEnabled()) { off = QColor("#161C36"); on = QColor("#3A3358"); }
        else if (hover_) { off = QColor("#27315C"); on = QColor("#9D74F8"); }
        QColor track = QColor(
            (int)(off.red() + (on.red() - off.red()) * knob_),
            (int)(off.green() + (on.green() - off.green()) * knob_),
            (int)(off.blue() + (on.blue() - off.blue()) * knob_));
        p.setBrush(track);
        p.setPen(hasFocus() ? QPen(QColor("#8B5CF6"), 2) : Qt::NoPen);
        p.drawRoundedRect(rect().adjusted(1, 1, -1, -1), 11, 11);
        p.setPen(Qt::NoPen);
        p.setBrush(isEnabled() ? QColor("#E7E9F4") : QColor("#8890B0"));
        double x = 3 + knob_ * 16;
        p.drawEllipse(QRectF(x, 3, 16, 16));
    }
private:
    double knob_ = 0.0;
    bool hover_ = false;
    QTimer animTimer_;
};

// Live preview strip: 36 LEDs, design wala LED engine (rainbow / static /
// breathing / cycle / comet / strobe), brightness + speed ke saath.
// Master off par strip dim ho jati hai. Sirf preview hai — kuch send
// nahi hota. Ek shared ~60fps QTimer dono strips ko advance karta hai.
class LedStrip : public QWidget {
public:
    explicit LedStrip(QWidget* parent = nullptr) : QWidget(parent) {
        setFixedHeight(44);
        setToolTip("Live preview of the chosen effect. "
                   "Preview only - nothing is sent.");
    }
    void setEffect(const QString& key) { effect_ = key; }
    void setColor(const QColor& c) { color_ = c; }
    void setBrightness(int v) { brightness_ = std::clamp(v, 0, 100); }
    void setSpeed(int v) { speed_ = std::clamp(v, 1, 100); }
    void setMaster(bool on) { master_ = on; }
    void advance(double dt) {
        t_ += dt * (0.2 + speed_ / 25.0);
        update();
    }
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const int n = 36;
        const double led = 18.0;
        double step = (width() - led) / (n - 1);
        double b = (master_ ? brightness_ / 100.0
                            : brightness_ / 100.0 * 0.06);
        for (int i = 0; i < n; ++i) {
            QColor c = color_;
            double k = 1.0;
            if (effect_ == "rainbow")
                c = QColor::fromHslF(
                    std::fmod(i * 10 + t_ * 60, 360.0) / 360.0, 0.85, 0.58);
            else if (effect_ == "cycle")
                c = QColor::fromHslF(
                    std::fmod(t_ * 40, 360.0) / 360.0, 0.85, 0.58);
            else if (effect_ == "breathing")
                k = 0.15 + 0.85 * (0.5 + 0.5 * std::sin(t_ * 2));
            else if (effect_ == "comet") {
                double head = std::fmod(t_ * 12, (double)n);
                double d = std::fmod(head - i + n, (double)n);
                k = d < 8 ? std::pow(1 - d / 8, 2) : 0.04;
            } else if (effect_ == "strobe")
                k = std::sin(t_ * 10) > 0.6 ? 1.0 : 0.03;
            double m = b * k;
            QRectF r(i * step, 4, led, led);
            if (m > 0.05) {  // glow + soft reflection below the LED
                QColor glow = c;
                glow.setAlphaF(0.40 * m);
                p.setPen(Qt::NoPen);
                p.setBrush(glow);
                p.drawRoundedRect(r.adjusted(-3, -3, 3, 3), 6, 6);
                QColor refl = c;
                refl.setAlphaF(0.22 * m);
                p.setBrush(refl);
                p.drawRoundedRect(QRectF(r.x(), r.bottom() + 5, led, 8),
                                  4, 4);
            }
            QColor led((int)(c.red() * m), (int)(c.green() * m),
                       (int)(c.blue() * m));
            if (m < 0.02) led = QColor("#141A33");
            p.setPen(Qt::NoPen);
            p.setBrush(led);
            p.drawRoundedRect(r, 5, 5);
        }
    }
private:
    QString effect_ = "rainbow";
    QColor color_ = QColor("#8B5CF6");
    int brightness_ = 80;
    int speed_ = 50;
    bool master_ = true;
    double t_ = 0.0;
};

// Purple sine-wave ribbon layer (sidebar bottom, v0 design).
class WaveLayer : public QWidget {
public:
    explicit WaveLayer(QWidget* parent = nullptr) : QWidget(parent) {
        setFixedHeight(96);
    }
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        QPainterPath clip;
        clip.addRoundedRect(rect().adjusted(0, 0, -1, -1), 12, 12);
        p.setClipPath(clip);
        p.fillRect(rect(), QColor("#0D0A24"));
        double mid = height() / 2.0;
        for (int k = 0; k < 14; ++k) {
            double off = (k - 7) * 1.6;
            double amp = 22 + 6 * std::sin(k * 0.7);
            double bright = 0.35 + 0.65 * std::sin(3.14159265 * k / 13);
            QColor c(192, 132, 252);
            c.setAlphaF(bright);
            p.setPen(QPen(c, 1.6));
            QPolygonF pts;
            for (int i = 0; i <= 60; ++i) {
                double x = width() * i / 60.0;
                double y = mid + off + amp * std::sin(
                    i / 60.0 * 3.14159265 * 2.2 + k * 0.35);
                pts << QPointF(x, y);
            }
            p.drawPolyline(pts);
        }
        p.setClipping(false);
        p.setPen(QColor("#2A2F5A"));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(rect().adjusted(0, 0, -1, -1), 12, 12);
    }
};

// Small purple line icons: wand / layers / sun / gauge / pulse / fan.
QPixmap smallIcon(const QString& kind, const QColor& color) {
    QPixmap pm(20, 20);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    QPen pen(color, 1.6);
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    if (kind == "wand") {
        p.drawLine(QPointF(4, 16), QPointF(14, 6));
        p.drawLine(QPointF(14, 2), QPointF(18, 2));
        p.drawLine(QPointF(16, 0.5), QPointF(16, 3.5));
        p.drawLine(QPointF(17, 8), QPointF(20, 8));
    } else if (kind == "layers") {
        for (double dy : {5.0, 10.0, 15.0}) {
            QPolygonF poly;
            poly << QPointF(2, dy) << QPointF(10, dy - 4)
                 << QPointF(18, dy) << QPointF(10, dy + 4);
            p.drawPolygon(poly);
        }
    } else if (kind == "sun") {
        p.drawEllipse(QPointF(10, 10), 3.6, 3.6);
        for (int i = 0; i < 8; ++i) {
            double a = i * 3.14159265 / 4;
            p.drawLine(QPointF(10 + 6 * std::cos(a), 10 + 6 * std::sin(a)),
                       QPointF(10 + 8.6 * std::cos(a),
                               10 + 8.6 * std::sin(a)));
        }
    } else if (kind == "gauge") {
        p.drawArc(QRectF(2, 2, 16, 16), 0, 180 * 16);
        p.drawLine(QPointF(10, 10), QPointF(15, 5));
        p.setBrush(color);
        p.drawEllipse(QPointF(10, 10), 1.6, 1.6);
    } else if (kind == "pulse") {
        QPolygonF poly;
        poly << QPointF(1, 10) << QPointF(6, 10) << QPointF(9, 4)
             << QPointF(12, 16) << QPointF(14.5, 10) << QPointF(19, 10);
        p.drawPolyline(poly);
    } else {  // fan
        p.drawEllipse(QPointF(10, 10), 2.0, 2.0);
        for (int i = 0; i < 4; ++i) {
            double a = i * 3.14159265 / 2 + 0.5;
            p.drawLine(QPointF(10 + 3 * std::cos(a), 10 + 3 * std::sin(a)),
                       QPointF(10 + 8 * std::cos(a + 0.7),
                               10 + 8 * std::sin(a + 0.7)));
        }
    }
    return pm;
}

// Nav icons, design ke SVG paths ki tarz par stroke style mein:
// 0 Home, 1 Sync Center, 2 Lighting Studio, 3 Compatibility,
// 4 Settings, 5 About.
QPixmap navIcon(int kind, const QColor& color) {
    QPixmap pm(18, 18);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    QPen pen(color, 1.5);
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    if (kind == 0) {  // home
        QPolygonF house;
        house << QPointF(2, 8) << QPointF(9, 2.5) << QPointF(16, 8)
              << QPointF(15, 8) << QPointF(15, 15.5) << QPointF(11, 15.5)
              << QPointF(11, 11) << QPointF(7, 11) << QPointF(7, 15.5)
              << QPointF(3, 15.5) << QPointF(3, 8);
        p.drawPolygon(house);
    } else if (kind == 1) {  // sync arrows
        p.drawArc(QRectF(3, 3, 12, 12), 40 * 16, 230 * 16);
        p.drawArc(QRectF(3, 3, 12, 12), 220 * 16, 230 * 16);
        p.drawLine(QPointF(15, 2.5), QPointF(15, 6));
        p.drawLine(QPointF(15, 6), QPointF(11.5, 6));
        p.drawLine(QPointF(3, 15.5), QPointF(3, 12));
        p.drawLine(QPointF(3, 12), QPointF(6.5, 12));
    } else if (kind == 2) {  // bulb
        p.drawEllipse(QRectF(4.5, 2, 9, 9));
        p.drawLine(QPointF(7, 13.5), QPointF(11, 13.5));
        p.drawLine(QPointF(7.5, 16), QPointF(10.5, 16));
    } else if (kind == 3) {  // shield + check
        QPolygonF shield;
        shield << QPointF(9, 2) << QPointF(15, 4.5) << QPointF(15, 9)
               << QPointF(9, 16) << QPointF(3, 9) << QPointF(3, 4.5);
        p.drawPolygon(shield);
        p.drawLine(QPointF(6.5, 9), QPointF(8.5, 11));
        p.drawLine(QPointF(8.5, 11), QPointF(12, 7));
    } else if (kind == 4) {  // gear
        for (int i = 0; i < 8; ++i) {
            double a = 3.14159265 * i / 4;
            p.drawLine(QPointF(9 + 5.2 * std::cos(a), 9 + 5.2 * std::sin(a)),
                       QPointF(9 + 7.4 * std::cos(a), 9 + 7.4 * std::sin(a)));
        }
        p.drawEllipse(QPointF(9, 9), 4.6, 4.6);
        p.drawEllipse(QPointF(9, 9), 1.8, 1.8);
    } else {  // info
        p.drawEllipse(QPointF(9, 9), 7, 7);
        p.setBrush(color);
        p.setPen(Qt::NoPen);
        p.drawEllipse(QPointF(9, 5.8), 1.1, 1.1);
        p.setPen(pen);
        p.drawLine(QPointF(9, 8.5), QPointF(9, 12.5));
    }
    return pm;
}

// Device card icons (design icons): motherboard chip, ARGB lines,
// RAM stick, peripherals keyboard.
QPixmap deviceIcon(const QString& kind, const QColor& color) {
    QPixmap pm(26, 26);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.scale(26.0 / 18.0, 26.0 / 18.0);
    QPen pen(color, 1.3);
    pen.setCapStyle(Qt::RoundCap);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    if (kind == "motherboard") {
        p.drawRoundedRect(QRectF(4, 4, 10, 10), 2, 2);
        p.drawRoundedRect(QRectF(7, 7, 4, 4), 1, 1);
        for (double o : {6.5, 9.0, 11.5}) {
            p.drawLine(QPointF(o, 1.5), QPointF(o, 4));
            p.drawLine(QPointF(o, 14), QPointF(o, 16.5));
            p.drawLine(QPointF(1.5, o), QPointF(4, o));
            p.drawLine(QPointF(14, o), QPointF(16.5, o));
        }
    } else if (kind == "argb") {
        for (double y : {4.5, 9.0, 13.5}) {
            p.drawLine(QPointF(5, y), QPointF(16, y));
            p.setBrush(color);
            p.drawEllipse(QPointF(3, y), 1.2, 1.2);
            p.setBrush(Qt::NoBrush);
        }
    } else if (kind == "ram") {
        p.drawRoundedRect(QRectF(1.5, 5, 15, 7), 1, 1);
        for (double x : {5.0, 8.0, 11.0, 14.0}) {
            p.drawLine(QPointF(x, 7.5), QPointF(x, 9.5));
            p.drawLine(QPointF(x, 12), QPointF(x, 14.5));
        }
    } else {  // peripherals: keyboard
        p.drawRoundedRect(QRectF(1.5, 4.5, 15, 9), 2, 2);
        p.setBrush(color);
        p.setPen(Qt::NoPen);
        for (double x : {4.5, 7.5, 10.5, 13.5})
            p.drawEllipse(QPointF(x, 7.5), 0.9, 0.9);
        p.drawRoundedRect(QRectF(5.5, 10.5, 7, 1.6), 0.8, 0.8);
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
        // Responsive auto-scaling: stylesheet (fonts, padding, radii)
        // window ke saath scale hoti hai, design size 1280x820 par
        // exact values (sidebar 220, radius 14) rehte hain.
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
            sidebarWidget->setFixedWidth((int)std::lround(220 * scale));
    }
    double lastScale_ = 1.0;
    void changeEvent(QEvent* e) override {
        QMainWindow::changeEvent(e);
        if (e->type() == QEvent::WindowStateChange && isMinimized() &&
            onMinimize(settings, trayAvailable) ==
                TrayWindowAction::HideToTray) {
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
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#8B5CF6"));
    p.drawRoundedRect(QRectF(6, 6, 52, 52), 14, 14);
    p.setPen(QColor("#0A0F1F"));
    QFont f = p.font();
    f.setBold(true);
    f.setPixelSize(30);
    p.setFont(f);
    p.drawText(QRectF(6, 6, 52, 52), Qt::AlignCenter, "N");
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(trayStateColorHex(state)));
    p.drawEllipse(QPointF(50, 50), 10, 10);
    return QIcon(pm);
}

std::string effectLabel(const std::string& name) {
    if (name == "off") return "Off (lights off)";
    if (name == "direct") return "Direct (per-LED)";
    if (name == "spectrum-cycle") return "Color Cycle";
    if (name == "chase") return "Comet";
    if (name == "flashing") return "Strobe";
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
// Core effect -> preview strip effect (design ke 6 modes).
QString previewKeyFor(const std::string& coreEffect) {
    if (coreEffect == "static" || coreEffect == "direct") return "static";
    if (coreEffect == "breathing" ||
        coreEffect == "spectrum-breathing") return "breathing";
    if (coreEffect == "spectrum-cycle") return "cycle";
    if (coreEffect == "chase" || coreEffect == "chase-fade" ||
        coreEffect == "spectrum-chase" ||
        coreEffect == "spectrum-chase-fade" ||
        coreEffect == "chase-rainbow") return "comet";
    if (coreEffect == "flashing" ||
        coreEffect == "random-flicker") return "strobe";
    return "rainbow";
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
    bool urdu = has(" nahi") || has(" hai") || has(" karo") ||
                has(" gaya") || has(" mein");
    if (!urdu && !raw.empty()) return raw;
    return "The action failed. Nothing was sent.";
}

// Layout recursively saaf karo; widgets deleteLater se jate hain taake
// signal bhej raha widget refresh ke doran zinda rahe.
void clearLayout(QLayout* layout) {
    while (auto* item = layout->takeAt(0)) {
        if (item->layout()) clearLayout(item->layout());
        if (item->widget()) item->widget()->deleteLater();
        delete item;
    }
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
        settings.brightness = 80;  // design default: Rainbow Wave · 80%
        settings.speed = 50;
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

    // Settings: startup/tray/background OPTIONAL hai, sab default OFF
    // (Dawood ka order). Install honay se kuch khud on nahi hota.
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
    // pasand save kar chuka ho (installer ki pasand barqarar rahe).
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
    // RAM detection read-only hai (SMBIOS); control pending hai,
    // koi SMBus command kabhi nahi jata.
    std::vector<RamModuleInfo> ramModules;
#ifdef _WIN32
    ramModules = detectRamModulesWindows();
#endif

    MainWindow window;
    window.settings = appSettings;
    window.setWindowTitle("N/RGB");
    window.setMinimumSize(960, 600);
    if (QScreen* screen = QGuiApplication::primaryScreen()) {
        QRect avail = screen->availableGeometry();
        double scale = std::min(avail.width() * 0.94 / 1280.0,
                                avail.height() * 0.92 / 820.0);
        int winW = std::max(960, (int)std::lround(1280 * scale));
        int winH = std::max(600, (int)std::lround(820 * scale));
        window.resize(winW, winH);
        window.move(avail.x() + (avail.width() - winW) / 2,
                    avail.y() + (avail.height() - winH) / 2);
    } else {
        window.resize(1280, 820);
    }

    auto* root = new QWidget;
    root->setObjectName("root");
    auto* rootLayout = new QHBoxLayout(root);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    // ---- Sidebar (220, design aside) --------------------------------
    auto* sidebar = new QWidget;
    sidebar->setObjectName("sidebar");
    window.sidebarWidget = sidebar;
    sidebar->setFixedWidth(220);
    auto* sideLayout = new QVBoxLayout(sidebar);
    sideLayout->setContentsMargins(14, 24, 14, 24);
    sideLayout->setSpacing(20);
    auto* brandCol = new QVBoxLayout;
    brandCol->setContentsMargins(10, 0, 10, 0);
    brandCol->setSpacing(0);
    auto* brand = new QLabel(
        "<font color=\"#C084FC\">N</font><font color=\"#8890B0\">/</font>RGB");
    brand->setObjectName("brand");
    auto* tagline = new QLabel("Unified lighting control");
    tagline->setObjectName("muted");
    brandCol->addWidget(brand);
    brandCol->addWidget(tagline);
    sideLayout->addLayout(brandCol);

    auto* pages = new QStackedWidget;
    const char* navNames[] = {"Home", "Sync Center", "Lighting Studio",
                              "Compatibility", "Settings", "About"};
    std::vector<QPushButton*> navButtons;
    auto* navLayout = new QVBoxLayout;
    navLayout->setSpacing(2);
    for (int i = 0; i < 6; ++i) {
        auto* btn = new QPushButton(QString::fromUtf8(navNames[i]));
        btn->setIcon(QIcon(navIcon(i, QColor("#8890B0"))));
        btn->setIconSize(QSize(18, 18));
        btn->setObjectName("nav");
        btn->setCheckable(true);
        btn->setChecked(i == 0);
        btn->setToolTip(QString("Open the %1 page (Ctrl+%2)")
                            .arg(navNames[i]).arg(i + 1));
        btn->setAccessibleName(QString::fromUtf8(navNames[i]));
        navButtons.push_back(btn);
        navLayout->addWidget(btn);
    }
    sideLayout->addLayout(navLayout);
    sideLayout->addStretch();
    sideLayout->addWidget(new WaveLayer);
    auto* sideFoot = new QFrame;
    sideFoot->setObjectName("sideFoot");
    auto* sideFootLayout = new QVBoxLayout(sideFoot);
    sideFootLayout->setContentsMargins(12, 12, 12, 12);
    sideFootLayout->setSpacing(4);
    auto* syncTitle = new QLabel("Sync status");
    syncTitle->setObjectName("muted");
    auto* serviceLabel = new QLabel("0 of 0 supported selected");
    serviceLabel->setStyleSheet("font-size:13px;font-weight:600;");
    auto* detectedLine = new QLabel("RAM + peripherals: detected only");
    detectedLine->setObjectName("muted");
    auto* sideVersion = new QLabel("v0.14.0 \u00b7 test build");
    sideVersion->setObjectName("mono");
    sideFootLayout->addWidget(syncTitle);
    sideFootLayout->addWidget(serviceLabel);
    sideFootLayout->addWidget(detectedLine);
    sideFootLayout->addWidget(sideVersion);
    sideLayout->addWidget(sideFoot);
    rootLayout->addWidget(sidebar);
    rootLayout->addWidget(pages, 1);

    // Page helper: header (h1 + sub) design main jaisa, padding 28/32.
    auto makePage = [&](const QString& title, const QString& sub,
                        QVBoxLayout*& layout) {
        auto* page = new QWidget;
        layout = new QVBoxLayout(page);
        layout->setContentsMargins(32, 28, 32, 28);
        layout->setSpacing(24);
        auto* head = new QHBoxLayout;
        auto* headCol = new QVBoxLayout;
        headCol->setSpacing(2);
        auto* h1 = new QLabel(title);
        h1->setObjectName("h1");
        auto* subLabel = new QLabel(sub);
        subLabel->setObjectName("muted");
        subLabel->setWordWrap(true);
        headCol->addWidget(h1);
        headCol->addWidget(subLabel);
        head->addLayout(headCol);
        head->addStretch();
        layout->addLayout(head);
        pages->addWidget(page);
        return head;
    };
    // Strip card (Home + Studio dono par, design strip-card).
    auto makeStripCard = [&](QVBoxLayout* layout, LedStrip*& strip,
                             QLabel*& label) {
        auto* card = new QFrame;
        card->setObjectName("stripCard");
        auto* cardLayout = new QVBoxLayout(card);
        cardLayout->setContentsMargins(20, 20, 20, 20);
        cardLayout->setSpacing(14);
        auto* head = new QHBoxLayout;
        auto* pulseIcon = new QLabel;
        pulseIcon->setPixmap(smallIcon("pulse", QColor("#8B5CF6")));
        head->addWidget(pulseIcon);
        auto* live = new QLabel("L I V E   L I G H T I N G   P R E V I E W");
        live->setObjectName("muted");
        label = new QLabel("Rainbow Wave");
        label->setObjectName("mono");
        head->addWidget(live);
        head->addStretch();
        head->addWidget(label);
        cardLayout->addLayout(head);
        strip = new LedStrip;
        cardLayout->addWidget(strip);
        layout->addWidget(card);
    };

    // ---- Home / Dashboard -------------------------------------------
    QVBoxLayout* homeLayout = nullptr;
    auto* homeHead = makePage("Dashboard", "Overview of every connected lighting device.\nASUS motherboards only for now - other motherboards coming soon",
                              homeLayout);
    auto* masterPill = new QFrame;
    masterPill->setObjectName("masterPill");
    auto* masterLayout = new QHBoxLayout(masterPill);
    masterLayout->setContentsMargins(14, 8, 14, 8);
    masterLayout->setSpacing(12);
    masterLayout->addWidget(new QLabel("<font color=\"#34D399\">●</font> Lighting enabled"));
    auto* masterToggle = new ToggleSwitch;
    masterToggle->setChecked(true);
    masterToggle->setAccessibleName("Lighting enabled");
    masterToggle->setToolTip("Lighting enabled. Off pauses effects and "
                             "dims the preview; lights stay as they are.");
    masterLayout->addWidget(masterToggle);
    homeHead->addWidget(masterPill, 0, Qt::AlignBottom);

    LedStrip* homeStrip = nullptr;
    QLabel* homeStripLabel = nullptr;
    makeStripCard(homeLayout, homeStrip, homeStripLabel);

    // 4 device cards (design grid). RAM/Peripherals gray + disabled.
    struct DeviceCard {
        QFrame* frame = nullptr;
        QLabel* icon = nullptr;
        ToggleSwitch* toggle = nullptr;
        QLabel* meta = nullptr;
        QLabel* status = nullptr;
        QLabel* detail = nullptr;
        QString kind;
    };
    std::vector<DeviceCard> cards;
    auto* grid = new QGridLayout;
    grid->setSpacing(16);
    const struct { const char* kind; const char* name; } cardDefs[] = {
        {"motherboard", "Motherboard"}, {"argb", "ARGB Headers"},
        {"ram", "RAM"}, {"peripherals", "Peripherals"}};
    for (int i = 0; i < 4; ++i) {
        DeviceCard card;
        card.kind = cardDefs[i].kind;
        card.frame = new QFrame;
        card.frame->setObjectName(i < 2 ? "card" : "cardDisabled");
        auto* cl = new QVBoxLayout(card.frame);
        cl->setContentsMargins(18, 18, 18, 18);
        cl->setSpacing(16);
        auto* top = new QHBoxLayout;
        card.icon = new QLabel;
        card.icon->setFixedSize(28, 28);
        card.icon->setAlignment(Qt::AlignCenter);
        card.icon->setPixmap(deviceIcon(
            card.kind, QColor(i < 2 ? "#8B5CF6" : "#6E748C")));
        top->addWidget(card.icon);
        top->addStretch();
        card.toggle = new ToggleSwitch;
        card.toggle->setAccessibleName(
            QString("Toggle %1 lighting").arg(cardDefs[i].name));
        if (i >= 2) card.toggle->setEnabled(false);
        top->addWidget(card.toggle, 0, Qt::AlignTop);
        cl->addLayout(top);
        auto* nameCol = new QVBoxLayout;
        nameCol->setSpacing(2);
        auto* name = new QLabel(QString::fromUtf8(cardDefs[i].name));
        name->setObjectName("cardTitle");
        card.meta = new QLabel;
        card.meta->setObjectName("muted");
        card.meta->setWordWrap(true);
        nameCol->addWidget(name);
        nameCol->addWidget(card.meta);
        cl->addLayout(nameCol);
        auto* statusRow = new QHBoxLayout;
        card.status = new QLabel;
        card.status->setStyleSheet("font-size:12px;color:#8890B0;");
        card.status->setWordWrap(true);
        card.detail = new QLabel;
        card.detail->setObjectName("mono");
        statusRow->addWidget(card.status, 1);
        statusRow->addWidget(card.detail);
        cl->addLayout(statusRow);
        grid->addWidget(card.frame, 0, i);
        grid->setColumnStretch(i, 1);
        cards.push_back(card);
    }
    homeLayout->addLayout(grid);
    // Dashboard lower panels, exactly as the v0 design: Lighting
    // Studio (left) + Device zones (right). Same live state as the
    // Lighting Studio page; unsupported RAM stays grey/disabled.
    auto* dashRow = new QHBoxLayout;
    dashRow->setSpacing(16);
    auto* dashStudio = new QFrame;
    dashStudio->setObjectName("panel");
    auto* dashStudioLayout = new QVBoxLayout(dashStudio);
    dashStudioLayout->setContentsMargins(20, 20, 20, 20);
    dashStudioLayout->setSpacing(14);
    auto* dashStudioTitleRow = new QHBoxLayout;
    auto* wandIcon = new QLabel;
    wandIcon->setPixmap(smallIcon("wand", QColor("#8B5CF6")));
    dashStudioTitleRow->addWidget(wandIcon);
    auto* dashStudioTitle = new QLabel("Lighting Studio");
    dashStudioTitle->setObjectName("panelTitle");
    dashStudioTitleRow->addWidget(dashStudioTitle);
    dashStudioTitleRow->addStretch();
    dashStudioLayout->addLayout(dashStudioTitleRow);
    dashStudioLayout->addWidget(new QLabel("Effect"));
    auto* dashEffectRow = new QHBoxLayout;
    auto* dashEffectBox = new QComboBox;
    for (const auto& e : std::vector<std::pair<const char*, const char*>>{
             {"Rainbow Wave", "rainbow"}, {"Static", "static"},
             {"Breathing", "breathing"}, {"Color Cycle", "spectrum-cycle"},
             {"Comet", "chase"}, {"Strobe", "flashing"}})
        dashEffectBox->addItem(QString::fromUtf8(e.first),
                               QString::fromUtf8(e.second));
    dashEffectBox->setAccessibleName("Effect");
    dashEffectRow->addWidget(dashEffectBox, 1);
    dashStudioLayout->addLayout(dashEffectRow);
    auto* dashColourRow = new QHBoxLayout;
    dashColourRow->addWidget(new QLabel("Colour"));
    dashColourRow->addStretch();
    auto* colourNote = new QLabel("Used by Static and Breathing");
    colourNote->setObjectName("muted");
    dashColourRow->addWidget(colourNote);
    dashStudioLayout->addLayout(dashColourRow);
    auto* dashSwatchRow = new QHBoxLayout;
    dashSwatchRow->setSpacing(12);
    std::vector<QPushButton*> dashSwatches;
    for (const char* hex : {"#EF4444", "#F97316", "#FACC15", "#22C55E",
                            "#22D3EE", "#3B82F6", "#8B5CF6"}) {
        auto* sw = new QPushButton;
        sw->setFixedSize(28, 28);
        sw->setCursor(Qt::PointingHandCursor);
        sw->setProperty("hex", QString::fromUtf8(hex));
        sw->setStyleSheet(QString("background:%1;border:2px solid "
                                  "transparent;border-radius:16px;")
                              .arg(hex));
        sw->setAccessibleName(QString("Colour %1").arg(hex));
        dashSwatches.push_back(sw);
        dashSwatchRow->addWidget(sw);
    }
    dashSwatchRow->addStretch();
    dashStudioLayout->addLayout(dashSwatchRow);
    auto dashSlider = [&](const QString& text, const QString& icon,
                          int value, int lo, QLabel*& valueLabel) {
        auto* head = new QHBoxLayout;
        auto* iconLabel = new QLabel;
        iconLabel->setPixmap(smallIcon(icon, QColor("#8B5CF6")));
        head->addWidget(iconLabel);
        head->addWidget(new QLabel(text));
        head->addStretch();
        valueLabel = new QLabel(QString("%1%").arg(value));
        valueLabel->setObjectName("mono");
        head->addWidget(valueLabel);
        dashStudioLayout->addLayout(head);
        auto* slider = new QSlider(Qt::Horizontal);
        slider->setRange(lo, 100);
        slider->setValue(value);
        slider->setAccessibleName(text);
        dashStudioLayout->addWidget(slider);
        return slider;
    };
    QLabel* dashBrightnessValue = nullptr;
    QLabel* dashSpeedValue = nullptr;
    QSlider* dashBrightness = dashSlider("Brightness", "sun", 80, 0,
                                         dashBrightnessValue);
    QSlider* dashSpeed = dashSlider("Speed", "gauge", 55, 1,
                                    dashSpeedValue);
    auto* dashApplyBtn = new QPushButton("Apply changes");
    dashApplyBtn->setObjectName("apply");
    dashApplyBtn->setToolTip("Apply to the selected zones only. "
                             "Unsupported devices never receive a command.");
    dashStudioLayout->addWidget(dashApplyBtn);
    dashRow->addWidget(dashStudio, 6);
    auto* dashZones = new QFrame;
    dashZones->setObjectName("panel");
    auto* dashZonesLayout = new QVBoxLayout(dashZones);
    dashZonesLayout->setContentsMargins(20, 20, 20, 20);
    dashZonesLayout->setSpacing(12);
    auto* dashZonesTitleRow = new QHBoxLayout;
    auto* layersIcon = new QLabel;
    layersIcon->setPixmap(smallIcon("layers", QColor("#8B5CF6")));
    dashZonesTitleRow->addWidget(layersIcon);
    auto* dashZonesTitle = new QLabel("Device Zones");
    dashZonesTitle->setObjectName("panelTitle");
    dashZonesTitleRow->addWidget(dashZonesTitle);
    dashZonesTitleRow->addStretch();
    dashZonesLayout->addLayout(dashZonesTitleRow);
    std::vector<QLabel*> dashZoneStatus;
    const struct { const char* name; const char* sub; bool grey;
                   const char* icon; }
        dashZoneDefs[] = {
            {"Motherboard", "Zone 1 \u00b7 onboard RGB", false, "fan"},
            {"ARGB Headers", "Zone 2 \u00b7 headers", false, "argb"},
            {"RAM", "Zone 3 \u00b7 detected only", true, "ram"}};
    for (const auto& z : dashZoneDefs) {
        auto* rowFrame = new QFrame;
        rowFrame->setObjectName(z.grey ? "cardDisabled" : "card");
        auto* row = new QHBoxLayout(rowFrame);
        row->setContentsMargins(16, 12, 16, 12);
        auto* zoneIcon = new QLabel;
        zoneIcon->setFixedSize(36, 36);
        zoneIcon->setAlignment(Qt::AlignCenter);
        zoneIcon->setStyleSheet(
            z.grey ? "background:#141A33;border-radius:10px;"
                   : "background:rgba(139,92,246,0.18);"
                     "border-radius:10px;");
        zoneIcon->setPixmap(
            QString(z.icon) == "fan"
                ? smallIcon("fan",
                            QColor(z.grey ? "#6E748C" : "#8B5CF6"))
                : deviceIcon(z.icon,
                             QColor(z.grey ? "#6E748C" : "#8B5CF6")));
        row->addWidget(zoneIcon);
        auto* col = new QVBoxLayout;
        auto* name = new QLabel(QString::fromUtf8(z.name));
        if (z.grey) name->setStyleSheet("color:#8890B0;");
        auto* sub = new QLabel(QString::fromUtf8(z.sub));
        sub->setObjectName("muted");
        col->addWidget(name);
        col->addWidget(sub);
        row->addLayout(col);
        row->addStretch();
        auto* status = new QLabel(z.grey ? "Detected only" : "Detected");
        status->setStyleSheet(z.grey ? "color:#8890B0;"
                                     : "color:#34D399;");
        dashZoneStatus.push_back(status);
        row->addWidget(status);
        row->addWidget(new QLabel("\u203a"));
        dashZonesLayout->addWidget(rowFrame);
    }
    dashZonesLayout->addStretch();
    dashRow->addWidget(dashZones, 5);
    homeLayout->addLayout(dashRow);
    auto* homeStatusRow = new QHBoxLayout;
    auto* statusLine = new QLabel;
    statusLine->setObjectName("muted");
    statusLine->setWordWrap(true);
    homeStatusRow->addWidget(statusLine, 1);
    auto* checkAgainBtn = new QPushButton("Check again");
    checkAgainBtn->setToolTip("Check again (F5): re-detect devices. "
                              "Read-only - nothing is sent.");
    homeStatusRow->addWidget(checkAgainBtn);
    homeLayout->addLayout(homeStatusRow);
    homeLayout->addStretch();

    // ---- Sync Center --------------------------------------------------
    QVBoxLayout* syncLayout = nullptr;
    makePage("Sync Center", "Keep every device on one effect", syncLayout);
    auto* syncCard = new QFrame;
    syncCard->setObjectName("listCard");
    auto* syncCardLayout = new QVBoxLayout(syncCard);
    syncCardLayout->setContentsMargins(20, 6, 20, 6);
    syncCardLayout->setSpacing(0);
    auto* syncRowsLayout = new QVBoxLayout;
    syncRowsLayout->setSpacing(0);
    syncCardLayout->addLayout(syncRowsLayout);
    syncLayout->addWidget(syncCard);
    auto* safeModeLayout = new QVBoxLayout;
    safeModeLayout->setSpacing(8);
    syncLayout->addLayout(safeModeLayout);
    // Profiles + select all (purani functionality, yahan rehti hai).
    auto* profileCard = new QFrame;
    profileCard->setObjectName("panel");
    auto* profileLayout = new QVBoxLayout(profileCard);
    profileLayout->setContentsMargins(20, 20, 20, 20);
    profileLayout->setSpacing(12);
    auto* profileTitle = new QLabel("Profiles");
    profileTitle->setObjectName("panelTitle");
    profileLayout->addWidget(profileTitle);
    auto* profileRow = new QHBoxLayout;
    auto* profile = new QComboBox;
    profile->setToolTip("Active profile. Choose another profile to "
                        "load it; loading never turns lights off.");
    profile->setAccessibleName("Active profile");
    profileRow->addWidget(profile, 1);
    auto* selectAll = new QCheckBox("Select all (selectable only)");
    selectAll->setToolTip("Select all selectable channels / devices. "
                          "Unsupported devices are never selected.");
    selectAll->setTristate(true);
    profileRow->addWidget(selectAll);
    profileLayout->addLayout(profileRow);
    auto* profileBtnRow = new QHBoxLayout;
    profileBtnRow->setSpacing(8);
    std::vector<QPushButton*> profileButtons;
    for (const char* label : {"Save", "New", "Rename", "Duplicate",
                              "Delete", "Import", "Export",
                              "Set as default"}) {
        auto* b = new QPushButton(QString::fromUtf8(label));
        b->setToolTip(QString("%1 the active profile").arg(label));
        b->setAccessibleName(QString("%1 profile").arg(label));
        profileButtons.push_back(b);
        profileBtnRow->addWidget(b);
    }
    profileBtnRow->addStretch();
    profileLayout->addLayout(profileBtnRow);
    auto* profilePreview = new QLabel;
    profilePreview->setObjectName("muted");
    profilePreview->setWordWrap(true);
    profilePreview->setToolTip("Saved look of the active profile, "
                               "read from its profile file.");
    profileLayout->addWidget(profilePreview);
    syncLayout->addWidget(profileCard);
    syncLayout->addStretch();

    // ---- Lighting Studio ----------------------------------------------
    QVBoxLayout* studioLayout = nullptr;
    makePage("Lighting Studio", "Shape effects across every zone",
             studioLayout);
    LedStrip* studioStrip = nullptr;
    QLabel* studioStripLabel = nullptr;
    makeStripCard(studioLayout, studioStrip, studioStripLabel);
    auto* studioRow = new QHBoxLayout;
    studioRow->setSpacing(16);
    auto* effectPanel = new QFrame;
    effectPanel->setObjectName("panel");
    auto* effectLayout = new QVBoxLayout(effectPanel);
    effectLayout->setContentsMargins(20, 20, 20, 20);
    effectLayout->setSpacing(20);
    auto* effectTitle = new QLabel("Effect");
    effectTitle->setObjectName("panelTitle");
    effectLayout->addWidget(effectTitle);
    auto* modeLabel = new QLabel("Mode");
    modeLabel->setObjectName("fieldLabel");
    effectLayout->addWidget(modeLabel);
    auto* effectBox = new QComboBox;
    // Design ke 6 modes; data core effect naam hai (safety gate wahi).
    const struct { const char* label; const char* core; } effectDefs[] = {
        {"Rainbow Wave", "rainbow"}, {"Static", "static"},
        {"Breathing", "breathing"}, {"Color Cycle", "spectrum-cycle"},
        {"Comet", "chase"}, {"Strobe", "flashing"}};
    for (const auto& e : effectDefs) {
        if (!findAuraEffect(e.core)) continue;  // driver truth only
        effectBox->addItem(QString::fromUtf8(e.label),
                           QString::fromUtf8(e.core));
    }
    effectBox->setToolTip("Choose an effect for the selected zones.");
    effectBox->setAccessibleName("Effect");
    effectLayout->addWidget(effectBox);
    auto* colourLabel = new QLabel("Colour");
    colourLabel->setObjectName("fieldLabel");
    effectLayout->addWidget(colourLabel);
    auto* swatchRow = new QHBoxLayout;
    swatchRow->setSpacing(10);
    std::vector<QPushButton*> swatchButtons;
    for (const char* hex : {"#EF4444", "#F97316", "#FACC15", "#22C55E",
                            "#22D3EE", "#3B82F6", "#8B5CF6"}) {
        auto* swatch = new QPushButton;
        swatch->setFixedSize(28, 28);
        swatch->setCursor(Qt::PointingHandCursor);
        swatch->setProperty("hex", QString::fromUtf8(hex));
        swatch->setToolTip(QString("Colour %1").arg(hex));
        swatch->setAccessibleName(QString("Colour %1").arg(hex));
        swatchButtons.push_back(swatch);
        swatchRow->addWidget(swatch);
    }
    swatchRow->addStretch();
    auto* customBox = new QFrame;
    customBox->setStyleSheet(
        "background:#0A0F1F;border:1px solid #2A2F5A;border-radius:10px;");
    auto* customLayout = new QHBoxLayout(customBox);
    customLayout->setContentsMargins(4, 4, 10, 4);
    customLayout->setSpacing(8);
    auto* colourChip = new QPushButton;
    colourChip->setFixedSize(28, 28);
    colourChip->setCursor(Qt::PointingHandCursor);
    colourChip->setToolTip("Custom colour");
    colourChip->setAccessibleName("Custom colour");
    auto* colourHex = new QLineEdit("#8B5CF6");
    colourHex->setFixedWidth(78);
    colourHex->setMaxLength(7);
    colourHex->setToolTip("HEX colour - type #RRGGBB and press Enter. "
                          "Invalid values are rejected.");
    colourHex->setAccessibleName("HEX colour");
    customLayout->addWidget(colourChip);
    customLayout->addWidget(colourHex);
    swatchRow->addWidget(customBox);
    effectLayout->addLayout(swatchRow);
    auto sliderField = [&](const QString& text, int value, int lo,
                           QLabel*& valueLabel) {
        auto* head = new QHBoxLayout;
        auto* lbl = new QLabel(text);
        lbl->setObjectName("fieldLabel");
        head->addWidget(lbl);
        head->addStretch();
        valueLabel = new QLabel(QString("%1%").arg(value));
        valueLabel->setObjectName("mono");
        head->addWidget(valueLabel);
        effectLayout->addLayout(head);
        auto* slider = new QSlider(Qt::Horizontal);
        slider->setRange(lo, 100);
        slider->setValue(value);
        slider->setToolTip(text + " for the selected zones. Arrow keys "
                                  "adjust when focused.");
        slider->setAccessibleName(text);
        effectLayout->addWidget(slider);
        return slider;
    };
    QLabel* brightnessValue = nullptr;
    QLabel* speedValue = nullptr;
    QSlider* brightness = sliderField("Brightness", 80, 0, brightnessValue);
    QSlider* speed = sliderField("Speed", 50, 1, speedValue);
    auto* applyBtn = new QPushButton("Apply changes");
    applyBtn->setObjectName("apply");
    applyBtn->setToolTip("Apply to the selected zones only. "
                         "Unsupported devices never receive a command.");
    effectLayout->addWidget(applyBtn);
    auto* studioStatus = new QLabel;
    studioStatus->setObjectName("muted");
    studioStatus->setWordWrap(true);
    effectLayout->addWidget(studioStatus);
    effectLayout->addStretch();
    studioRow->addWidget(effectPanel, 6);

    auto* zonesPanel = new QFrame;
    zonesPanel->setObjectName("panel");
    auto* zonesLayout = new QVBoxLayout(zonesPanel);
    zonesLayout->setContentsMargins(20, 20, 20, 20);
    zonesLayout->setSpacing(0);
    auto* zonesTitle = new QLabel("Device Zones");
    zonesTitle->setObjectName("panelTitle");
    zonesLayout->addWidget(zonesTitle);
    auto* zoneRowsLayout = new QVBoxLayout;
    zoneRowsLayout->setSpacing(0);
    zonesLayout->addLayout(zoneRowsLayout);
    zonesLayout->addStretch();
    studioRow->addWidget(zonesPanel, 5);
    studioLayout->addLayout(studioRow);
    studioLayout->addStretch();

    // ---- Compatibility (honest rows, fake supported nahi) -------------
    QVBoxLayout* compatLayout = nullptr;
    makePage("Compatibility", "Detected controllers and protocols",
             compatLayout);
    auto* compatScroll = new QScrollArea;
    compatScroll->setWidgetResizable(true);
    compatScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto* compatHost = new QWidget;
    auto* compatHostLayout = new QVBoxLayout(compatHost);
    compatHostLayout->setContentsMargins(0, 0, 0, 0);
    compatHostLayout->setSpacing(16);
    auto* compatCard = new QFrame;
    compatCard->setObjectName("listCard");
    auto* compatRows = new QVBoxLayout(compatCard);
    compatRows->setContentsMargins(20, 6, 20, 6);
    compatRows->setSpacing(0);
    auto addCompatRow = [&](const QString& name, const QString& note,
                            const QString& tag, bool ok) {
        auto* row = new QHBoxLayout;
        row->setContentsMargins(0, 14, 0, 14);
        row->setSpacing(12);
        auto* col = new QVBoxLayout;
        col->setSpacing(2);
        auto* nameLabel = new QLabel(name);
        nameLabel->setWordWrap(true);
        col->addWidget(nameLabel);
        if (!note.isEmpty()) {
            auto* noteLabel = new QLabel(note);
            noteLabel->setObjectName("muted");
            noteLabel->setWordWrap(true);
            col->addWidget(noteLabel);
        }
        row->addLayout(col, 1);
        auto* tagLabel = new QLabel(tag);
        tagLabel->setObjectName(ok ? "tagOk" : "tag");
        row->addWidget(tagLabel, 0, Qt::AlignVCenter);
        compatRows->addLayout(row);
        auto* line = new QFrame;
        line->setFixedHeight(1);
        line->setStyleSheet("background:#2A2F5A;border:0;");
        compatRows->addWidget(line);
    };
    auto addCompatSection = [&](const QString& text) {
        auto* lbl = new QLabel(text.toUpper());
        lbl->setStyleSheet(
            "color:#8890B0;font-size:11px;font-weight:700;");
        lbl->setContentsMargins(0, 14, 0, 2);
        compatRows->addWidget(lbl);
    };
    addCompatSection("Motherboards");
    addCompatRow("ASUS Aura Sync",
                 "ASUS motherboards only for now. The verified ASUS "
                 "controller is partially supported; colour output is "
                 "still being verified on real hardware.",
                 "Partially supported", true);
    addCompatRow("MSI Mystic Light",
                 "Identified only. No verified control path yet, so "
                 "no command is ever sent.",
                 "Detected only", false);
    addCompatRow("Gigabyte RGB Fusion",
                 "Identified only. No verified control path yet, so "
                 "no command is ever sent.",
                 "Detected only", false);
    addCompatRow("ASRock Polychrome",
                 "Identified only. No verified control path yet, so "
                 "no command is ever sent.",
                 "Detected only", false);
    addCompatRow("Colorful iGame",
                 "No verified controller identification or protocol "
                 "in this project. No command is ever sent.",
                 "Unsupported", false);
    addCompatSection("Peripherals & ecosystems");
    addCompatRow("Corsair iCUE devices",
                 "Compatible through the official iCUE SDK path, "
                 "which depends on iCUE running and owning the "
                 "devices. The SDK is not bundled, so no command is "
                 "sent today.",
                 "Compatible · iCUE dependent", false);
    addCompatRow("Keyboard / Mouse",
                 "Detected only or unsupported depending on the "
                 "device. Lighting control is pending; no command "
                 "is sent.",
                 "Detected only", false);
    addCompatSection("RGB RAM");
    for (const auto& r : ramCompatibilityRows()) {
        QString tag = QString::fromStdString(r.status);
        bool ok = false;
        if (tag == "DETECTED ONLY") tag = "Detected only";
        else if (tag == "UNSUPPORTED") tag = "Unsupported";
        else if (tag == "COMPATIBLE")
            tag = "Compatible · iCUE dependent";
        else if (tag == "VERIFIED") { tag = "Verified"; ok = true; }
        addCompatRow(QString::fromStdString(r.brand) + " — " +
                         QString::fromStdString(r.family),
                     QString::fromStdString(r.note), tag, ok);
    }
    compatHostLayout->addWidget(compatCard);
    auto* compatNote = new QLabel(
        "Identification is not support. Unknown or unverified "
        "hardware never receives a command. 5V ARGB (3-pin) and "
        "12V RGB (4-pin) are never interchanged. No vendor SDK DLL "
        "is bundled.");
    compatNote->setObjectName("muted");
    compatNote->setWordWrap(true);
    compatHostLayout->addWidget(compatNote);
    compatHostLayout->addStretch();
    compatScroll->setWidget(compatHost);
    compatLayout->addWidget(compatScroll, 1);

    // ---- Settings (toggles default OFF jahan order hai) ----------------
    QVBoxLayout* settingsLayout = nullptr;
    makePage("Settings", "App behaviour and startup", settingsLayout);
    auto* settingsCard = new QFrame;
    settingsCard->setObjectName("listCard");
    auto* settingsRows = new QVBoxLayout(settingsCard);
    settingsRows->setContentsMargins(20, 6, 20, 6);
    settingsRows->setSpacing(0);
    std::vector<std::pair<QCheckBox*, std::function<bool*(AppSettings&)>>>
        settingToggles;
    auto addSettingToggle = [&](const QString& label, const QString& note,
                                bool value,
                                std::function<bool*(AppSettings&)> field) {
        auto* row = new QHBoxLayout;
        row->setContentsMargins(0, 14, 0, 14);
        row->setSpacing(12);
        auto* col = new QVBoxLayout;
        col->setSpacing(2);
        col->addWidget(new QLabel(label));
        auto* noteLabel = new QLabel(note);
        noteLabel->setObjectName("muted");
        noteLabel->setWordWrap(true);
        col->addWidget(noteLabel);
        row->addLayout(col, 1);
        auto* toggle = new ToggleSwitch;
        toggle->setChecked(value);
        toggle->setAccessibleName(label);
        row->addWidget(toggle, 0, Qt::AlignVCenter);
        settingsRows->addLayout(row);
        auto* line = new QFrame;
        line->setFixedHeight(1);
        line->setStyleSheet("background:#2A2F5A;border:0;");
        settingsRows->addWidget(line);
        settingToggles.push_back({toggle, field});
        return toggle;
    };
    // Order handler ke indices se bandha hai: 0 startup, 1 start
    // minimized, 2 minimize to tray, 3 background, 4+ detection.
    // Startup / minimize tray / background default OFF hain.
    addSettingToggle("Launch on system startup",
                     "Open N/RGB automatically when Windows starts. "
                     "Off by default.",
                     appSettings.startWithWindows,
                     [](AppSettings& s) { return &s.startWithWindows; });
    addSettingToggle("Start minimized",
                     "Open minimized in the system tray on startup. "
                     "Off by default.",
                     appSettings.startMinimized,
                     [](AppSettings& s) { return &s.startMinimized; });
    addSettingToggle("Minimise to tray",
                     "Minimizing hides the window in the system tray. "
                     "Off by default.",
                     appSettings.minimizeToTray,
                     [](AppSettings& s) { return &s.minimizeToTray; });
    addSettingToggle("Background mode",
                     "Closing the window keeps N/RGB in the tray. "
                     "Exit from the tray menu. Off by default.",
                     appSettings.backgroundMode,
                     [](AppSettings& s) { return &s.backgroundMode; });
    addSettingToggle("Automatic detection",
                     "Detect devices on start. Check again always works.",
                     appSettings.automaticDetection,
                     [](AppSettings& s) { return &s.automaticDetection; });
    addSettingToggle("Automatic profile loading",
                     "Restore the active profile look on start. "
                     "Nothing is sent.",
                     appSettings.automaticProfileLoading,
                     [](AppSettings& s) {
                         return &s.automaticProfileLoading;
                     });
    addSettingToggle("Event-driven detection",
                     "React to device changes at once; Check again "
                     "always works.",
                     appSettings.eventDriven,
                     [](AppSettings& s) { return &s.eventDriven; });
    settingsLayout->addWidget(settingsCard);
    auto* settingsStatus = new QLabel(
        settingsNotice.isEmpty()
            ? "Settings save to nrgb-settings.json beside the app."
            : settingsNotice);
    settingsStatus->setObjectName("muted");
    settingsStatus->setWordWrap(true);
    settingsLayout->addWidget(settingsStatus);
    auto* logTitle = new QLabel("Recent activity");
    logTitle->setObjectName("panelTitle");
    settingsLayout->addWidget(logTitle);
    auto* logList = new QListWidget;
    logList->setMinimumHeight(110);
    settingsLayout->addWidget(logList, 1);

    // ---- About ----------------------------------------------------------
    QVBoxLayout* aboutLayout = nullptr;
    makePage("About", "N/RGB lighting control", aboutLayout);
    auto* aboutCard = new QFrame;
    aboutCard->setObjectName("listCard");
    auto* aboutRows = new QVBoxLayout(aboutCard);
    aboutRows->setContentsMargins(20, 6, 20, 6);
    aboutRows->setSpacing(0);
    BackendCounts compatCounts = backendCounts();
    auto addAboutRow = [&](const QString& name, const QString& value) {
        auto* row = new QHBoxLayout;
        row->setContentsMargins(0, 14, 0, 14);
        row->addWidget(new QLabel(name));
        row->addStretch();
        auto* v = new QLabel(value);
        v->setObjectName("mono");
        v->setWordWrap(true);
        row->addWidget(v);
        aboutRows->addLayout(row);
        auto* line = new QFrame;
        line->setFixedHeight(1);
        line->setStyleSheet("background:#2A2F5A;border:0;");
        aboutRows->addWidget(line);
    };
    addAboutRow("Version", "Version 0.14.0");
    addAboutRow("Owner", "Dawood Musa");
    addAboutRow("License", "GPL-3.0");
    addAboutRow("Source", "GitHub (Musa01)");
    addAboutRow("Backends",
                QString("%1 registered · %2 partially supported · "
                        "%3 detected only · %4 unknown")
                    .arg(compatCounts.total)
                    .arg(compatCounts.partiallySupported)
                    .arg(compatCounts.detectedOnly)
                    .arg(compatCounts.unknown));
    aboutLayout->addWidget(aboutCard);
    auto* aboutText = new QLabel(
        "Lightweight RGB control for Windows. Fully offline — no "
        "account, no telemetry, no advertisements.\n\n"
        "Currently works with ASUS motherboards only. Support for "
        "other motherboards is coming soon. Identification is not "
        "support: unknown or unverified hardware never receives a "
        "command.\n\n"
        "Copyright (C) 2026 Dawood Musa\n\n"
        "Licensed under the GNU General Public License v3.0 "
        "(GPL-3.0). You may use, copy and modify this software, but "
        "you must keep the copyright notice, credit Dawood Musa, "
        "and share any modified version under this same GPL-3.0 "
        "license with its source code available. See the LICENSE "
        "file for full terms.\n\n"
        "This program comes with ABSOLUTELY NO WARRANTY.\n\n"
        "Keyboard: Ctrl+1 to Ctrl+6 pages, F5 check again, "
        "Ctrl+Left/Right colour, Ctrl+Q quit.");
    aboutText->setObjectName("muted");
    aboutText->setWordWrap(true);
    aboutLayout->addWidget(aboutText);
    aboutLayout->addStretch();

    // ---- Shared UI state -------------------------------------------------
    bool masterOn = true;  // master toggle == tray Effects, ek hi halat
    QColor currentColor("#8B5CF6");
    // Profile ka effect design ke 6 modes se bahar ho to core naam
    // yahan rehta hai; dropdown badalte hi override khatam.
    std::string coreEffectOverride;
    auto currentCoreEffect = [&]() -> std::string {
        if (!coreEffectOverride.empty()) return coreEffectOverride;
        return effectBox->currentData().toString().toStdString();
    };
    auto currentColour = [&]() -> RgbColor {
        return {(uint8_t)currentColor.red(),
                (uint8_t)currentColor.green(),
                (uint8_t)currentColor.blue()};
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
        QString style = error ? "color:#F87171;font-size:12px;"
                              : "color:#8890B0;font-size:12px;";
        statusLine->setText(message);
        statusLine->setStyleSheet(style);
        studioStatus->setText(message);
        studioStatus->setStyleSheet(style);
        if (logIt) addLog(error ? "ERROR" : "INFO", message);
    };
    if (!settingsNotice.isEmpty()) addLog("WARN", settingsNotice);
    auto updateColourUI = [&] {
        QString hex = currentColor.name().toUpper();
        if (!colourHex->hasFocus()) colourHex->setText(hex);
        colourChip->setStyleSheet(
            QString("background:%1;border:1px solid #2A2F5A;"
                    "border-radius:8px;padding:0;").arg(hex));
        for (auto* swatch : swatchButtons) {
            QString sHex = swatch->property("hex").toString();
            bool selected = sHex.compare(hex, Qt::CaseInsensitive) == 0;
            swatch->setStyleSheet(
                QString("background:%1;border:2px solid %2;"
                        "border-radius:8px;padding:0;")
                    .arg(sHex, selected ? "#E7E9F4" : "transparent"));
        }
    };
    auto updateStripState = [&] {
        QString key = previewKeyFor(currentCoreEffect());
        for (LedStrip* strip : {homeStrip, studioStrip}) {
            strip->setEffect(key);
            strip->setColor(currentColor);
            strip->setBrightness(brightness->value());
            strip->setSpeed(speed->value());
            strip->setMaster(masterOn);
        }
        QString text = QString::fromStdString(
            effectLabel(currentCoreEffect()));
        homeStripLabel->setText(text);
        studioStripLabel->setText(text);
        brightnessValue->setText(QString("%1%").arg(brightness->value()));
        speedValue->setText(QString("%1%").arg(speed->value()));
        {
            QSignalBlocker b1(dashBrightness), b2(dashSpeed),
                b3(dashEffectBox);
            dashBrightness->setValue(brightness->value());
            dashSpeed->setValue(speed->value());
            int di = dashEffectBox->findData(
                QString::fromStdString(currentCoreEffect()));
            if (di >= 0) dashEffectBox->setCurrentIndex(di);
        }
        dashBrightnessValue->setText(
            QString("%1%").arg(brightness->value()));
        dashSpeedValue->setText(QString("%1%").arg(speed->value()));
        for (auto* sw : dashSwatches) {
            QString hex = sw->property("hex").toString();
            bool sel = hex.compare(currentColor.name(),
                                   Qt::CaseInsensitive) == 0;
            sw->setStyleSheet(
                QString("background:%1;border:2px solid %2;"
                        "border-radius:14px;")
                    .arg(hex, sel ? "#E7E9F4" : "transparent"));
        }
        updateColourUI();
    };
    // ~60fps preview timer — sirf strips advance hoti hain, window
    // chhupa/minimized ho to frame skip (koi hardware polling nahi).
    auto* previewTimer = new QTimer(&window);
    previewTimer->setInterval(16);
    QElapsedTimer previewClock;
    previewClock.start();
    QObject::connect(previewTimer, &QTimer::timeout, [&] {
        double dt = previewClock.restart() / 1000.0;
        if (!window.isVisible() || window.isMinimized()) return;
        // Idle CPU: no frames for static/off effects or other pages.
        QString eff = QString::fromStdString(currentCoreEffect());
        if ((pages->currentIndex() != 0 && pages->currentIndex() != 2) ||
            !masterOn || eff == "static" || eff == "off" ||
            eff == "direct")
            return;
        dt = std::min(dt, 0.05);
        homeStrip->advance(dt);
        studioStrip->advance(dt);
    });
    previewTimer->start();

    // ---- Apply path (safety gate bilkul wahi, bypass nahi) --------------
    std::function<bool()> applyToSelected = [&]() -> bool {
        core.settings.effect = currentCoreEffect();
        core.settings.color = currentColour();
        core.settings.brightness = brightness->value();
        core.settings.speed = speed->value();
        updateStripState();
        if (!masterOn) {
            setStatus("Lighting is paused, so nothing was sent. "
                      "Turn Lighting enabled back on to apply.");
            refreshRows();
            return false;
        }
        if (core.selectedChannels.empty()) {
            setStatus("Tick a device first - changes apply only to "
                      "selected zones.");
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
        setStatus(QString("Applied %1 to %2 selected zone%3.")
                      .arg(QString::fromStdString(
                               effectLabel(core.settings.effect)))
                      .arg(n)
                      .arg(n == 1 ? "" : "s"));
        refreshRows();
        return true;
    };
    // Debounce slider/colour drags taake controller par har
    // mouse-move par write na jaye.
    auto* applyTimer = new QTimer(&window);
    applyTimer->setSingleShot(true);
    QObject::connect(applyTimer, &QTimer::timeout,
                     [&applyToSelected] { applyToSelected(); });
    auto scheduleApply = [&] {
        updateStripState();
        if (!core.selectedChannels.empty() && masterOn)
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
    // Channels ka ek set deselect karo: applied walon par default
    // rainbow restore (lights off kabhi nahi), baaki par re-apply.
    std::function<void(const std::set<std::string>&, const QString&)>
        deselectChannels = [&](const std::set<std::string>& keys,
                               const QString& name) {
        std::set<std::string> applied;
        for (const auto& key : keys) {
            core.selectedChannels.erase(key);
            if (core.appliedChannels.count(key)) applied.insert(key);
        }
        bool canRestore = !applied.empty() &&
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
        if (!restoreChannels(applied, name + " deselected")) return;
        if (core.selectedChannels.empty()) {
            core.controlActive = false;
            refreshRows();
            return;
        }
        if (masterOn) {
            QString restored = statusLine->text();
            if (applyToSelected()) {
                setStatus(restored + " " + statusLine->text());
                refreshRows();
            }
        } else {
            setStatus(statusLine->text() +
                      " Lighting is paused, so the remaining "
                      "zones were not re-applied.");
            refreshRows();
        }
    };
    std::function<void(const std::string&, const QString&, bool)>
        toggleChannel = [&](const std::string& key, const QString& name,
                            bool on) {
        if (on) {
            core.selectedChannels.insert(key);
            if (!masterOn) {
                setStatus(name + " selected. Lighting is paused, "
                                 "so nothing was sent yet.");
                refreshRows();
            } else applyToSelected();
            return;
        }
        deselectChannels({key}, name);
    };
    auto toggleHeaderGroup = [&](bool on) {
        std::set<std::string> headers;
        for (const auto& key : selectableChannels())
            if (key != "onboard") headers.insert(key);
        if (headers.empty()) {
            setStatus("No ARGB headers can be selected right now.", true);
            refreshRows();
            return;
        }
        if (on) {
            for (const auto& key : headers)
                core.selectedChannels.insert(key);
            if (!masterOn) {
                setStatus("ARGB Headers selected. Lighting is "
                          "off, so nothing was sent yet.");
                refreshRows();
            } else applyToSelected();
            return;
        }
        deselectChannels(headers, "ARGB Headers");
    };

    // ---- Refresh: cards + sync list + zones asal detection se ----------
    refreshRows = [&] {
        auto d = buildNrgbDashboard(core.selection, core.aura->channels(),
                                    core.headersDetected,
                                    core.selectedChannels, activeProfile,
                                    core.settings);
        auto selectable = selectableChannels();
        bool bad = core.halted() || core.safeMode();
        // Sidebar sync box: honest selected/supported count + version.
        // RAM/peripherals are detected only, never counted as synced.
        {
            auto selectable0 = selectableChannels();
            int sel0 = 0;
            for (const auto& key : selectable0)
                if (core.selectedChannels.count(key)) sel0++;
            serviceLabel->setText(
                bad ? QString("Control stopped")
                    : QString("%1 of %2 supported selected")
                          .arg(sel0).arg((int)selectable0.size()));
            sideVersion->setText("v0.14.0 \u00b7 test build");
        }
        {
            QSignalBlocker block(masterToggle);
            masterToggle->setChecked(masterOn);
        }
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
        auto dot = [&](bool on) {
            return QString("<font color=\"%1\">●</font> ")
                .arg(on ? "#34D399" : "#8890B0");
        };
        // Motherboard card (ASUS only).
        bool moboOn = core.selectedChannels.count("onboard") != 0;
        bool moboEnabled = selectable.count("onboard") != 0;
        cards[0].meta->setText("ASUS Aura Sync · onboard RGB");
        cards[0].status->setText(
            dot(moboOn && masterOn && core.controlActive) +
            (bad ? "Control stopped for safety"
             : !core.controllerPresent ? "Controller not detected"
             : !core.headersDetected
                   ? "Controller reply could not be verified"
             : core.probe.mainboardLeds <= 0
                   ? "No onboard lights detected"
             : !masterOn && moboOn ? "Lighting paused"
             : core.controlActive && moboOn ? "Synced"
                                            : "Supported"));
        cards[0].detail->setText("\u203a");
        {
            QSignalBlocker block(cards[0].toggle);
            cards[0].toggle->setChecked(moboOn);
            cards[0].toggle->setEnabled(moboEnabled);
        }
        cards[0].frame->setObjectName(moboEnabled || moboOn
                                          ? "card" : "cardDisabled");
        cards[0].icon->setPixmap(deviceIcon(
            "motherboard",
            QColor(moboEnabled ? "#8B5CF6" : "#6E748C")));
        // ARGB Headers card: utne hi jitne detect hon.
        std::set<std::string> headerKeys;
        for (const auto& key : selectable)
            if (key != "onboard") headerKeys.insert(key);
        int headersOn = 0, headerLeds = 0;
        for (const auto& key : headerKeys) {
            if (core.selectedChannels.count(key)) headersOn++;
            headerLeds += core.ledCountFor(key);
        }
        bool headersAllOn = !headerKeys.empty() &&
                            headersOn == (int)headerKeys.size();
        cards[1].meta->setText(
            core.headersDetected
                ? QString("%1 headers \u00b7 5V 3-pin")
                      .arg(core.probe.argbChannels)
                : "Headers could not be detected");
        cards[1].status->setText(
            dot(headersOn > 0 && masterOn && core.controlActive) +
            (bad ? "Control stopped for safety"
             : !core.headersDetected ? "Not detected"
             : !masterOn && headersOn > 0 ? "Lighting paused"
             : core.controlActive && headersOn > 0
                   ? "Synced"
                   : "Supported"));
        cards[1].detail->setText("\u203a");
        {
            QSignalBlocker block(cards[1].toggle);
            cards[1].toggle->setChecked(headersAllOn);
            cards[1].toggle->setEnabled(!headerKeys.empty());
        }
        cards[1].frame->setObjectName(!headerKeys.empty()
                                          ? "card" : "cardDisabled");
        cards[1].icon->setPixmap(deviceIcon(
            "argb", QColor(!headerKeys.empty() ? "#8B5CF6" : "#6E748C")));
        // RAM card: gray, disabled, honest status.
        int rgbRam = 0;
        for (const auto& m : ramModules)
            if (m.rgbCapable) rgbRam++;
        cards[2].meta->setText(
            rgbRam > 0
                ? QString("%1 RGB module%2 detected")
                      .arg(rgbRam).arg(rgbRam == 1 ? "" : "s")
            : !ramModules.empty()
                ? QString("%1 module%2 · no RGB identified")
                      .arg((int)ramModules.size())
                      .arg(ramModules.size() == 1 ? "" : "s")
                : "No module information");
        cards[2].status->setText(dot(false) +
                                 "Detected only · control pending");
        cards[2].detail->setText("\u203a");
        // Peripherals card: gray, disabled, honest status.
        QStringList perNames;
        bool perUnsupported = false;
        for (const auto& row : d.devices) {
            if (row.category == "keyboard") {
                perNames << "Keyboard";
                perUnsupported = true;
            } else if (row.category == "mouse") {
                perNames << "Mouse";
            }
        }
        cards[3].meta->setText(perNames.isEmpty()
                                   ? "Keyboard · Mouse"
                                   : perNames.join(" · "));
        cards[3].status->setText(
            dot(false) + (perNames.isEmpty()
                              ? "Not detected"
                              : perUnsupported
                                    ? "Detected only / unsupported"
                                    : "Detected only · test pending"));
        cards[3].detail->setText("\u203a");
        for (int i = 2; i < 4; ++i) {
            QSignalBlocker block(cards[i].toggle);
            cards[i].toggle->setChecked(false);
            cards[i].toggle->setEnabled(false);
        }
        // Stylesheet objectName badalne par dobara polish chahiye.
        for (auto& card : cards) {
            card.frame->style()->unpolish(card.frame);
            card.frame->style()->polish(card.frame);
            for (auto* child : card.frame->findChildren<QWidget*>()) {
                child->style()->unpolish(child);
                child->style()->polish(child);
            }
        }
        if (dashZoneStatus.size() == 3) {
            dashZoneStatus[0]->setText(
                bad ? "Control stopped"
                : !core.controllerPresent ? "Not detected"
                : moboOn && masterOn && core.controlActive ? "Synced"
                                                            : "Supported");
            dashZoneStatus[1]->setText(
                bad ? "Control stopped"
                : !core.headersDetected ? "Not detected"
                : headersOn > 0 && masterOn && core.controlActive
                      ? "Synced" : "Supported");
            dashZoneStatus[2]->setText("Detected only");
        }
        // Sync list rows.
        clearLayout(syncRowsLayout);
        auto addSyncRow = [&](const QString& name, bool on,
                              const QString& tag, bool ok) {
            auto* row = new QHBoxLayout;
            row->setContentsMargins(0, 14, 0, 14);
            row->setSpacing(12);
            auto* nameLabel = new QLabel(dot(on) + name);
            row->addWidget(nameLabel);
            row->addStretch();
            auto* tagLabel = new QLabel(tag);
            tagLabel->setObjectName(ok ? "tagOk" : "tag");
            row->addWidget(tagLabel);
            syncRowsLayout->addLayout(row);
            auto* line = new QFrame;
            line->setFixedHeight(1);
            line->setStyleSheet("background:#2A2F5A;border:0;");
            syncRowsLayout->addWidget(line);
        };
        addSyncRow("Motherboard", moboOn && masterOn,
                   !core.controllerPresent ? "Not detected"
                   : moboOn ? "In sync" : "Excluded",
                   moboOn && masterOn);
        addSyncRow("ARGB Headers", headersOn > 0 && masterOn,
                   !core.headersDetected ? "Not detected"
                   : headersOn > 0 ? "In sync" : "Excluded",
                   headersOn > 0 && masterOn);
        addSyncRow("RAM", false, "Detected only · control pending",
                   false);
        addSyncRow("Peripherals", false,
                   perNames.isEmpty() ? "Not detected" : "Detected only",
                   false);
        // Safe mode panel (sirf safe mode par).
        clearLayout(safeModeLayout);
        for (const auto& row : d.devices) {
            if (!row.safeMode) continue;
            auto* panel = new QFrame;
            panel->setObjectName("panel");
            auto* pl = new QVBoxLayout(panel);
            pl->setContentsMargins(20, 20, 20, 20);
            pl->setSpacing(8);
            auto* title = new QLabel(
                QString::fromStdString(row.safeModeTitle));
            title->setObjectName("panelTitle");
            pl->addWidget(title);
            auto* detail = new QLabel(QString::fromStdString(
                row.safeModeControl + "\n" + row.safeModeHardware +
                "\n" + row.safeModeRestoration));
            detail->setObjectName("muted");
            detail->setWordWrap(true);
            pl->addWidget(detail);
            auto* action = new QPushButton(
                QString::fromStdString(row.safeModeAction));
            std::string key = row.key;
            bool errorReset = row.safeModeAction.rfind("Reset", 0) == 0;
            QObject::connect(action, &QPushButton::clicked,
                             [&, key, errorReset] {
                                 bool ok = errorReset
                                     ? core.selection.resetSafety(
                                           key, true,
                                           OwnershipEvidence::
                                               UnknownOwnership)
                                     : core.selection.checkAgain(
                                           key,
                                           OwnershipEvidence::
                                               UnknownOwnership);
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
            pl->addWidget(action);
            safeModeLayout->addWidget(panel);
        }
        // Zones rows: onboard + har detected header (LED count manual),
        // phir RAM/Peripherals gray disabled.
        clearLayout(zoneRowsLayout);
        auto addZoneRow = [&](const QString& name, const QString& chip,
                              const std::string& key, bool enabled,
                              bool isHeader) {
            auto* row = new QHBoxLayout;
            row->setContentsMargins(0, 12, 0, 12);
            row->setSpacing(10);
            auto* chipLabel = new QLabel;
            chipLabel->setFixedSize(10, 10);
            chipLabel->setStyleSheet(
                QString("background:%1;border-radius:3px;").arg(chip));
            row->addWidget(chipLabel);
            auto* nameLabel = new QLabel(name);
            if (!enabled)
                nameLabel->setStyleSheet("color:#6E748C;");
            row->addWidget(nameLabel);
            row->addStretch();
            if (isHeader) {
                auto* ledLabel = new QLabel("LEDs");
                ledLabel->setObjectName("muted");
                ledLabel->setToolTip(
                    "LED count (manual): how many LEDs are connected "
                    "to this header (1-120). Used by Direct.");
                row->addWidget(ledLabel);
                auto* spin = new QSpinBox;
                spin->setRange(1, 120);
                spin->setValue(core.ledCountFor(key));
                spin->setEnabled(enabled);
                spin->setToolTip(
                    "LED count (manual) for this header (1-120).");
                spin->setAccessibleName("LED count (manual)");
                QString zoneName = name;
                QObject::connect(spin, &QSpinBox::valueChanged,
                                 [&, key, zoneName](int value) {
                                     core.ledCounts[key] = value;
                                     core.aura->setHeaderLedCount(
                                         key, value);
                                     setStatus(
                                         QString("%1 LED count set "
                                                 "to %2.")
                                             .arg(zoneName)
                                             .arg(value));
                                     if (core.settings.effect ==
                                             "direct" &&
                                         core.selectedChannels.count(key))
                                         scheduleApply();
                                 });
                row->addWidget(spin);
            }
            auto* toggle = new ToggleSwitch;
            toggle->setChecked(
                !key.empty() && core.selectedChannels.count(key) != 0);
            toggle->setEnabled(enabled);
            toggle->setAccessibleName("Include " + name);
            toggle->setToolTip(
                enabled ? "Include this zone - lighting applies to "
                          "selected zones only."
                        : "Cannot be selected. No commands are sent "
                          "to it.");
            if (enabled) {
                QString zoneName = name;
                QObject::connect(toggle, &QCheckBox::toggled,
                                 [&, key, zoneName](bool on) {
                                     toggleChannel(key, zoneName, on);
                                 });
            }
            row->addWidget(toggle);
            zoneRowsLayout->addLayout(row);
            auto* line = new QFrame;
            line->setFixedHeight(1);
            line->setStyleSheet("background:#2A2F5A;border:0;");
            zoneRowsLayout->addWidget(line);
        };
        addZoneRow("Motherboard", "#8B5CF6", "onboard", moboEnabled,
                   false);
        if (core.headersDetected) {
            for (int i = 1; i <= core.probe.argbChannels; ++i) {
                std::string key = "argb" + std::to_string(i);
                addZoneRow(QString("ARGB Header %1").arg(i), "#22D3EE",
                           key, selectable.count(key) != 0, true);
            }
        } else {
            auto* note = new QLabel(
                "ARGB headers could not be detected, so none are shown.");
            note->setObjectName("muted");
            note->setWordWrap(true);
            note->setContentsMargins(0, 12, 0, 12);
            zoneRowsLayout->addWidget(note);
        }
        addZoneRow("RAM · detected only", "#F472B6", "", false, false);
        addZoneRow("Peripherals · detected only", "#FACC15", "", false,
                   false);
        updateStripState();
    };

    // ---- Profiles ---------------------------------------------------------
    auto profileSnapshot = [&](const std::string& name) {
        Profile prof;
        prof.name = name;
        EffectSettings st;
        st.effect = currentCoreEffect();
        st.color = currentColour();
        st.brightness = brightness->value();
        st.speed = speed->value();
        DeviceProfileEntry mobo;
        mobo.selected = !core.selectedChannels.empty();
        mobo.settings = st;
        prof.devices[core.moboId] = mobo;
        std::set<std::string> snapshotKeys{"onboard"};
        if (core.headersDetected)
            for (int i = 1; i <= core.probe.argbChannels; ++i)
                snapshotKeys.insert("argb" + std::to_string(i));
        for (const auto& key : snapshotKeys) {
            DeviceProfileEntry entry;
            entry.selected = core.selectedChannels.count(key) != 0;
            entry.settings = st;
            prof.devices[key] = entry;
        }
        return prof;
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
                            "zone(s) saved%7")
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
            coreEffectOverride.clear();
        } else {
            // Design ke 6 modes se bahar ka saved effect core naam
            // se hi apply hoga; dropdown badalte hi override khatam.
            coreEffectOverride = st.effect;
        }
        {
            QSignalBlocker b1(brightness), b2(speed);
            brightness->setValue(std::clamp(st.brightness, 0, 100));
            speed->setValue(std::clamp(st.speed, 1, 100));
        }
        currentColor = QColor(st.color.r, st.color.g, st.color.b);
        updateStripState();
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
        if (!masterOn) {
            setStatus(note + " Lighting is paused, so nothing "
                             "was sent.");
            refreshRows();
            return;
        }
        if (applyToSelected()) {
            setStatus(note + " " + statusLine->text());
            refreshRows();
        }
    };
    QObject::connect(profile, &QComboBox::activated, [&](int idx) {
        loadProfile(profile->itemData(idx).toString().toStdString());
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

    // ---- Page navigation: fade + halka slide (design @keyframes in) -----
    std::function<void(int)> showPage = [&](int index) {
        if (pages->currentIndex() == index) {
            for (int j = 0; j < 6; ++j) {
                navButtons[j]->setChecked(j == index);
                navButtons[j]->setIcon(QIcon(navIcon(
                    j, QColor(j == index ? "#8B5CF6" : "#8890B0"))));
            }
            return;
        }
        pages->setCurrentIndex(index);
        for (int j = 0; j < 6; ++j) {
            navButtons[j]->setChecked(j == index);
            navButtons[j]->setIcon(QIcon(navIcon(
                j, QColor(j == index ? "#8B5CF6" : "#8890B0"))));
        }
        QWidget* page = pages->currentWidget();
        auto* fade = new QGraphicsOpacityEffect(page);
        page->setGraphicsEffect(fade);
        auto* anim = new QPropertyAnimation(fade, "opacity", page);
        anim->setDuration(350);
        anim->setStartValue(0.0);
        anim->setEndValue(1.0);
        anim->setEasingCurve(QEasingCurve::OutCubic);
        QObject::connect(anim, &QPropertyAnimation::finished, page,
                         [page] { page->setGraphicsEffect(nullptr); });
        anim->start(QAbstractAnimation::DeleteWhenStopped);
        QPoint endPos = page->pos();
        auto* slide = new QPropertyAnimation(page, "pos", page);
        slide->setDuration(350);
        slide->setStartValue(endPos + QPoint(0, 6));
        slide->setEndValue(endPos);
        slide->setEasingCurve(QEasingCurve::OutCubic);
        slide->start(QAbstractAnimation::DeleteWhenStopped);
    };
    for (int i = 0; i < 6; ++i)
        QObject::connect(navButtons[i], &QPushButton::clicked,
                         [&showPage, i] { showPage(i); });
    showPage(0);

    // ---- Control connections ----------------------------------------------
    QObject::connect(cards[0].toggle, &QCheckBox::toggled,
                     [&](bool on) {
                         toggleChannel("onboard", "Motherboard", on);
                     });
    QObject::connect(cards[1].toggle, &QCheckBox::toggled,
                     [&](bool on) { toggleHeaderGroup(on); });
    std::function<void(bool)> setMaster = [&](bool on) {
        masterOn = on;
        updateStripState();
        if (on) {
            if (!core.selectedChannels.empty()) applyToSelected();
            else {
                setStatus("Lighting enabled. Tick a device to "
                          "apply lighting.");
                refreshRows();
            }
        } else {
            applyTimer->stop();
            setStatus("Lighting paused. The lights stay as they "
                      "are and changes will not be sent until it is "
                      "back on.");
            refreshRows();
        }
    };
    QObject::connect(masterToggle, &QCheckBox::toggled,
                     [&](bool on) { setMaster(on); });
    QObject::connect(applyBtn, &QPushButton::clicked,
                     [&] { applyToSelected(); });
    QObject::connect(dashApplyBtn, &QPushButton::clicked,
                     [&] { applyToSelected(); });
    QObject::connect(dashEffectBox, &QComboBox::currentIndexChanged,
                     [&](int idx) {
                         int target = effectBox->findData(
                             dashEffectBox->itemData(idx));
                         if (target >= 0 &&
                             target != effectBox->currentIndex())
                             effectBox->setCurrentIndex(target);
                     });
    QObject::connect(dashBrightness, &QSlider::valueChanged,
                     [&](int v) { brightness->setValue(v); });
    QObject::connect(dashSpeed, &QSlider::valueChanged,
                     [&](int v) { speed->setValue(v); });
    QObject::connect(effectBox, &QComboBox::currentIndexChanged,
                     [&](int) {
                         coreEffectOverride.clear();
                         updateStripState();
                         if (!core.selectedChannels.empty() && masterOn)
                             applyToSelected();
                         else
                             setStatus(
                                 "Effect: " +
                                 QString::fromStdString(effectLabel(
                                     currentCoreEffect())) +
                                 (core.selectedChannels.empty()
                                      ? ". Tick a device to apply it."
                                      : ". Lighting is paused."));
                     });
    QObject::connect(brightness, &QSlider::valueChanged,
                     [&](int) { scheduleApply(); });
    QObject::connect(speed, &QSlider::valueChanged,
                     [&](int) { scheduleApply(); });
    auto pickColour = [&](const QColor& c, const QString& what) {
        currentColor = c;
        // Design behaviour: colour chunne par rainbow/cycle se
        // Static par aa jao, warna rang dikhega hi nahi.
        std::string effect = currentCoreEffect();
        if (effect == "rainbow" || effect == "spectrum-cycle") {
            int idx = effectBox->findData(QStringLiteral("static"));
            if (idx >= 0) {
                QSignalBlocker block(effectBox);
                effectBox->setCurrentIndex(idx);
            }
            coreEffectOverride.clear();
        }
        updateStripState();
        if (!core.selectedChannels.empty() && masterOn)
            applyToSelected();
        else
            setStatus(what + " (" + currentColor.name().toUpper() +
                      "). Tick a device to apply it to the selected "
                      "zones.");
    };
    for (auto* swatch : swatchButtons)
        QObject::connect(swatch, &QPushButton::clicked, [&, swatch] {
            pickColour(QColor(swatch->property("hex").toString()),
                       "Colour");
        });
    for (auto* sw : dashSwatches)
        QObject::connect(sw, &QPushButton::clicked, [&, sw] {
            pickColour(QColor(sw->property("hex").toString()),
                       "Colour");
        });
    QObject::connect(colourChip, &QPushButton::clicked, [&] {
        QColor c = QColorDialog::getColor(currentColor, &window,
                                          "Custom colour");
        if (c.isValid()) pickColour(c, "Colour");
    });
    QObject::connect(colourHex, &QLineEdit::returnPressed, [&] {
        QString text = colourHex->text().trimmed();
        static const QRegularExpression hexRe("^#?[0-9A-Fa-f]{6}$");
        if (!hexRe.match(text).hasMatch()) {
            setStatus("Invalid HEX colour. Use #RRGGBB, for example "
                      "#8B5CF6. Nothing was sent.", true);
            return;
        }
        if (!text.startsWith('#')) text = "#" + text;
        colourHex->setText(text.toUpper());
        pickColour(QColor(text), "Colour");
    });
    QObject::connect(checkAgainBtn, &QPushButton::clicked, [&] {
        checkAgainBtn->setEnabled(false);
        checkAgainBtn->setText("Checking...");
        setStatus("Checking connected devices again...");
        QCoreApplication::processEvents();
        core.scanAndProbe();
#ifdef _WIN32
        ramModules = detectRamModulesWindows();
#endif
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
            deselectChannels(selectable, "All devices");
            return;
        }
        core.selectedChannels = selectable;
        if (!masterOn) {
            setStatus("All supported devices selected. Master "
                      "lighting is off, so nothing was sent yet.");
            refreshRows();
        } else applyToSelected();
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
    updateStripState();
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

    // Keyboard: Ctrl+1..6 pages, F5 check again, Ctrl+Q quit,
    // Ctrl+Left/Right colour swatches.
    for (int i = 0; i < 6; ++i) {
        auto* shortcut = new QShortcut(
            QKeySequence(QString("Ctrl+%1").arg(i + 1)), &window);
        QObject::connect(shortcut, &QShortcut::activated,
                         [&showPage, i] { showPage(i); });
    }
    QObject::connect(new QShortcut(QKeySequence("F5"), &window),
                     &QShortcut::activated,
                     [checkAgainBtn] { checkAgainBtn->click(); });
    QObject::connect(new QShortcut(QKeySequence("Ctrl+Q"), &window),
                     &QShortcut::activated,
                     [&window] { window.close(); });
    auto cycleSwatch = [&](int dir) {
        if (colourHex->hasFocus()) return;
        int current = -1;
        for (int i = 0; i < (int)swatchButtons.size(); ++i)
            if (swatchButtons[i]->property("hex").toString().compare(
                    currentColor.name(), Qt::CaseInsensitive) == 0)
                current = i;
        int n = (int)swatchButtons.size();
        int next = current < 0 ? (dir > 0 ? 0 : n - 1)
                               : (current + dir + n) % n;
        pickColour(
            QColor(swatchButtons[next]->property("hex").toString()),
            "Colour");
    };
    QObject::connect(
        new QShortcut(QKeySequence("Ctrl+Right"), &window),
        &QShortcut::activated, [&] { cycleSwatch(1); });
    QObject::connect(
        new QShortcut(QKeySequence("Ctrl+Left"), &window),
        &QShortcut::activated, [&] { cycleSwatch(-1); });

    // ---- System tray -------------------------------------------------------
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
        trayTooltip(TrayState::Running, masterOn)));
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
        tray.setToolTip(QString::fromStdString(
            trayTooltip(core.halted() || core.safeMode()
                            ? TrayState::SafeMode
                            : TrayState::Running,
                        on)));
        if (on != masterOn) setMaster(on);
    });
    // Master toggle tray Effects ke saath sync rahe.
    QObject::connect(masterToggle, &QCheckBox::toggled, [&](bool on) {
        QSignalBlocker block(effectsAction);
        effectsAction->setChecked(on);
        tray.setToolTip(QString::fromStdString(
            trayTooltip(core.halted() || core.safeMode()
                            ? TrayState::SafeMode
                            : TrayState::Running,
                        on)));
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
        // close button must really quit.
        tray.show();
    }

    // Settings toggles: save + registry plan + window behaviour.
    // Persistence/registry fail ho to toggle wapas, jhooti saved
    // halat kabhi nahi dikhti.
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
