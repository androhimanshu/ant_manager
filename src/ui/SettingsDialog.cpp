#include "SettingsDialog.h"

#include "../Sound.h"
#include "NotifyDialog.h"
#include "SoundPicker.h"
#include "Theme.h"
#include "Widgets.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSlider>
#include <QSpinBox>

SettingsDialog::SettingsDialog(const Config &cfg, Notifier *notifier, QWidget *parent) : QDialog(parent), m_notify(cfg.notify)
{
    setWindowTitle("Settings");
    setMinimumWidth(440);
    auto *f = new QFormLayout(this);
    f->setSpacing(7);  // it has to fit small screens
    f->setContentsMargins(20, 20, 20, 20);

    m_host = new QLineEdit(cfg.host);
    m_port = new QSpinBox;
    m_port->setRange(1, 65535);
    m_port->setValue(cfg.port);
    m_key = new QLineEdit(cfg.apiKey);
    m_key->setPlaceholderText("Leave empty to allow any caller");
    m_delay = new QDoubleSpinBox;
    m_delay->setRange(0, 120);
    m_delay->setSuffix(" s");
    m_delay->setValue(cfg.cycleDelay);
    m_poll = new QSpinBox;
    m_poll->setRange(1, 120);
    m_poll->setSuffix(" s");
    m_poll->setValue(cfg.pollInterval);
    m_sound = new QCheckBox("Play sounds");
    m_sound->setChecked(cfg.sound);
    m_auto = new QCheckBox("Start the API server on launch");
    m_auto->setChecked(cfg.autostartServer);

    f->addRow("Listen on address", m_host);
    f->addRow("Port", m_port);
    f->addRow("API key", m_key);
    f->addRow("Cycle wait", m_delay);
    f->addRow("Check phones every", m_poll);
    f->addRow("", m_auto);
    m_pictures = new QCheckBox("Keep a picture of the screen when a loop fails");
    m_pictures->setToolTip("For the run history. The pictures stay on this computer.");
    m_pictures->setChecked(cfg.failurePictures);
    f->addRow("", m_pictures);

    auto *notify = new QPushButton;
    notify->setAutoDefault(false);
    const auto show = [this, notify] { notify->setText(m_notify.on ? "ON, CHANGE…" : "OFF, SET UP…"); };
    show();
    connect(notify, &QPushButton::clicked, this, [this, notifier, show] {
        NotifyDialog dlg(m_notify, notifier, this);
        if (dlg.exec() != QDialog::Accepted)
            return;
        m_notify = dlg.config();
        show();
        emit notifyChanged(m_notify);
    });
    f->addRow("Phone notifications", notify);

    f->addRow(makeLegend("Sounds", 10, Theme::LegendDim));
    f->addRow("", m_sound);
    auto *volume = new QWidget;
    auto *row = new QHBoxLayout(volume);
    row->setContentsMargins(0, 0, 0, 0);
    m_volume = new QSlider(Qt::Horizontal);
    m_volume->setRange(0, 100);
    m_volume->setPageStep(10);
    m_volume->setValue(cfg.soundVolume);
    auto *percent = new QLabel(QString("%1%").arg(cfg.soundVolume));
    percent->setFixedWidth(40);
    percent->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    row->addWidget(m_volume);
    row->addWidget(percent);
    f->addRow("Volume", volume);
    for (const Sound::EventInfo &e : Sound::events()) {
        auto *p = new SoundPicker(true);
        p->setValue(cfg.sounds.value(e.id, e.standard));
        p->setVolume(cfg.soundVolume);
        m_sounds.insert(e.id, p);
        f->addRow(e.name, p);
    }
    connect(m_volume, &QSlider::valueChanged, this, [this, percent](int v) {
        percent->setText(QString("%1%").arg(v));
        for (SoundPicker *p : std::as_const(m_sounds))
            p->setVolume(v);
    });
    auto *bb = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    connect(bb, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, this, &QDialog::reject);
    f->addRow(bb);
}

void SettingsDialog::apply(Config &cfg) const
{
    cfg.host = m_host->text().trimmed().isEmpty() ? "0.0.0.0" : m_host->text().trimmed();
    cfg.port = m_port->value();
    cfg.apiKey = m_key->text().trimmed();
    cfg.cycleDelay = m_delay->value();
    cfg.pollInterval = m_poll->value();
    cfg.sound = m_sound->isChecked();
    cfg.soundVolume = m_volume->value();
    cfg.sounds.clear();
    for (const Sound::EventInfo &e : Sound::events())
        if (m_sounds[e.id]->value() != e.standard)
            cfg.sounds.insert(e.id, m_sounds[e.id]->value());
    cfg.autostartServer = m_auto->isChecked();
    cfg.failurePictures = m_pictures->isChecked();
    cfg.notify = m_notify;
}
