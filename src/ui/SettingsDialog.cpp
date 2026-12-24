#include "SettingsDialog.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLineEdit>
#include <QSpinBox>

SettingsDialog::SettingsDialog(const Config &cfg, QWidget *parent) : QDialog(parent)
{
    setWindowTitle("Settings");
    setMinimumWidth(440);
    auto *f = new QFormLayout(this);
    f->setSpacing(12);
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
    m_sound = new QCheckBox("Beep when an action finishes");
    m_sound->setChecked(cfg.sound);
    m_auto = new QCheckBox("Start the API server on launch");
    m_auto->setChecked(cfg.autostartServer);

    f->addRow("Listen on address", m_host);
    f->addRow("Port", m_port);
    f->addRow("API key", m_key);
    f->addRow("Cycle wait", m_delay);
    f->addRow("Check phones every", m_poll);
    f->addRow("", m_sound);
    f->addRow("", m_auto);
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
    cfg.autostartServer = m_auto->isChecked();
}
