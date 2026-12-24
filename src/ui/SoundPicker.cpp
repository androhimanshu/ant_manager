#include "SoundPicker.h"

#include "../Sound.h"

#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QPushButton>
#include <QSignalBlocker>
#include <QWheelEvent>

static const QString kChoose = QStringLiteral("choose");

// Scrolling over the list must not change the sound unnoticed.
class NoWheelComboBox : public QComboBox
{
protected:
    void wheelEvent(QWheelEvent *e) override { e->ignore(); }
};

SoundPicker::SoundPicker(bool withNone, QWidget *parent) : QWidget(parent)
{
    auto *lay = new QHBoxLayout(this);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(6);
    m_sounds = new NoWheelComboBox;
    if (withNone)
        m_sounds->addItem("None", "none");
    for (const Sound::BuiltIn &b : Sound::builtIns())
        m_sounds->addItem(b.name, b.id);
    m_sounds->addItem("Choose a file…", kChoose);
    m_sounds->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_sounds->setMinimumContentsLength(12);
    m_play = new QPushButton("PLAY");
    m_play->setAutoDefault(false);
    m_play->setToolTip("Hear this sound");
    lay->addWidget(m_sounds, 1);
    lay->addWidget(m_play);
    m_value = m_sounds->itemData(0).toString();

    connect(m_play, &QPushButton::clicked, this, [this] { Sound::preview(m_value, m_volume); });
    connect(m_sounds, &QComboBox::activated, this, [this] {
        const QString v = m_sounds->currentData().toString();
        if (v == kChoose)
            return chooseFile();
        setValue(v);
        emit changed();
    });
}

QString SoundPicker::value() const { return m_value; }

void SoundPicker::setValue(const QString &sound)
{
    m_value = sound;
    const QSignalBlocker b(m_sounds);
    int i = m_sounds->findData(sound);
    if (i < 0) {  // a file: it has one entry, above the last
        i = m_sounds->count() - 1;
        if (m_sounds->itemData(i - 1).toString().startsWith('/'))
            m_sounds->removeItem(--i);
        m_sounds->insertItem(i, Sound::name(sound), sound);
    }
    m_sounds->setCurrentIndex(i);
    m_sounds->setToolTip(sound.startsWith('/') ? sound.toHtmlEscaped() : QString());
    m_play->setEnabled(sound != "none" && Sound::problem(sound).isEmpty());
}

void SoundPicker::chooseFile()
{
    const QString start = m_value.startsWith('/') ? QFileInfo(m_value).path() : QDir::homePath();
    const QString file = QFileDialog::getOpenFileName(this, "Choose a sound", start,
                                                      "Sounds (*.wav *.ogg *.oga *.flac *.mp3 *.opus);;All files (*)");
    setValue(file.isEmpty() ? m_value : file);
    if (!file.isEmpty())
        emit changed();
}
