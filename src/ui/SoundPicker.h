#pragma once

#include <QWidget>

class QComboBox;
class QPushButton;

// Chooses a built-in sound or an audio file, with a button to hear it.
class SoundPicker : public QWidget
{
    Q_OBJECT
public:
    explicit SoundPicker(bool withNone, QWidget *parent = nullptr);
    QString value() const;
    void setValue(const QString &sound);  // doesn't emit changed()
    void setVolume(int volume) { m_volume = volume; }

signals:
    void changed();

private:
    void chooseFile();

    QComboBox *m_sounds;
    QPushButton *m_play;
    QString m_value;
    int m_volume = -1;  // -1 = as in the settings
};
