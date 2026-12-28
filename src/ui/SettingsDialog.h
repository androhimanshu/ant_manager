#pragma once

#include "../Config.h"

#include <QDialog>

class Notifier;
class QCheckBox;
class QDoubleSpinBox;
class QLineEdit;
class QLabel;
class QSlider;
class QSpinBox;
class SoundPicker;

class SettingsDialog : public QDialog
{
    Q_OBJECT
public:
    explicit SettingsDialog(const Config &cfg, Notifier *notifier, QWidget *parent = nullptr);
    void apply(Config &cfg) const;

signals:
    void notifyChanged(const Config::Notify &config);  // saved in its own window

private:
    QLineEdit *m_host, *m_key;
    QSpinBox *m_port, *m_poll;
    QDoubleSpinBox *m_delay;
    QCheckBox *m_sound, *m_auto, *m_pictures;
    Config::Notify m_notify;
    QSlider *m_volume;
    QHash<QString, SoundPicker *> m_sounds;  // by event id
};
